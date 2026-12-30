
#pragma once

#include "app_constants.h"
#include "CtDatasetExportOptions.h"
#include "layout_persistence.h"
#include "wx_helpers.h"

#include <ctb/CredentialWrapper.h>
#include <ctb/interfaces/IDataset.h>
#include <ctb/tables/table_data.h>

#include <map>
#include <optional>
#include <shared_mutex>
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
      Logs,                // where log file is stored. Defaults to the local (non-roaming) cache folder rather than a subfolder of root.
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

      /// @brief get/set the folder where the web browser for label downloads will store profile/cache data. Note that changing this does NOT
      /// migrate any existing files, this is just a settings class. If set() is called for non-existent path
      /// and attempt will be made to create the folder, if unsuccessful an exception will be thrown.
      auto getWebDataFolder() const -> std::string;
      void setWebDataFolder(std::string folder_path);

      
      /// @brief get/set the folder where the web browser for label downloads will be stored. Note that changing this does NOT
      /// migrate any existing files, this is just a settings class. If set() is called for non-existent path
      /// an attempt will be made to create the folder, if unsuccessful an exception will be thrown.
      auto getWebClientPath() const -> std::string;
      void setWebClientPath(std::string app_path);

      /// @brief get the list of tables that should be synchronized by default
      [[nodiscard]] auto getDefaultSyncTables() const -> TableIdVec;


      /// @brief specify the list of tables that should be synchronized by default
      void setDefaultSyncTables(TableIdVec tables);

      /// @brief Range version of setDefaultSyncTables
      template<rng::input_range RngT> requires std::same_as<std::remove_cvref_t<rng::range_value_t<RngT>>, TableId>
      void setDefaultSyncTables(RngT&& tables)
      {
         std::vector<TableId> sync_tables{ std::from_range, std::forward<RngT>(tables) };
         setDefaultSyncTables(sync_tables);
      }

      /// @brief retrieve the saved credential for connecting to CT website, if it exists.
      /// @param prompt_if_missing - if true and no saved credential is found, the user will be
      ///                            prompted interactively to provide one.
      /// @return the requested credential if successful, a ctb::Error if not.
      auto getCtCredential(bool prompt_if_missing = false) -> CredentialResult;


      /// @brief Delete the saved CT credential (e.g. if it's invalid and user needs to be re-prompted)
      /// @return true if successfully deleted, false otherwise.
      auto deleteCtCredential() -> bool;

         /// @brief get export options for a dataset
      ///
      /// collection name is the "primary key". if no saved options are found for the collection a default instance for the underlying table will be returned.
      auto getExportOptionsForDataset(const DatasetPtr& ds) -> CtDatasetExportOptions;


      /// @brief
      /// @param collection_name
      /// @param table_id
      /// @return
      auto getExportOptionsForCollection(std::string_view collection_name) -> std::expected<CtDatasetExportOptions, ctb::Error>;


      /// @brief serialize the options to the config store
      /// @param options
      void saveDefaultExportOptions(const CtDatasetExportOptions& export_options) noexcept(false);


      /// @brief get the saved geometry for the named top-level window, or nullopt if there isn't any.
      [[nodiscard]] auto getWindowGeometry(std::string_view window_name) const -> std::optional<layout::WindowGeometry>;

      /// @brief save the geometry for the named top-level window.
      void saveWindowGeometry(std::string_view window_name, const layout::WindowGeometry& geometry);

      /// @brief get the saved layout for the named splitter window, or nullopt if there isn't any.
      [[nodiscard]] auto getSplitterLayout(std::string_view window_name) const -> std::optional<layout::SplitterLayout>;

      /// @brief save the layout for the named splitter window.
      void saveSplitterLayout(std::string_view window_name, const layout::SplitterLayout& layout);

      /// @brief get the saved column layout for the named data view, or nullopt if there isn't any.
      [[nodiscard]] auto getDataViewLayout(std::string_view window_name) const -> std::optional<layout::DataViewLayout>;

      /// @brief save the column layout for the named data view.
      void saveDataViewLayout(std::string_view window_name, const layout::DataViewLayout& layout);


   private:
      /// @brief load settings from the json file, if it exists. Throws a ctb::Error if it can't be read/parsed.
      void load();

      /// @brief write settings to the json file. Caller must hold a unique lock on m_mutex.
      void save();

      using ExportSettingsMap  = std::map<std::string, CtDatasetExportOptions, std::less<> >;
      using WindowGeometryMap  = std::map<std::string, layout::WindowGeometry, std::less<> >;
      using SplitterLayoutMap  = std::map<std::string, layout::SplitterLayout, std::less<> >;
      using DataViewLayoutMap  = std::map<std::string, layout::DataViewLayout, std::less<> >;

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
         ExportSettingsMap export_settings{};
         WindowGeometryMap window_geometry{};
         SplitterLayoutMap splitter_layout{};
         DataViewLayoutMap dataview_layout{};
      };

      std::string m_user_data_folder{};
      std::string m_log_folder{};
      fs::path    m_settings_file{};   // must be declared after m_user_data_folder, since it's initialized from it.
      mutable std::shared_mutex m_mutex{};

      JsonData m_settings{};
   };

}   // namespace ctb::app
