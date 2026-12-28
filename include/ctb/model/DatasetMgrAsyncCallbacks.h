#pragma once
#include "ctb/ctb.h"
#include "ctb/tables/table_data.h"
#include <expected>
#include <functional>
#include <map>


namespace ctb
{
   // Callback contract for CtDatasetMgr's async operations (asyncDownloadTable, asyncDownloadTables,
   // asyncRetrieveLabelImage, asyncCheckBrowserLogin):
   //
   //  - Callbacks are invoked on a background thread. UI code must marshal results to the UI thread (e.g. CallAfter).
   //  - Each callback is invoked at most once per operation, with either a value or a ctb::Error. An Error with
   //    Category::OperationCanceled means the operation was canceled rather than failing.
   //  - After CtDatasetMgr::requestShutdown(), new operations are ignored (their callbacks are never invoked), and
   //    callbacks for in-flight operations may be skipped entirely.
   //  - After CtDatasetMgr::waitForShutdown() returns, no callback is running and none will be invoked.


   /// @brief notification message that gets sent via callback after a table is downloaded
   struct TableDownloadInfo
   {
      TableId table_id{};
      size_t  file_size{};
   };

   // Used for downloading table files, expected value is the contents of the file
   using TableResult         = std::expected<TableDownloadInfo, ctb::Error>;
   using TableResultCallback = copyable_function<void(TableResult) const>;

   // Used for downloading a batch of table files. Contains one result per requested table, keyed by table.
   using MultiTableResult         = std::map<TableId, TableResult>;
   using MultiTableResultCallback = copyable_function<void(MultiTableResult) const>;


   /// @brief Notification message that ges  sent via callback after a label image is downloaded
   ///        Contains the iamge bytes as well as file metadata
   struct ImageFileContents
   {
      uint64_t    wine_id{};     // wine_id the image is for
      Buffer      contents{};    // binary contents of the file
      fs::path    file_path{};   // path the file was loaded from, or path it should be saved to if image was downloaded
      MaybeString url{};         // will only have a value if this file was downlaoded and should be saved. If empty file was read from disk
   };

   // used for loading (or downloading) images, expected value is the image bytes.
   using ImageResult         = std::expected<ImageFileContents, ctb::Error>;
   using ImageResultCallback = copyable_function<void(ImageResult) const>;


   /// @brief Used for logging into CT.com website.  If first = true, user is logged in and string contains the user name.
   ///        If false, user is notlogged in or status could not be determined.
   using LoginStatus         = std::pair<bool, std::string>;
   using LoginResult         = std::expected<LoginStatus, ctb::Error>;
   using LoginResultCallback = copyable_function<void(LoginResult result)>;


}   // namespace ctb
