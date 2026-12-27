#include "AppSettings.h"

#include "CtCredentialManager.h"

#include <ctb/json_serialization.h>
#include <ctb/utility.h>

#include <fmt/std.h>
#include <wx/fileconf.h>
#include <wx/stdpaths.h>
#include <memory>

namespace ctb::app
{
   AppSettings::AppSettings(std::string data_folder, std::string log_folder)
      : m_user_data_folder{ std::move(data_folder)},
        m_log_folder{ std::move(log_folder) }
   {
      // wxWidgets won't create this dir if it doesn't already exist.
      fs::create_directories(m_user_data_folder);

      // Set up config object to use file even on windows (registry is yuck)
      auto cfg = std::make_unique<wxFileConfig>(constants::APP_NAME_LONG,
                                                wxEmptyString,
                                                wxEmptyString,
                                                wxEmptyString,
                                                wxCONFIG_USE_LOCAL_FILE | wxCONFIG_USE_SUBDIR);
      wxConfigBase::Set(cfg.release());
      load();
   }


   auto AppSettings::getCtCredential(bool prompt_if_missing) -> CredentialResult
   {
      CtCredentialManager cred_mgr{};
      const auto*         cred_name   = constants::CELLARTRACKER_DOT_COM;
      auto                prompt_msg  = ctb::format(constants::FMT_CREDENTIALDLG_PROMPT_MSG, cred_name);

      if (prompt_if_missing)
      {
         auto cred = cred_mgr.loadCredential(cred_name, prompt_msg, true);
         if (cred) cred_mgr.saveCredential(*cred);
         return cred;
      }
      else{
         return cred_mgr.loadCredential(cred_name);
      }
   }


   ScopedConfigPath AppSettings::getConfig(std::string_view initial_path) const noexcept(false)
   {
      auto* config = wxConfigBase::Get(false);
      if (nullptr == config)
      {
         throw Error{ constants::ERROR_STR_NO_CONFIG_STORE };
      }
      config->SetPath(wxFromSV(initial_path));
      return ScopedConfigPath(*config);
   }



   void AppSettings::load()
   {
      auto cfg = getConfig(ScopedConfigPath::CONFIG_ROOT);

      auto json_text = cfg->Read(wxFromSV(JSON_SETTINGS_PROP), "").utf8_string();
      if (json_text.empty()) return;

      JsonData settings_data{ m_settings }; // preserves defaults for any settings not in the json text.

      auto ec = glz::read_json(settings_data, json_text.c_str());
      if (ec)
      {
         throw ctb::Error{ Error::Category::ParseError,
                           glz::format_error(ec) };
      }

      m_settings = std::move(settings_data);
   }


   void AppSettings::save()
   {
      std::string json_text{};
      auto ec = glz::write_json(m_settings, json_text);
      if (ec)
      {
         throw ctb::Error{ Error::Category::ParseError, glz::format_error(ec) };
      }
      getConfig()->Write(wxFromSV(JSON_SETTINGS_PROP), json_text.c_str());
   }


   auto AppSettings::getDataFolder(AppFolder folder) const -> std::string
   {
      if (folder == AppFolder::Root) return m_user_data_folder;

      // construct default path...
      auto folder_name = enum_to_string(folder);
      auto path             = ctb::format("{}/{}", m_user_data_folder, folder_name);

      // but check to make sure user hasn't overridden it.
      auto cfg = getConfig(constants::CONFIG_PATH_DATA_FOLDERS);
      path     = cfg->Read(wxFromSV(folder_name), path).utf8_string();
      tryExpandEnvironmentVars(path);

      fs::create_directories(path);
      return path;
   }

   void AppSettings::setDataFolder(AppFolder folder, std::string folder_path)
   {
      tryExpandEnvironmentVars(folder_path);
      auto fp = fs::path{ folder_path };
      auto folder_name = enum_to_string(folder);

      if (!fs::exists(fp))
      {
         createFolderPath(fp);
      }

      if (!fs::exists(fp) or !fs::is_directory(fp))
         throw ctb::Error{ Error::Category::FileError, "The specified label folder '{}' does not exist and could not be created.",
                           folder_path };
      // save to config store for now, these settings haven't been migrated to json yet.
      getConfig(constants::CONFIG_PATH_DATA_FOLDERS)->Write(wxFromSV(folder_name), wxFromSV(folder_path));
   }


   auto AppSettings::getStartupCollectionCmd() const -> uint16_t
   {
      return m_settings.default_collection_cmd_id;
   }


   void AppSettings::setStartupCollectionCmd(uint16_t cmd_id)
   {
      m_settings.default_collection_cmd_id = cmd_id;
      save();
   }


   auto AppSettings::isStartupSyncEnabled() const -> bool
   {
      return m_settings.sync_data_on_startup;
   }


   void AppSettings::setStartupSyncEnabled(bool enabled)
   {
      m_settings.sync_data_on_startup = enabled;
      save();
   }


   auto AppSettings::isAutoExportEnabled() const -> bool
   {
      return m_settings.run_export_after_sync;
   }


   void AppSettings::setAutoExportEnabled(bool enabled)
   {
      m_settings.run_export_after_sync = enabled;
      save();
   }

   
   auto AppSettings::isLabelDownloadEnabled() const -> bool
   {
      return m_settings.download_labels;
   }
   

   void AppSettings::setLabelDownloadEnabled(bool enabled)
   {
      m_settings.download_labels = enabled;
      save();
   }


   auto AppSettings::getWebDataFolder() const -> const std::string&
   {
      return m_settings.web_client_data_folder;
   }


   void AppSettings::setWebDataFolder(std::string folder_path)
   {
      tryExpandEnvironmentVars(folder_path);
      auto fp = fs::path{ folder_path };

      if (!fs::exists(fp))
      {
         createFolderPath(fp);
      }

      if (!fs::exists(fp) or !fs::is_directory(fp))
         throw ctb::Error{ Error::Category::FileError, "The specified label folder '{}' does not exist and could not be created.",
                           folder_path };

      m_settings.web_client_data_folder = fp.generic_string();
      save();
   }


   auto AppSettings::getWebClientPath() const -> const std::string&
   {
      return m_settings.web_client_app_path;
   }


   void AppSettings::setWebClientPath(std::string app_path)
   {
      tryExpandEnvironmentVars(app_path);
      auto fp = fs::path{ app_path };

      if (!fs::exists(fp) or !fs::is_regular_file(fp))
         throw ctb::Error{ Error::Category::FileError, "The specified path {} is invalid.", app_path };

      m_settings.web_client_app_path = fp.generic_string();
      save();
   }

}   // namespace ctb::app
