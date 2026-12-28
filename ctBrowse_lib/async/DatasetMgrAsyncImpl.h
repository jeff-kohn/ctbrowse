#pragma once
#include "ctb/ctb.h"
#include "ctb/model/DatasetMgrAsyncCallbacks.h"
#include "ctb/tables/table_data.h"

#include "browser/CellarTrackerBrowser.h"

#include "async/HttpDownloader.h"
#include "async/IoManager.h"
#include "async/pipeline_steps.h"
#include "async/TaskScope.h"
#include <exec/static_thread_pool.hpp>

#include <span>

namespace ctb::async
{

   /// @brief private implementation class for the async operations supported by CtDatasetMgr
   class DatasetMgrAsyncImpl
   {
   public:
      static constexpr uint32_t NUM_CPU_THREADS = 2;
      static constexpr uint32_t NUM_IO_THREADS  = 1;

      /// @brief timeout used by the destructor if waitForShutdown() wasn't called explicitly
      static constexpr auto DEFAULT_SHUTDOWN_TIMEOUT = std::chrono::milliseconds{ 5000 };

      /// @brief minimum time the io thread gets to finish outstanding work during waitForShutdown(), even if the drain
      ///        steps used up the rest of the timeout
      static constexpr auto MIN_IO_SHUTDOWN_GRACE = std::chrono::milliseconds{ 250 };


      /// @brief Specify the location for table files.
      DatasetMgrAsyncImpl& setTableFolder(const std::string& folder);


      /// @brief returns the location used for loading data files from disk
      const std::string& getTableFolder() const;


      /// @brief specify the location for label images. Environment variables will be expanded
      ///
      /// @throws ctb::Error if the folder doesn't exist and can't be created.
      DatasetMgrAsyncImpl& setLabelImageFolder(const std::string& folder);


      /// @brief returns the location used for loading label images from disk
      const std::string& getLabelImageFolder() const;


      /// @brief download a table file from CT website
      void asyncDownloadTable(TableId table_id, const CredentialWrapper& cred, TableResultCallback notify_callback);


      /// @brief download multiple table files from CT website concurrently, then invoke the callback once with all results
      ///
      /// A failed download doesn't affect the others. The result contains one entry per (distinct) requested table.
      void asyncDownloadTables(std::span<const TableId> table_ids, const CredentialWrapper& cred, MultiTableResultCallback notify_callback);


      /// @brief download a label image from CT website
      void asyncRetrieveLabelImage(uint64_t wine_id, ImageResultCallback result_callback);


      /// @brief Navigates to CT.com and logs in with the supplied credentials if browser isn't already logged into CT
      /// @param cred - creds to use
      void asyncCheckBrowserLogin(CredentialWrapper cred, LoginResultCallback result_callback);


      /// @brief Sender that can be used to safely notify an async caller about an error during the operation
      ///        This sender will signal the callback with the error information, ensuring that the callback
      ///        happens on a CPU pool thread and that no uncaught exceptions escape.
      template<typename CallbackT>
      auto safeErrorCallback(CallbackT&& callback, std::exception_ptr ep) noexcept
      {
         return ctb::async::safeErrorCallback(m_cpu_pool.get_scheduler(), std::forward<CallbackT>(callback), move(ep));
      }


      /// @brief start the headless browser for async image downloads
      void startBrowser(std::string browser_path, std::string data_dir, int32_t port);


      /// @brief Initiates shutdown of async IO services in the background.
      /// @return true if shutdown commencing, false if something went wrong.
      bool requestShutdown();


      /// @brief indicates whether shutdown is in progress (or already completed)
      bool shutdownRequested() const;


      /// @brief requests shutdown (if not already requested), blocks until all in-flight async work has finished, then
      ///        joins the io thread. Gives up waiting when the timeout elapses.
      ///
      /// Call from the UI thread during app exit, before tearing down shared infrastructure like logging. Only does
      /// the work once; later calls return immediately. No async operations can be started afterward.
      /// @return - true if everything finished cleanly, false if anything timed out.
      bool waitForShutdown(std::chrono::milliseconds timeout);

      DatasetMgrAsyncImpl() = default;
      ~DatasetMgrAsyncImpl() noexcept;
      DatasetMgrAsyncImpl(DatasetMgrAsyncImpl&)                  = delete;
      DatasetMgrAsyncImpl(DatasetMgrAsyncImpl&&)                 = delete;
      DatasetMgrAsyncImpl& operator=(const DatasetMgrAsyncImpl&) = delete;
      DatasetMgrAsyncImpl& operator=(DatasetMgrAsyncImpl&&)      = delete;

   private:
      // ordering is important here not only for initialization but also teardown
      IoManager                m_io_pool{};
      exec::static_thread_pool m_cpu_pool{ NUM_CPU_THREADS };
      async::TaskScope         m_job_scope{};
      CellarTrackerBrowser     m_browser{ m_io_pool.get_context() };
      HttpDownloader           m_http_client{ m_io_pool.get_executor() };
      std::string              m_label_folder{ ctb::format("{}/Labels", constants::CURRENT_DIRECTORY) };
      std::string              m_table_folder{ constants::CURRENT_DIRECTORY };
      bool                     m_shutdown_complete{ false };   // UI thread only: set once waitForShutdown() has run

      /// @brief Get the file contents for the specified wine label.
      exec::task<ImageFileContents> sndGetLabelImage(uint64_t wine_id) noexcept(false);

      /// @brief Sender that downloads a table file and saves it to the table folder.
      ///
      /// Completes with set_value(TableResult): failures are reported as an unexpected ctb::Error rather than through
      /// the error channel, so one failed table doesn't cancel the others in a batch. Completes stopped if canceled.
      /// The request URL is built when the sender is created, so cred doesn't need to outlive this call.
      auto sndDownloadTable(TableId table_id, const CredentialWrapper& cred);
   };

}   // namespace ctb::async

