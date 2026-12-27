#pragma once

// clang-format on
namespace ctb::constants
{
   inline constexpr const char* APP_NAME_LONG                     = "ctBrowse for Windows";
   inline constexpr const char* APP_NAME_SHORT                    = "ctBrowse";
   
   inline constexpr const char* FILE_COLLECTION_CTBC_FILTER        = "ctBrowse Collection (*.ctbc)|*.ctbc";
   inline constexpr const char* FILE_OPEN_COLLECTION_FILTER        = "Select Saved ctBrowse Collection:";

   inline constexpr const char* LBL_MENU_COLLECTION                = "&Collection";
   inline constexpr const char* LBL_MENU_WINE                      = "&Online";
   inline constexpr const char* LBL_MENU_VIEW                      = "&View";

   inline constexpr const char* CMD_FILE_DOWNLOAD_DATA_LBL          = "&Download Data...";
   inline constexpr const char* CMD_FILE_DOWNLOAD_DATA_TIP          = "Download data from CellarTracker";
   inline constexpr const char* CMD_FILE_OPEN_LBL                   = "&Open Collection...";
   inline constexpr const char* CMD_FILE_OPEN_TIP                   = "Open saved collection settings";
   inline constexpr const char* CMD_FILE_SAVE_LBL                   = "&Save Collection...";
   inline constexpr const char* CMD_FILE_SAVE_TIP                   = "Save the current  collection settings to file";
   inline constexpr const char* CMD_FILE_PREFERENCES_LBL            = "&Preferences...";
   inline constexpr const char* CMD_FILE_PREFERENCES_TIP            = "Configure app preferences and settings";
   inline constexpr const char* CMD_EDIT_REFRESH_DATA_LBL           = "&Refresh Collection Data\tCtrl+R";
   inline constexpr const char* CMD_EDIT_REFRESH_DATA_TIP           = "Reload the current collection's data";
   inline constexpr const char* CMD_EDIT_CLEAR_FILTERS_LBL          = "Clear Filters";
   inline constexpr const char* CMD_EDIT_CLEAR_FILTERS_TIP          = "Remove all active data filters.";
   inline constexpr const char* CMD_EDIT_EXPORT_DATA                = "Export Data\tCtrl+Shift+E";

   inline constexpr const char* CMD_COLLECTION_BOTTLE_INVENTORY_LBL = "&Bottle Inventory\tCtrl+B";
   inline constexpr const char* CMD_COLLECTION_BOTTLE_INVENTORY_TIP = "View Individual Bottle Inventory";
   inline constexpr const char* CMD_COLLECTION_CONSUMED_LBL         = "&Consumed Wine History";
   inline constexpr const char* CMD_COLLECTION_CONSUMED_TIP         = "View Wine Consumption History";
   inline constexpr const char* CMD_COLLECTION_MY_CELLAR_LBL        = "&My Wine Collection\tCtrl+M";
   inline constexpr const char* CMD_COLLECTION_MY_CELLAR_TIP        = "View Personal Wine Collection";
   inline constexpr const char* CMD_COLLECTION_PENDING_WINE_LBL     = "&Pending Deliveries\tCtrl+P";
   inline constexpr const char* CMD_COLLECTION_PENDING_WINE_TIP     = "View Pending Wine Deliveries";
   inline constexpr const char* CMD_COLLECTION_READY_TO_DRINK_LBL   = "&Ready to Drink List\tCtrl+D";
   inline constexpr const char* CMD_COLLECTION_READY_TO_DRINK_TIP   = "View Drinking Availability for Wines";
   inline constexpr const char* CMD_COLLECTION_PRIVATE_NOTES_LBL    = "Private Notes";
   inline constexpr const char* CMD_COLLECTION_PRIVATE_NOTES_TIP    = "View Private notes";
   inline constexpr const char* CMD_COLLECTION_PURCHASED_WINE_LBL   = "Purchased Wine &History\tCtrl+H";
   inline constexpr const char* CMD_COLLECTION_PURCHASED_WINE_TIP   = "View History of wines purchases and orders";
   inline constexpr const char* CMD_COLLECTION_TAGGED_WINES_LBL     = "&Tagged Wine Lists\tCtrl+T";
   inline constexpr const char* CMD_COLLECTION_TAGGED_WINES_TIP     = "View Your Tagged Wines";
   inline constexpr const char* CMD_COLLECTION_TASTING_NOTES_LBL    = "Tasting &Notes\tCtrl+N";
   inline constexpr const char* CMD_COLLECTION_TASTING_NOTES_TIP    = "View Your Personal Tasting Notes";
   inline constexpr const char* CMD_ONLINE_WINE_DETAILS_LBL         = "View &Wine Details";
   inline constexpr const char* CMD_ONLINE_WINE_DETAILS_TIP         = "View the current wine's details on CellarTracker";
   inline constexpr const char* CMD_ONLINE_SEARCH_VINTAGES_LBL      = "Search All &Vintages";
   inline constexpr const char* CMD_ONLINE_SEARCH_VINTAGES_TIP      = "View all vintages of the current wine on CellarTracker";
   inline constexpr const char* CMD_ONLINE_ADD_TASTING_NOTE_LBL     = "Add &Tasting Note";
   inline constexpr const char* CMD_ONLINE_ADD_TASTING_NOTE_TIP     = "Add Tasting Note for current wine on CellarTracker";
   inline constexpr const char* CMD_ONLINE_DRINK_WINDOW_LBL         = "Edit Drin&k Window";
   inline constexpr const char* CMD_ONLINE_DRINK_WINDOW_TIP         = "Edit drink window of current wine on CellarTracker";
   inline constexpr const char* CMD_ONLINE_ADD_TO_CELLAR_LBL        = "&Add to My Cellar";
   inline constexpr const char* CMD_ONLINE_ADD_TO_CELLAR_TIP        = "Add more of current wine to inventory on CellarTracker";
   inline constexpr const char* CMD_ONLINE_ACCEPT_PENDING_LBL       = "Accept &Delivery";
   inline constexpr const char* CMD_ONLINE_ACCEPT_PENDING_TIP       = "Mark the selected wine as delivered on CellarTracker";
   inline constexpr const char* CMD_ONLINE_EDIT_ORDER_LBL           = "&Edit Order Details";
   inline constexpr const char* CMD_ONLINE_EDIT_ORDER_TIP           = "Edit the selected purchase order on CellarTracker";
   inline constexpr const char* CMD_ONLINE_DRINK_REMOVE_LBL         = "Drink/&Remove";
   inline constexpr const char* CMD_ONLINE_DRINK_REMOVE_TIP         = "Mark a bottle as drunk/removed on CellarTracker";
   inline constexpr const char* CMD_ONLINE_VIEW_ON_CT_LBL           = "View on CellarTracker";
   inline constexpr const char* CMD_ONLINE_VIEW_ON_CT_TIP           = "View the Wine Details page for the selected wine on CellarTracker";
   inline constexpr const char* CMD_FILTER_TREE_CHECK_FILTER_LBL    = "&Apply Filter";
   inline constexpr const char* CMD_FILTER_TREE_CHECK_FILTER_TIP    = "Add the current value to the match values for the filter.";
   inline constexpr const char* CMD_FILTER_TREE_UNCHECK_FILTER_LBL  = "&Disable Filter";
   inline constexpr const char* CMD_FILTER_TREE_UNCHECK_FILTER_TIP  = "Remove the current value from the match values or the filter.";
   inline constexpr const char* CMD_FILTER_TREE_COLLAPSE_LBL        = "&Collapse";
   inline constexpr const char* CMD_FILTER_TREE_COLLAPSE_TIP        = "Collapse the current filter node.";
   inline constexpr const char* CMD_FILTER_TREE_COLLAPSE_ALL_LBL    = "&Collapse All";
   inline constexpr const char* CMD_FILTER_TREE_COLLAPSE_ALL_TIP    = "Collapse all filter nodes.";
   inline constexpr const char* CMD_FILTER_TREE_CLEAR_ALL_LBL       = "&Remove All Filters";
   inline constexpr const char* CMD_FILTER_TREE_CLEAR_ALL_TIP       = "Remove all multi-value filters.";
   inline constexpr const char* CMD_FILTER_TREE_DESELECT_ALL_LBL    = "&Deselect All";
   inline constexpr const char* CMD_FILTER_TREE_DESELECT_ALL_TIP    = "Deselect all values for the current filter node.";
   inline constexpr const char* CMD_FILTER_TREE_EXPAND_LBL          = "&Expand";
   inline constexpr const char* CMD_FILTER_TREE_EXPAND_TIP          = "Expand the current filter node.";
   inline constexpr const char* CMD_FILTER_TREE_INVERT_LBL          = "&Invert Selection";
   inline constexpr const char* CMD_FILTER_TREE_INVERT_TIP          = "Invert the filter values selected for this filter.";

   inline constexpr const char* CONFIG_PATH_DATA_FOLDERS            = "/Preferences/DataFolders";
   inline constexpr const char* CONFIG_VAL_LABEL_CACHE_DIR          = "LabelCacheDir";

   inline constexpr const char* CONFIG_PATH_PREFERENCES             = "/Preferences";
   inline constexpr const char* CONFIG_VAL_USE_HEADLESS_BROWSER     = "UseHeadlessBrowser";

   inline constexpr const char* CONFIG_PATH_PREFERENCE_DATASYNC     = "/Preferences/DataSync";                                                                
   inline constexpr const char* CONFIG_VAL_DEFAULT_SYNC_TABLES      = "DefaultSyncTables";
   inline constexpr const char* CONFIG_VAL_SYNC_ON_STARTUP          = "SyncOnStartup";

   inline constexpr const char* CONFIG_PATH_PREFERENCES_EXPORT      = "/Preferences/Export";
   inline constexpr const char* CONFIG_VAL_PREFERENCES_AUTOEXPORT   = "EnableAutoExport";
   inline constexpr const char* FMT_CONFIG_PATH_EXPORT_COLLECTION   = "/Preferences/Export/{}";

   inline constexpr const char* CONFIG_VAL_EXPORT_OPTIONS           = "ExportOptions";
   inline constexpr const char* FMT_EXPORT_OPTIONS_SERIALIZE_ERROR  = "Failed to save default export options. {}";
   
   inline constexpr const char* CONFIG_PATH_GRID_OPTIONS            = "/Preferences/GridOptions";
   inline constexpr const char* CONFIG_VAL_DEFAULT_IN_STOCK_ONLY    = "DefaultInStockOnly";
                                                                    
   inline constexpr const char* ERROR_WINDOW_CREATION_FAILED        = "Window creation failed. You may need to restart the app.";

   inline constexpr const char* FMT_CREDENTIALDLG_PROMPT_MSG        = "Enter the username and password for {}:";
   inline constexpr const char* FMT_CREDENTIALDLG_REPROMPT_MSG      = "Authentication failed. Re-enter username and password for {}:";
   inline constexpr const char* CREDENTIALDLG_LBL_USERNAME          = "&Username:";
   inline constexpr const char* CREDENTIALDLG_LBL_PASSWORD          = "&Password:";
   inline constexpr const char* CREDENTIALDLG_LBL_SAVE              = "&Save Credential";
   inline constexpr const char* FMT_CREDENTIALDLG_LBL_TITLE         = "{} Login";
                                                                    
   inline constexpr const char* FMT_DEFAULT_OPTIONS_SAVED_MSG       = "New default options saved for collection '{}'";
   inline constexpr const char* FMT_LBL_FILTERS_SELECTED            = "{}  ({} selected)";
   inline constexpr const char* FMT_STATUS_TABLE_DOWNLOADED         = "Successfully downloaded '{}'.";
   inline constexpr const char* FMT_STATUS_TABLE_DOWNLOADING        = "Downloading file '{}'...";
   inline constexpr const char* FMT_TITLE_TYPED_ERROR               = "{} Error";
   inline constexpr const char* FMT_EXPORT_DATASET_TITLE            = "Export Dataset '{}'";
   inline constexpr const char* FMT_DEFAULT_BROWSER_DATA_PATH       = R"(%LOCALAPPDATA%\{}\WebView)";
   inline constexpr const char* DEFAULT_BROWSER_EXE_PATH            = R"(%ProgramFiles(x86)%\Microsoft\Edge\Application\msedge.exe)";
   
                                                                    
   inline constexpr const char* INFO_MSG_NO_MATCHING_ROWS           = "No rows matched the search text.";
   inline constexpr const char* ERROR_USER_CANCELED                 = "User canceled operation.";
   inline constexpr const char* NO_SCORE                            = " --";
   
   /// Checkbox filter-related labels and values
   inline constexpr int      FILTER_MIN_PRICE_DEFAULT             =          10;
   inline constexpr int      FILTER_MAX_PRICE_DEFAULT             =         100;
   inline constexpr int      FILTER_PRICE_MAX                     =         500;
   inline constexpr int      FILTER_PRICE_INCREMENT               =          10;
   inline constexpr double   FILTER_SCORE_DEFAULT                 =        90.0;
   inline constexpr double   FILTER_SCORE_INCR                    =         0.1;
   inline constexpr double   FILTER_SCORE_MIN                     =          50;
   inline constexpr double   FILTER_SCORE_MAX                     =       100.0;
   inline constexpr int      FILTER_SCORE_DIGITS                  =           1;
   inline constexpr double   FILTER_AVAILABLE_MIN_QTY             =       0.999;

   // DatasetDetailsView labels
   inline constexpr const char* LBL_APPELLATION                   = "Appellation:";
   inline constexpr const char* LBL_AUCTION_PRICE                 = "Auction Value:";
   inline constexpr const char* LBL_BIN                           = "Bin:";
   inline constexpr const char* LBL_BOTTLE_INFO                   = "Bottle Info";
   inline constexpr const char* LBL_BOTTLE_NOTE                   = "Bottle Note:";
   inline constexpr const char* LBL_CHECK_IN_STOCK_ONLY           = "Only In-Stock Wines";
   inline constexpr const char* LBL_CHECK_WITH_REMAINING          = "Only Show Remaining Bottles";
   inline constexpr const char* LBL_CHECK_MAX_PRICE               = "Only Priced Below:";
   inline constexpr const char* LBL_CHECK_MIN_PRICE               = "Only Priced Above:";
   inline constexpr const char* LBL_CHECK_MIN_SCORE               = "Only with Score Above:";
   inline constexpr const char* LBL_CHECK_READY_TO_DRINK          = "Only Show 'Ready' Wines";
   inline constexpr const char* LBL_CONSUME_DATE                  = "Consumed On:";
   inline constexpr const char* LBL_CONSUME_NOTE                  = "Consumption Note:";
   inline constexpr const char* LBL_CONSUME_REASON                = "Reason:";
   inline constexpr const char* LBL_COUNTRY                       = "Country:";
   inline constexpr const char* LBL_CT_LIKES                      = "CT Likes:";
   inline constexpr const char* LBL_CT_PRICE                      = "Community Avg:";
   inline constexpr const char* LBL_CT_SCORE                      = "CT Score:";
   inline constexpr const char* LBL_DRINK_WINDOW                  = "Drink Window:";
   inline constexpr const char* LBL_DRINK_WINDOW_MY               = "My Drink Window:";
   inline constexpr const char* LBL_DRINK_WINDOW_CT               = "CT Drink Window:";
   inline constexpr const char* LBL_DRINK_WINDOW_PRO              = "Pro Drink Window(s):";
   inline constexpr const char* LBL_FROM                          = "From:";
   inline constexpr const char* LBL_FLAWED                        = "Flawed:";
   inline constexpr const char* LBL_LIKED                         = "Liked:";
   inline constexpr const char* LBL_MATCH_FILTERS                 = "Match Filters";
   inline constexpr const char* LBL_LOCATION                      = "Location:";
   inline constexpr const char* LBL_MAX_PRICE                     = "Target Price:";
   inline constexpr const char* LBL_MY_SCORE                      = "My Score:";
   inline constexpr const char* LBL_MY_PRICE                      = "My Price:";
   inline constexpr const char* LBL_DELIVERY_DATE                 = "Delivery Date:";
   inline constexpr const char* LBL_OPTION_FILTERS                = "Option Filters";
   inline constexpr const char* LBL_ORDER_DATE                    = "Order Date:";
   inline constexpr const char* LBL_ORDER_DETAILS                 = "Order Details";
   inline constexpr const char* LBL_ORDER_NUMBER                  = "Order Number:";
   inline constexpr const char* LBL_QTY_ORDERED                   = "Qty Ordered:";
   inline constexpr const char* LBL_REGION                        = "Region:";
   inline constexpr const char* LBL_PRO_SCORES                    = "Pro Scores:";
   inline constexpr const char* LBL_PURCHASED                     = "Purchased:";
   inline constexpr const char* LBL_SCORES                        = "Scores";
   inline constexpr const char* LBL_SEARCH                        = "&Search";
   inline constexpr const char* LBL_SIZE                          = "Size:";
   inline constexpr const char* LBL_SORT_ASCENDING                = "Ascending";
   inline constexpr const char* LBL_SORT_DESCENDING               = "Descending";
   inline constexpr const char* LBL_SORT_OPTIONS                  = "Sort Options";
   inline constexpr const char* LBL_STORE_NAME                    = "Store:";
   inline constexpr const char* LBL_SUB_REGION                    = "Subregion:";
   inline constexpr const char* LBL_TAG_NAME                      = "Tag Name";
   inline constexpr const char* LBL_TASTING_NOTE                  = "Tasting Note";
   inline constexpr const char* LBL_TASTING_CT_SUMMARY            = "CT Stats:";
   inline constexpr const char* LBL_TARGET_FILE_PATH              = "Target File &Path:";
   inline constexpr const char* LBL_SAVE_EXPORT_DATASET_DEFAULT   = "Save as &Default for this Collection";

   inline constexpr const char* LBL_VALUATION                     = "Valuation";
   inline constexpr const char* LBL_VARIETAL                      = "Master Varietal:";
   inline constexpr const char* LBL_VINTAGE                       = "Vintage:";

   inline constexpr const char* LBL_DATA_OPTIONS                  = "Data Options";
   inline constexpr const char* LBL_SELECTED_PROPERTIES           = "Properties";
   inline constexpr const char* OPT_USE_DATASET_FILTERS           = "Use Current Filters";
   inline constexpr const char* OPT_EXPORT_RAW_DATA               = "Export All Data Rows";

   inline constexpr const char* DETAILS_CMD_LINK_NOTE             = "(Opens in default browser)";
   inline constexpr const char* DETAILS_CMD_LINK_WINE_DETAILS     = "View Wine on CellarTracker.com";
   inline constexpr const char* DETAILS_CMD_LINK_ACCEPT_PENDING   = "Accept Delivery on CellarTracker.com";
   inline constexpr const char* DETAILS_CMD_LINK_DRINK_REMOVE     = "Drink/Remove on CellarTracker.com";

   inline constexpr const char* RES_NAME_ICON_PRODUCT             = "IDR_PRODUCT_ICON";
   inline constexpr const char* RES_NAME_MAINFRAME                = "MAINFRAME";
   inline constexpr const char* RES_NAME_TREE_CHECKED_IMG         = "TREE_CHECKED_IMG";
   inline constexpr const char* RES_NAME_TREE_FILTER_IMG          = "TREE_FILTER_IMG";
   inline constexpr const char* RES_NAME_TREE_UNCHECKED_IMG       = "TREE_UNCHECKED_IMG";

   inline constexpr int  WX_UNSPECIFIED_VALUE                     = -1;
   inline constexpr bool CONFIG_VAL_IN_STOCK_FILTER_DEFAULT     = true;

   // app-specific error messages.
   inline constexpr const char* ERROR_STR_NO_EXPORT_PROPS_SELECTED  = "No properties selected. You must select at least one property.";
   inline constexpr const char* ERROR_STR_LABEL_CACHE_SHUT_DOWN     = "Label cache object is shutting down.";
   inline constexpr const char* ERROR_STR_NO_CONFIG_STORE           = "No configuration store available.";
   inline constexpr const char* ERROR_STR_ORPHANED_SIZER            = "No configuration store available.";
   inline constexpr const char* ERROR_STR_DETAILS_VIEW_NULL_DATASET = "Creating a details view requires a valid dataset";
   inline constexpr const char* ERROR_STR_NO_WEBVIEW                = "WebView backend not available, online label image will be disabled";

   inline constexpr const char* FMT_ERROR_STR_NO_EXPORT_OPTIONS           = "No export settings found for collection '{}'.";
   inline constexpr const char* FMT_ERROR_STR_INVALID_EXPORT_OPTIONS      = "Couldn't deserialize export export_options for collection '{}' from the config store. {}";

   inline constexpr const char* FMT_ERROR_STR_WEB_CLIENT_REQUEST_REJECTED = "Web client rejected request for url '{}'";
   inline constexpr const char* FMT_ERROR_STR_INVALID_DETAIL_VIEW         = "No DetailsView factory for table id '{}'";

   inline constexpr const char* FMT_TABLE_DOWNLOAD_SUCCESSFUL_TOAST       = "Successfully downloaded the following tables:\n{}";
   inline constexpr const char* FMT_TABLE_DOWNLOAD_FAILED_TOAST           = "Failed to download the following tables:\n{}\nSee log file for more details";

   // to make the linters happy, not that it actually improves maintainability.
   inline constexpr int pix_20  = 20;
   inline constexpr int pix_100 = 100;
   inline constexpr int pix_112 = 112;
   inline constexpr int pix_150 = 150;
   inline constexpr int pix_500 = 500;


}  // namespace ctb::constants

// clang-format off
