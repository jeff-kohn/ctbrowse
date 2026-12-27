/*********************************************************************
 * @file       App.h
 *
 * @brief      Declaration for the App class
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include "app_constants.h"
#include "AppSettings.h"
#include "wx_helpers.h"

#include <ctb/log.h>
#include <external/indirect.h>
#include <wx/app.h>
#include <wx/windowptr.h>


namespace ctb
{
   class CtDatasetMgr;
}

namespace ctb::app
{
   /// @brief forward declare top-level window class so we don't have to add header dependency
   ///
   class MainFrame;


   /// @brief app object for the application.
   ///
   class App final : public wxApp
   {
   public:
      App();
      ~App() final;

      App(const App&)            = delete;
      App(App&&)                 = delete;
      App& operator=(const App&) = delete;
      App& operator=(App&&)      = delete;

      /// @brief called by the framework on app startup, this is the place for program initialization
      ///
      auto OnInit() -> bool override;

      /// @brief called by the framework on app shutdown, this is the place for resource cleanup and other shutdown tasks
      ///
      auto OnExit() -> int override;

      /// @brief provides access to the dataset manager object
      auto getDatasetManager() noexcept -> CtDatasetMgr&
      {
         return *m_dataset_mgr;
      }

      /// @brief Retrieve a pointer to main window that doesn't need dynamic_cast (or wx-equivalent).
      /// @return pointer to the main window. Will never be nullptr unless somehow called before OnInit().
      auto getMainWindow() const noexcept -> MainFrame*
      {
         return m_main_frame;
      }

      /// @brief Display a message box with an error description.
      ///
      /// If log_error is true, the exception will also be logged. source_loc is only used for logging.
      void displayErrorMessage(const Error&         err,
                               bool                 log_error  = true,
                               std::source_location source_loc = std::source_location::current()) const;

      void displayErrorMessage(const std::string&   msg,
                               bool                 log_error,
                               const std::string&   title      = constants::ERROR_STR,
                               std::source_location source_loc = std::source_location::current()) const;

      /// @brief display a message box with informational text
      void displayInfoMessage(const std::string& msg, const std::string& title = constants::APP_NAME_SHORT) const;

      /// @brief display an info message to the user, using format()-style syntax for string building.
      template<typename... Args>
      void displayFormattedMessage(ctb::format_string<Args...> fmt_str,
                                   Args&&... args) const   // NOLINT [cppcoreguidelines-missing-std-forward]
      {
         displayInfoMessage(ctb::format(fmt_str, std::forward<Args>(args)...));
      }

      template<typename Self>
      auto&& settings(this Self&& self)
      {
         return *(std::forward<Self>(self).m_settings);
      }

      /// @brief Creates a toast notification with the specified message.
      void createNotification(std::string_view title, std::string_view message, int flags = wxICON_INFORMATION) const;

      /// @brief Called to signal that main window is close and the app needs to start shutdown/cleanup of background processes.
      void fireShutdown();

   private:
      using AppSettingsPtr = std::unique_ptr<AppSettings>;

      AppSettingsPtr         m_settings{};
      MainFrame*             m_main_frame{};
      indirect<CtDatasetMgr> m_dataset_mgr;
      void                   onMainFrameClosed(wxCloseEvent&);
      

      /// @brief this gets called after logging, config store, secret store, etc have been set up and will
      ///        configure the dataset manager service including async background service for downloads.
      void configureDatasetMgr();
   };

}   // namespace ctb::app


wxDECLARE_APP(ctb::app::App);
