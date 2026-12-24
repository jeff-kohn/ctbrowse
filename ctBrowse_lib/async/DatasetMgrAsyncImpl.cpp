#include "DatasetMgrAsyncImpl.h"
#include "async/pipeline_steps.h"

#include <asio/awaitable.hpp>
#include <asio/read.hpp>
#include <asio/use_awaitable.hpp>
#include <exec/static_thread_pool.hpp>
#include <fmt/chrono.h>
#include <fmt/std.h>

#include <algorithm>
#include <chrono>

namespace ctb::async
{

   DatasetMgrAsyncImpl& DatasetMgrAsyncImpl::setTableFolder(const std::string& folder)
   {
      m_table_folder = folder;
      return *this;
   }


   const std::string& DatasetMgrAsyncImpl::getTableFolder() const
   {
      return m_table_folder;
   }


   DatasetMgrAsyncImpl& DatasetMgrAsyncImpl::setLabelImageFolder(const std::string& folder)
   {
      m_label_folder = folder;
      return *this;
   }


   const std::string& DatasetMgrAsyncImpl::getLabelImageFolder() const
   {
      return m_label_folder;
   }


   void DatasetMgrAsyncImpl::asyncDownloadTable(TableId table_id, const CredentialWrapper& cred, TableResultCallback notify_callback)
   {
      // The whole operation is a single pipeline tracked by m_job_scope, starting with the HTTP request (initiated on the
      // io thread). The glaze request itself can't be canceled, but the scope waits for it to finish, and every scheduler
      // hop after it is a cancellation point once shutdown is requested. The request URL is built when the sender is
      // created, so cred doesn't need to outlive this call.
      //
      // Separate callback copies for the value and error paths: operands of the | chain aren't sequenced, so two lambdas
      // must not copy-from and move-from the same variable.
      auto error_callback = notify_callback;
      auto pipeline = starts_on(m_io_pool.get_scheduler(), m_http_client.asyncDownloadTable(table_id, cred, use_sender))
                    | continues_on(m_cpu_pool.get_scheduler())
                    | then(validateHttpResponse)
                    | then(
                         [table_id](auto response)
                         {
                            return createRawTableFromResponse(response, table_id);
                         })
                    | then(convertTableToUtf8)

                    | continues_on(m_io_pool.get_scheduler())
                    | let_value(
                         [this](RawTableData& table) mutable
                         {
                            std::string table_path = getTablePath(m_table_folder, table.table_id).generic_string();
                            return m_io_pool.sndWriteFile(move(table_path), table.data);   // safe - let_value guarantees lifetime of table
                         })

                    | continues_on(m_cpu_pool.get_scheduler())
                    | then(
                         [table_id, callback = move(notify_callback)]([[maybe_unused]] IoManager::WriteFileResult bytes_written) mutable
                         {
                            SPDLOG_DEBUG("Successfully downloaded table '{}'.", getTableDescription(table_id));
                            callback(TableDownloadInfo{ .table_id = table_id, .file_size = bytes_written.value_or(0) });
                         })

                    | let_error(
                         [this, callback = move(error_callback)](std::exception_ptr ep) mutable noexcept
                         {
                            // returns a nested error pipeline that ensures callback happens on cpu_pool and doesn't throw
                            return safeErrorCallback(callback, ep);
                         });

      m_job_scope.spawn(move(pipeline), "downloadTable");
   }


   void DatasetMgrAsyncImpl::asyncRetrieveLabelImage(uint64_t wine_id, ImageResultCallback result_callback)
   {
      auto getImageContents = [this](uint64_t wine_id)
      {
         return sndGetLabelImage(wine_id);
      };

      // NOLINTNEXTLINE [cppcoreguidelines-avoid-reference-coroutine-parameters]	because it's safe with let_value()
      auto saveIfNeeded = [this](ImageFileContents& image_contents) mutable -> exec::task<ImageFileContents>
      {
         // if url is present, we downloaded the file so go ahead and save it (overwrite would be unlikely but OK)
         if (image_contents.url.has_value())
         {
            auto bytes_written = co_await m_io_pool.sndWriteFile(image_contents.file_path.generic_string(), image_contents.contents);

            if (!bytes_written) throw Error(bytes_written.error());
            SPDLOG_DEBUG("CtDatasetMgr::asyncRetrieveLabelImage - saved {} bytes to '{}'", bytes_written.value(), image_contents.file_path);
         }
         // forward the data to the next sender
         co_return move(image_contents);
      };

      auto errorCallback = [this, result_callback](std::exception_ptr& ep) mutable noexcept
      {
         return safeErrorCallback(move(result_callback), move(ep));
      };

      auto pipeline =
         just(wine_id)
         | continues_on(m_io_pool.get_scheduler())
         | let_value(getImageContents)
         | let_value(saveIfNeeded)
         | continues_on(m_cpu_pool.get_scheduler())
         | then(result_callback)
         | let_error(errorCallback);

      m_job_scope.spawn(move(pipeline), "retrieveLabelImage");
   }


   void DatasetMgrAsyncImpl::asyncCheckBrowserLogin(CredentialWrapper cred, LoginResultCallback result_callback)
   {
      auto doLogin = [this](CredentialWrapper& cred)
      {
         return m_browser.sndAttemptLogin(move(cred));
      };
      auto errorCallback = [this, result_callback](std::exception_ptr& ep) noexcept
      {
         return safeErrorCallback(move(result_callback), move(ep));
      };

      auto pipeline =
         just(move(cred))
         | continues_on(m_io_pool.get_scheduler())
         | let_value(doLogin)
         | continues_on(m_cpu_pool.get_scheduler())
         | then(result_callback)   // NOLINT [clang-analyzer-cplusplus.NewDeleteLeaks]
         | let_error(errorCallback);

      m_job_scope.spawn(move(pipeline), "checkBrowserLogin");
   }


   void DatasetMgrAsyncImpl::startBrowser(std::string browser_path, std::string data_dir, int32_t port)
   {
      m_browser.start(browser_path, data_dir, port);
   }


   bool DatasetMgrAsyncImpl::requestShutdown()
   {
      if (shutdownRequested()) return true;

      m_job_scope.requestStop();
      m_browser.stop();
      return true;
   }


   bool DatasetMgrAsyncImpl::shutdownRequested() const
   {
      return m_job_scope.stopRequested();
   }


   DatasetMgrAsyncImpl::~DatasetMgrAsyncImpl() noexcept
   {
      try
      {
         // Normally the app has already called waitForShutdown() during exit. If not, do it now, so that by the time members
         // are destroyed all async work has drained and the io thread has been joined: nothing can call back into them.
         if (!m_shutdown_complete) waitForShutdown(DEFAULT_SHUTDOWN_TIMEOUT);
      }
      catch (...)   // NOLINT [bugprone-empty-catch] destructor must not throw
      {}
   }


   bool DatasetMgrAsyncImpl::waitForShutdown(std::chrono::milliseconds timeout)
   {
      using std::chrono::steady_clock;

      if (m_shutdown_complete) return true;

      requestShutdown();

      // 1. Drain pipelines first, since they may be waiting on browser operations, then the browser's own background work.
      // 2. Join the io thread, letting it finish anything outstanding that isn't tracked by a scope (e.g. the websocket
      //    close handshake and its on_close callback).
      // All steps share one deadline, except that the io thread always gets a short grace period.
      const auto deadline  = steady_clock::now() + timeout;
      const auto remaining = [deadline]
      {
         return std::max(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - steady_clock::now()),
                         std::chrono::milliseconds::zero());
      };

      const bool jobs_drained    = m_job_scope.waitIdle(remaining());
      const bool browser_drained = m_browser.waitIdle(remaining());
      const bool io_finished     = m_io_pool.shutdown(std::max(remaining(), MIN_IO_SHUTDOWN_GRACE));

      // Everything that can be done has been done; don't repeat it in the destructor even if something timed out.
      m_shutdown_complete = true;

      if (!jobs_drained or !browser_drained or !io_finished)
      {
         log::warn("DatasetMgrAsyncImpl::waitForShutdown didn't complete cleanly within {} (pipelines drained: {}, browser "
                   "drained: {}, io thread finished: {}).",
                   timeout,
                   jobs_drained,
                   browser_drained,
                   io_finished);
         return false;
      }

      SPDLOG_DEBUG("DatasetMgrAsyncImpl::waitForShutdown - all async work drained and io thread finished.");
      return true;
   }


   /// @brief Retrieve the requested label image
   ///
   /// The file will be read from disk if it exists on cache, otherwise it will be
   /// downloaded from CellarTracker.com
   /// @param wine_id -  the id of the wine to retrieve an image for
   /// @return - struct containing the image file's contents as well as some metadata
   /// @throw - ctb::Error if file couldn't be read from disk or downloaded
   exec::task<ImageFileContents> DatasetMgrAsyncImpl::sndGetLabelImage(uint64_t wine_id) noexcept(false)
   {
      // Honor the stop token of whoever is awaiting us (the job scope's, for pipelines spawned into it) rather than checking
      // global shutdown state, so this also works for per-request cancellation. Completes the task as stopped.
      if (auto stop_token = co_await stdexec::read_env(stdexec::get_stop_token); stop_token.stop_requested())
      {
         co_await stdexec::just_stopped();
      }

      ImageFileContents retval{ .wine_id = wine_id };

      // try to read the file locally first.
      auto local_path         = buildLabelPath(m_label_folder, wine_id);
      auto local_cache_result = co_await m_io_pool.sndReadFile(local_path);
      if (local_cache_result)
      {
         retval.file_path = move(local_path);
         retval.contents  = move(*local_cache_result);

         co_return retval;
      }

      SPDLOG_DEBUG("CtDatasetMgr::AsyncImpl::sndGetLabelImage couldn't read local file '{}', will attempt to download label.", local_path);
      HttpFileContents file_contents = co_await m_browser.sndDownloadLabel(wine_id);
      retval.url                     = file_contents.original_url;
      retval.file_path               = local_path;

      // stdexec::on is a roundtrip scheduler, this will get executed on cpu_pool and then we'll continue on original scheduler.
      retval.contents = co_await stdexec::on(m_cpu_pool.get_scheduler(), just(move(file_contents)) | then(decodeResourceContents));

      co_return retval;
   }

}   // namespace ctb::async


