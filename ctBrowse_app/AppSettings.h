
#pragma once

#include "app_constants.h"
#include "wx_helpers.h"

#include <ctb/CredentialWrapper.h>
#include <ctb/tables/table_data.h>
#include <string>
#include <string_view>
#include <vector>

namespace ctb::app
{

   // we don't use enum class because then every time we need to pass an ID to wxObject,
   // we'd have to cast or use std::to_underlying and that's just an ugly waste of time
   // with no benefit for this use-case.
   enum CmdId : uint16_t   // NOLINT cppcoreguidelines-use-enum-class
   {
      CMD_FILE_OPEN = wxID_HIGHEST,
      CMD_FILE_SAVE,
      CMD_FILE_DOWNLOAD_DATA,
      CMD_FILE_PREFERENCES  ,
      CMD_EDIT_REFRESH_DATA,
      CMD_EDIT_CLEAR_FILTERS,
      CMD_EDIT_EXPORT_CELLAR,
      CMD_FILTER_TREE_COLLAPSE_EXPAND,
      CMD_FILTER_TREE_DESELECT_ALL,
      CMD_FILTER_TREE_TOGGLE_CHECKED,
      CMD_FILTER_TREE_CLEAR_ALL,
      CMD_FILTER_TREE_COLLAPSE_ALL,
      CND_FILTER_TREE_INVERT_SELECTION,
      CMD_COLLECTION_MY_CELLAR,
      CMD_COLLECTION_PENDING_WINE,
      CMD_COLLECTION_BOTTLE_INVENTORY,
      CMD_COLLECTION_CONSUMED,
      CMD_COLLECTION_PRIVATE_NOTES,
      CMD_COLLECTION_PURCHASED_WINE,
     CMD_COLLECTION_READY_TO_DRINK,
      CMD_COLLECTION_TAGGED_WINES,
      CMD_COLLECTION_TASTING_NOTES,
      CMD_ONLINE_WINE_DETAILS,
      CMD_ONLINE_SEARCH_VINTAGES,
      CMD_ONLINE_ACCEPT_PENDING,
      CMD_ONLINE_ADD_TASTING_NOTE,
      CMD_ONLINE_ADD_TO_CELLAR,
      CMD_ONLINE_DRINK_WINDOW,
      CMD_ONLINE_EDIT_ORDER,
      CMD_ONLINE_DRINK_REMOVE,
   };


   enum class AppFolder
   {
      Root,                // main data folder where settings file is stored, other folders default to subfolder of root.
      AutoExport,          // where auto-export collections stored, and auto-export data files are written.
      Defaults,            // any file here matching the name of a standard collection will be used as the default settings for that collection
      Favorites,           // user-saved collection files
      Labels,              // where label images should be stored/retrieved.
      Logs,                // where log file is stored.
      Tables,              // where the data tables (i.e. CSV files) are stored.
   };


   class AppSettings
   {
   public:
      using TableIdVec = std::vector<TableId>;

      AppSettings(std::string data_folder, std::string log_folder);

      /// @brief  returns the folder where the application stores data files of a given type. See AppFolder enum for supported folders.
      auto getDataFolder(AppFolder folder) const -> std::string;

      /// @brief sets the folder where the application stores data files of a given type. See AppFolder enum for supported folders.
      ///
      /// Note that change a data folder's location does NOT migrate any existing data!!!
      void setDataFolder(AppFolder folder, std::string folder_path);

      /// @brief gets/set the default collection to open on app startup
      auto getStartupCollectionCmd() const -> uint16_t;
      void setStartupCollectionCmd(uint16_t cmd_id);
      
      // Should the default data sync be run on app startup?
      auto isStartupSyncEnabled() const -> bool;
      void setStartupSyncEnabled(bool enabled);

      // Should any associated export collections be exported when a table is downloaded?
      auto isAutoExportEnabled() const -> bool;
      void setAutoExportEnabled(bool enabled);

      // Should we use background web client to download lables from CT.com?
      auto isLabelDownloadEnabled() const -> bool;
      void setLabelDownloadEnabled(bool enabled);

      /// @brief get/set the folder where the web browser for label downloads will be store profile/cache data. Note that changing this does NOT
      /// migrate any existing files, this is just a settings class. If set() is called for non-existent path
      /// and attempt will be made to create the folder, if unsuccessful an exception will be thrown.
      auto getWebDataFolder() const -> const std::string&;
      void setWebDataFolder(std::string folder_path);

      
      /// @brief get/set the folder where the web browser for label downloads will be stored. Note that changing this does NOT
      /// migrate any existing files, this is just a settings class. If set() is called for non-existent path
      /// an attempt will be made to create the folder, if unsuccessful an exception will be thrown.
      auto getWebClientPath() const -> const std::string&;
      void setWebClientPath(std::string app_path);


      /// @brief get the list of tables that should be synchronized by default
      auto getDefaultSyncTables() -> const TableIdVec&
      {
         return m_settings.default_sync_tables;
      }

      /// @brief specify the list of tables that should be synchronized by default
      template<rng::input_range RngT> requires std::same_as<std::remove_cvref<rng::range_value_t<RngT>>, TableId>
      void setDefaultSyncTables(RngT&& tables)
      {
         std::vector<TableId> sync_tables{ std::from_range, std::forward<RngT>(tables) };
         m_settings.default_sync_tables.swap(sync_tables);
      }

      /// @brief retrieve the saved credential for connecting to CT website, if it exists.
      /// @param prompt_if_missing - if true and no saved credential is found, the user will be
      ///                            prompted interactively to provide one.
      /// @return the requested credential if successful, a ctb::Error if not.
      auto getCtCredential(bool prompt_if_missing = false) -> CredentialResult;

      /// @brief Get the current config object. This should go away once we move the rest of the settings into this class so we
      /// can just put everything into a json file.
      ///
      /// AFAIK the wxWidgets config store is not thread-safe, since multiple calls to SetPath() would be problematic. This should only be used from UI thread.
      auto getConfig(std::string_view initial_path = ScopedConfigPath::CONFIG_ROOT) const noexcept(false) -> ScopedConfigPath;

   private:
      static constexpr auto JSON_SETTINGS_PROP = "json_settings"sv;

      void load();
      void save();

      struct JsonData
      {
         uint16_t    default_collection_cmd_id{ CmdId::CMD_COLLECTION_MY_CELLAR };
         TableIdVec  default_sync_tables{ TableId::List, TableId::Inventory, TableId::Availability, TableId::Pending, TableId::Notes };
         bool        download_labels{ true };
         std::string label_folder{};
         bool        run_export_after_sync{ false };
         bool        sync_data_on_startup{ false };
         std::string web_client_data_folder{ ctb::format(constants::FMT_DEFAULT_BROWSER_DATA_PATH, constants::APP_NAME_LONG) };
         std::string web_client_app_path{ constants::DEFAULT_BROWSER_EXE_PATH };
      };

      std::string m_user_data_folder{};
      std::string m_log_folder{};
      JsonData m_settings{};
   };

}   // namespace ctb::app
