#include "AppSettings.h"

#include "CtCredentialManager.h"

#include <ctb/json_serialization.h>
#include <ctb/utility.h>

#include <fmt/std.h>

#include <filesystem>
#include <string>

namespace ctb::app
{
   using namespace layout;

   AppSettings::AppSettings(std::string data_folder, std::string log_folder)
      : m_user_data_folder{ std::move(data_folder) },
        m_log_folder{ std::move(log_folder) },
        m_settings_file{ fs::path{ m_user_data_folder } / ctb::format("{}_{}", constants::APP_NAME_SHORT, constants::SETTINGS_FILENAME) }
   {
      fs::create_directories(m_user_data_folder);

      std::unique_lock lock{ m_mutex };
      load();
   }


   auto AppSettings::getCtCredential(bool prompt_if_missing) -> CredentialResult
   {
      // Note we don't take a lock on the mutex since we're not using any internal state.
      CtCredentialManager cred_mgr{};
      const auto*         cred_name = constants::CELLARTRACKER_DOT_COM;

      if (prompt_if_missing)
      {
         auto cred = cred_mgr.loadCredential(cred_name, ctb::format(constants::FMT_CREDENTIALDLG_PROMPT_MSG, cred_name), true);

         if (cred && cred->saveRequested()) cred_mgr.saveCredential(*cred);

         return cred;
      }
      else
      {
         return cred_mgr.loadCredential(cred_name);
      }
   }

   auto AppSettings::deleteCtCredential() -> bool
   {
      return CtCredentialManager{}.deleteCredential(constants::CELLARTRACKER_DOT_COM);
   }


   void AppSettings::load()
   {
      if (!fs::exists(m_settings_file)) return;   // first run, use defaults.

      JsonData    settings_data{ m_settings };   // preserves defaults for any settings not in the file.
      std::string json_text{};

      if (auto ec = glz::read_file_json(settings_data, m_settings_file.string(), json_text))
      {
         if (ec.ec == glz::error_code::file_open_failure)
         {
            throw ctb::Error{ Error::Category::FileError, constants::FMT_ERROR_STR_SETTINGS_OPEN, m_settings_file.generic_string() };
         }
         throw ctb::Error{ Error::Category::ParseError, constants::FMT_ERROR_STR_SETTINGS_PARSE, glz::format_error(ec, json_text) };
      }

      m_settings = std::move(settings_data);
   }


   void AppSettings::save()
   {
      std::string json_text{};
      if (auto ec = glz::write<glz::opts{ .prettify = true }>(m_settings, json_text))
      {
         throw ctb::Error{ Error::Category::ParseError, glz::format_error(ec) };
      }

      // Write to a temp file and then swap it in, so a crash or full disk mid-write can't leave a truncated settings file.
      auto temp_file = m_settings_file;
      temp_file += ".tmp";
      saveTextToFile(temp_file, json_text, true);
      fs::rename(temp_file, m_settings_file);
   }


   auto AppSettings::getDataFolder(AppFolder folder) const -> std::string
   {
      std::shared_lock lock(m_mutex);
      if (folder == AppFolder::Root) return m_user_data_folder;

      // construct default path. Logs default to the local (non-roaming) cache folder, everything else is a subfolder of root.
      auto folder_name = enum_to_string(folder);
      auto path        = (folder == AppFolder::Logs) ? m_log_folder : ctb::format("{}/{}", m_user_data_folder, folder_name);

      if (folder == AppFolder::Labels and !m_settings.label_folder.empty())
         path = m_settings.label_folder;

      tryExpandEnvironmentVars(path);
      fs::create_directories(path);
      return path;
   }

   void AppSettings::setDataFolder(AppFolder folder, std::string folder_path)
   {
      tryExpandEnvironmentVars(folder_path);
      auto fp          = fs::path{ folder_path };

      if (!fs::exists(fp))
      {
         createFolderPath(fp);
      }

      if (!fs::exists(fp) or !fs::is_directory(fp))
         throw ctb::Error{ Error::Category::FileError, "The specified label folder '{}' does not exist and could not be created.",
                           folder_path };

      std::unique_lock lock{ m_mutex };
      switch (folder) // NOLINT
      {
         case AppFolder::Labels:
            m_settings.label_folder = folder_path;
            save();
            break;

         default:
            // Keep the other folder locations non-customizable for now, it's not really needed since they're at most
            // a few MB and AppData/Roaming is the "correct" place for them on Windows. We can revisit this if we ever
            // do a Linux/Mac port.
            throw ctb::Error{ Error::Category::NotSupported, "Folder location for {} is not configurable", enum_to_string(folder) };
      };
   }


   auto AppSettings::getStartupCollectionCmd() const -> uint16_t
   {
      std::shared_lock lock(m_mutex);
      return m_settings.default_collection_cmd_id;
   }


   void AppSettings::setStartupCollectionCmd(uint16_t cmd_id)
   {
      std::unique_lock lock{ m_mutex };
      m_settings.default_collection_cmd_id = cmd_id;
      save();
   }


   auto AppSettings::isStartupSyncEnabled() const -> bool
   {
      std::shared_lock lock(m_mutex);
      return m_settings.sync_data_on_startup;
   }


   void AppSettings::setStartupSyncEnabled(bool enabled)
   {
      std::unique_lock lock{ m_mutex };
      m_settings.sync_data_on_startup = enabled;
      save();
   }


   auto AppSettings::isAutoExportEnabled() const -> bool
   {
      std::shared_lock lock(m_mutex);
      return m_settings.run_export_after_sync;
   }


   void AppSettings::setAutoExportEnabled(bool enabled)
   {
      std::unique_lock lock{ m_mutex };
      m_settings.run_export_after_sync = enabled;
      save();
   }


   auto AppSettings::isLabelDownloadEnabled() const -> bool
   {
      std::shared_lock lock(m_mutex);
      return m_settings.download_labels;
   }


   void AppSettings::setLabelDownloadEnabled(bool enabled)
   {
      std::unique_lock lock{ m_mutex };
      m_settings.download_labels = enabled;
      save();
   }


   auto AppSettings::getWebDataFolder() const -> std::string
   {
      std::shared_lock lock(m_mutex);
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

      std::unique_lock lock{ m_mutex };
      m_settings.web_client_data_folder = fp.generic_string();
      save();
   }


   auto AppSettings::getWebClientPath() const -> std::string
   {
      std::shared_lock lock(m_mutex);
      return m_settings.web_client_app_path;
   }


   void AppSettings::setWebClientPath(std::string app_path)
   {
      tryExpandEnvironmentVars(app_path);
      auto fp = fs::path{ app_path };

      if (!fs::exists(fp) or !fs::is_regular_file(fp))
         throw ctb::Error{ Error::Category::FileError, "The specified path {} is invalid.", app_path };

      std::unique_lock lock{ m_mutex };
      m_settings.web_client_app_path = fp.generic_string();
      save();
   }

   auto AppSettings::getDefaultSyncTables() const -> TableIdVec
   {
      std::shared_lock lock(m_mutex);
      return m_settings.default_sync_tables;
   }

   void AppSettings::setDefaultSyncTables(TableIdVec tables)
   {
      std::unique_lock lock{ m_mutex };
      m_settings.default_sync_tables.swap(tables);
      save();
   }


   auto AppSettings::getExportOptionsForDataset(const DatasetPtr& ds) -> CtDatasetExportOptions
   {
      if (!ds) return {};

      auto collection_name = ds->getCollectionName();

      // this is a what we'll use if we can't successfully load a compatible export option set from settings.
      CtDatasetExportOptions ds_options{ .table_id = ds->getTableId(), .collection_name = collection_name };

      auto saved_result = getExportOptionsForCollection(collection_name);
      if (!saved_result)
      {
         log::warn(saved_result.error().formattedMessage());
         return ds_options;
      }

      if (ds->getTableId() != saved_result->table_id)
      {
         log::warn("Saved export settings for collection {} are not a match for table {}, using table defaults",
                   collection_name,
                   enum_to_string(ds->getTableId()));

         return ds_options;
      }

      return std::move(saved_result.value());
   }


   auto AppSettings::getExportOptionsForCollection(std::string_view collection_name) -> std::expected<CtDatasetExportOptions, ctb::Error>
   {
      std::shared_lock lock(m_mutex);
     
      if (auto it = m_settings.export_settings.find(collection_name); it != m_settings.export_settings.end())
      {
         return it->second;
      }

      return std::unexpected{
         ctb::Error{ Error::Category::GeneralError, constants::FMT_ERROR_STR_NO_EXPORT_OPTIONS, collection_name }
      };
   }


   void AppSettings::saveDefaultExportOptions(const CtDatasetExportOptions& export_options) noexcept(false)
   {
      // Store paths with forward slashes (which Windows accepts) rather than native backslashes, since backslashes have to be
      // escaped in json and that makes the settings file a pain to hand-edit.
      auto options        = export_options;
      options.target_path = options.target_path.generic_string();

      std::unique_lock lock(m_mutex);
      m_settings.export_settings.insert_or_assign(options.collection_name, std::move(options));
      save();
   }


   auto AppSettings::getWindowGeometry(std::string_view window_name) const -> std::optional<WindowGeometry>
   {
      std::shared_lock lock(m_mutex);

      if (auto it = m_settings.window_geometry.find(window_name); it != m_settings.window_geometry.end())
      {
         return it->second;
      }
      return std::nullopt;
   }


   void AppSettings::saveWindowGeometry(std::string_view window_name, const WindowGeometry& geometry)
   {
      std::unique_lock lock(m_mutex);
      m_settings.window_geometry.insert_or_assign(std::string{ window_name }, geometry);
      save();
   }


   auto AppSettings::getSplitterLayout(std::string_view window_name) const -> std::optional<SplitterLayout>
   {
      std::shared_lock lock(m_mutex);

      if (auto it = m_settings.splitter_layout.find(window_name); it != m_settings.splitter_layout.end())
      {
         return it->second;
      }
      return std::nullopt;
   }


   void AppSettings::saveSplitterLayout(std::string_view window_name, const SplitterLayout& layout)
   {
      std::unique_lock lock(m_mutex);
      m_settings.splitter_layout.insert_or_assign(std::string{ window_name }, layout);
      save();
   }


   auto AppSettings::getDataViewLayout(std::string_view window_name) const -> std::optional<DataViewLayout>
   {
      std::shared_lock lock(m_mutex);

      if (auto it = m_settings.dataview_layout.find(window_name); it != m_settings.dataview_layout.end())
      {
         return it->second;
      }
      return std::nullopt;
   }


   void AppSettings::saveDataViewLayout(std::string_view window_name, const DataViewLayout& layout)
   {
      std::unique_lock lock(m_mutex);
      m_settings.dataview_layout.insert_or_assign(std::string{ window_name }, layout);
      save();
   }


}   // namespace ctb::app
