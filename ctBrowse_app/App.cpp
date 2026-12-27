/*********************************************************************
 * @file       App.cpp
 *
 * @brief      Implementation for the App class 
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/

#include "App.h"
#include "CtCredentialManager.h"
#include "MainFrame.h"
#include "table_sync_helpers.h"

#include <ctb/model/CtDatasetMgr.h>

#include <wx/fileconf.h>
#include <wx/msgdlg.h>
#include <wx/notifmsg.h>
#include <wx/stdpaths.h>
#include <wx/xrc/xmlres.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <future>

namespace ctb::app
{

   App::~App() = default;   // needed for indirect<> pimpl


   App::App()
   {
      try
      {
         static_cast<void>(setlocale(LC_ALL, ".UTF8"));

         SetAppName(constants::APP_NAME_LONG);
         SetAppDisplayName(constants::APP_NAME_LONG);
         SetUseBestVisual(true);
         ::wxInitAllImageHandlers();

         auto& std_paths = wxStandardPaths::Get();
         std_paths.SetFileLayout(wxStandardPaths::FileLayout::FileLayout_XDG);

         m_settings = std::make_unique<AppSettings>(
            std_paths.GetUserDataDir().utf8_string(),
            ctb::format("{}/{}", std_paths.GetUserDir(wxStandardPaths::Dir::Dir_Cache).wx_str(), constants::APP_NAME_LONG));

         using namespace log;
#if defined(NDEBUG)
         setupDefaultLogger({ { makeFileSink(settings().getDataFolder(AppFolder::Logs), constants::APP_NAME_SHORT) } });
#else
         setupDefaultLogger(
            { { makeFileSink(settings().getDataFolder(AppFolder::Logs), constants::APP_NAME_SHORT) }, { makeDebuggerSink() } });
#endif

         log::info("App startup.");

         configureDatasetMgr();
      }
      catch (...)
      {
         displayErrorMessage(packageError());
      }
   }   // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks) unfortunately no way around it with wxWidgets


   bool App::OnInit()
   {
      try
      {
         if (!wxApp::OnInit()) return false;

         wxNotificationMessage::MSWUseToasts(constants::APP_NAME_SHORT, "jsk.ctBrowse");

         m_main_frame = MainFrame::create();
         m_main_frame->Show();
         SetTopWindow(m_main_frame);

         CallAfter(
            [this]
            {
               wxPostEvent(m_main_frame, wxMenuEvent{ wxEVT_MENU, settings().getStartupCollectionCmd() });
            });

         if (settings().isStartupSyncEnabled() and !settings().getDefaultSyncTables().empty())
         {
            auto cred = settings().getCtCredential(false);
            if (cred)
            {
               getDatasetManager().asyncDownloadTables(settings().getDefaultSyncTables(), *cred, &multiTableDownloadCallback);
               
            }
         }
         return true;
      }
      catch (...)
      {
         displayErrorMessage(packageError());
      }
      return false;
   }


   int App::OnExit()
   {
      log::warn("App shutting down.");

      // Background threads log, so drain all async work before shutting down logging. Never let this throw out of OnExit.
      bool clean_shutdown = false;
      try
      {
         clean_shutdown = m_dataset_mgr->waitForShutdown();
      }
      catch (...)
      {
         log::exception(packageError());
      }

      if (!clean_shutdown)
      {
         log::error("Background operations didn't finish in time (e.g. a stalled network request); exiting immediately.");
      }

      log::flush();
      log::shutdown();

      // spdlog::shutdown() leaves a null default logger, and any later log call (e.g. from a destructor or a late websocket
      // callback) would dereference it. Install a synchronous logger with no sinks so those calls do nothing instead.
      log::set_default_logger(std::make_shared<log::logger>("null"));

      if (!clean_shutdown)
      {
         // Abandoned async operations still reference objects that normal teardown would destroy (and would complete into
         // them later), so skip destructors entirely. Save settings first, since the global wxConfig is normally only
         // flushed when wx deletes it during cleanup. The OS reclaims everything else, and closing our job object handle
         // terminates the headless browser.
         if (auto* config = wxConfigBase::Get(false))
         {
            config->Flush();
         }
         std::quick_exit(EXIT_FAILURE);
      }

#ifdef _DEBUG
      // to prevent the tzdb allocations from being reported as memory leaks
      std::chrono::get_tzdb_list().~tzdb_list();
#endif

      return wxApp::OnExit();
   }


   void App::displayErrorMessage(const Error& err, bool log_error, std::source_location source_loc) const
   {
      displayErrorMessage(err.formattedMessage(), log_error, std::string{ err.categoryName() }, source_loc);
   }


   void App::displayErrorMessage(const std::string& msg, bool log_error, const std::string& title, std::source_location source_loc) const
   {
      if (log_error)
      {
         log::error("Error in '{}:{}' - {}", source_loc.file_name(), source_loc.line(), msg);
      }
      wxMessageBox(msg, title, wxICON_ERROR | wxOK, m_main_frame);
   }


   void App::displayInfoMessage(const std::string& msg, const std::string& title /*= constants::APP_NAME_SHORT*/) const
   {
      wxMessageBox(msg, title, wxICON_INFORMATION | wxOK, m_main_frame);
   }


   void App::createNotification(std::string_view title, std::string_view message, int flags) const
   {
      wxNotificationMessage notification{ wxFromSV(title), wxFromSV(message), getMainWindow(), flags };
      notification.Show(wxNotificationMessage::Timeout_Auto);
   }


   void App::fireShutdown()
   {
      m_dataset_mgr->requestShutdown();
   }


   void App::configureDatasetMgr()
   {
      try
      {
         // currently we have a default-constructed DatasetManager without the browser running. Check if we should
         // run the browser, also set the table/image folders.
         DatasetMgrOptions opts{};

         auto config = settings().getConfig(constants::CONFIG_PATH_PREFERENCES);
         if (!config->ReadBool(constants::CONFIG_VAL_USE_HEADLESS_BROWSER, true))
         {
            opts.browser_path.clear();   // this will keep browser from being loaded.

            // todo: in future use preferences to store custom paths for browser and its data dir, port as well.
            // for now the defaults are fine, will be easy to update later.
         }
         m_dataset_mgr->init(opts);
         m_dataset_mgr->setTableFolder(settings().getDataFolder(AppFolder::Tables));
         m_dataset_mgr->setLabelImageFolder(settings().getDataFolder(AppFolder::Labels));

         // initiate login verification if we have a credential.
         CtCredentialPersist cred_store{};
         if (auto cred = cred_store.loadCredential(constants::CELLARTRACKER_DOT_COM))
         {
            std::jthread{
               [this, cred = std::move(cred)] mutable -> void
               {
                  // NOLINTNEXTLINE [cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers]
                  std::this_thread::sleep_for(1000ms);
                  m_dataset_mgr->asyncCheckBrowserLogin(std::move(*cred),
                                                        [](LoginResult result)
                                                        {
                                                           if (result && result->first)
                                                           {
                                                              log::info("Headless Browser CT session verified for user {}", result->second);
                                                           }
                                                           else
                                                           {
                                                              std::string msg = result ? "Page loaded but couldn't log in"
                                                                                       : result.error().formattedMessage();
                                                              log::warn("Headless Browser not logged in. {}", msg);
                                                           }
                                                        });
               }
            }.detach();
         }
      }
      catch (...)   // NOLINT
      {
         log::warn("An exception was caught while initializing the dataset manager.");
         log::exception(packageError());
      }
   }


}   // namespace ctb::app


// this needs to be outside the namespace for Linux but not Windows, go figure
wxIMPLEMENT_APP(ctb::app::App);
