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


   // Defined before its first use because the return type is deduced.
   auto DatasetMgrAsyncImpl::sndDownloadTable(TableId table_id, const CredentialWrapper& cred)
   {
      // Starts with the HTTP request (initiated on the io thread). The glaze request itself can't be canceled, but every
      // scheduler hop after it is a cancellation point once a stop is requested. The request URL is built here, when the
      // sender is created, so cred doesn't need to outlive this call. UTF-8 conversion runs on the cpu pool, since it's
      // too expensive for the single io thread.
      return starts_on(m_io_pool.get_scheduler(), m_http_client.asyncDownloadTable(table_id, cred, use_sender))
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
                [this](RawTableData& table)
                {
                   std::string table_path = getTablePath(m_table_folder, table.table_id).generic_string();
                   return m_io_pool.sndWriteFile(move(table_path), table.data);   // safe - let_value guarantees lifetime of table
                })

           | then(
                [table_id](IoManager::WriteFileResult bytes_written) -> TableResult
                {
                   if (!bytes_written) return std::unexpected{ move(bytes_written.error()) };

                   SPDLOG_DEBUG("Successfully downloaded table '{}'.", getTableDescription(table_id));
                   return TableDownloadInfo{ .table_id = table_id, .file_size = *bytes_written };
                })

           // Report failures as a value rather than through the error channel, so that in a batch one failed table doesn't
           // affect the others (and so the sender can be passed to stdexec::spawn, which doesn't accept senders that can fail).
           | upon_error(
                [](std::exception_ptr ep) noexcept -> TableResult
                {
                   return std::unexpected{ packageError(ep) };
                });
   }


   void DatasetMgrAsyncImpl::asyncDownloadTable(TableId table_id, const CredentialWrapper& cred, TableResultCallback notify_callback)
   {
      // sndDownloadTable() reports failure as a value, so the callback receives either outcome via then(). If the callback
      // itself throws, TaskScope logs it (it isn't invoked a second time).
      auto pipeline = sndDownloadTable(table_id, cred) | continues_on(m_cpu_pool.get_scheduler()) | then(move(notify_callback));

      m_job_scope.spawn(move(pipeline), "downloadTable");
   }


   namespace
   {
      /// @brief Runs a set of table downloads concurrently, and completes with all of their results once every one of them
      ///        has finished.
      ///
      /// Each sender must complete with set_value(TableResult) or set_stopped(), never set_error (see sndDownloadTable()),
      /// so one failed download doesn't affect the others. A download that's canceled has an OperationCanceled error in its
      /// map entry. The senders are created by the caller, so the credential used to build their request URLs doesn't
      /// need to be kept alive (or copied) for the duration of the batch.
      template<stdexec::sender SenderT>
      auto sndRunTableDownloads(std::map<TableId, SenderT> downloads) -> exec::task<MultiTableResult>
      {
         // Every entry is added up front, before any download starts, so no synchronization is needed. join() makes all of those
         // writes visible here. A download that's canceled before it completes leaves its entry with this default value.
         MultiTableResult results{};
         for (const auto& table_id : downloads | vws::keys)
         {
            results.try_emplace(table_id,
                                std::unexpected{ Error{ constants::ERROR_STR_OPERATION_CANCELED, Error::Category::OperationCanceled } });
         }

         // Work spawned into the scope only sees the scope's stop source, so forward our own stop token (i.e. m_job_scope's)
         // to it. Declared after scope so it's destroyed first.
         stdexec::counting_scope scope{};
         auto stop_link = linkStopRequest(co_await stdexec::read_env(stdexec::get_stop_token), scope);

         for (auto& [table_id, download] : downloads)
         {
            auto& result = results.at(table_id);

            // spawn() can throw (e.g. bad_alloc). Record that against this table and keep going, so we always reach
            // join(): destroying a counting_scope that has been used but not joined terminates the program.
            try
            {
               stdexec::spawn(move(download)
                                 | then(
                                    [&result](TableResult table_result) noexcept
                                    {
                                       result = move(table_result);
                                    }),
                              scope.get_token());
            }
            catch (...)
            {
               result = std::unexpected{ packageError() };
            }
         }

         co_await scope.join();
         co_return results;
      }

   }   // namespace


   void DatasetMgrAsyncImpl::asyncDownloadTables(std::span<const TableId> table_ids,
                                                 const CredentialWrapper& cred,
                                                 MultiTableResultCallback notify_callback)
   {
      // Build the download senders now, while cred is valid (each one only holds its request URL). Keying them by table
      // also collapses any duplicate table ids into a single download.
      using DownloadSender = decltype(sndDownloadTable(TableId{}, cred));
      std::map<TableId, DownloadSender> downloads{};
      for (auto table_id : table_ids)
      {
         if (!downloads.contains(table_id)) downloads.emplace(table_id, sndDownloadTable(table_id, cred));
      }

      // The task resumes on the scheduler it was started on, so the callback is invoked on the cpu pool. m_job_scope's stop
      // token is forwarded to the task, which forwards it to the individual downloads.
      auto pipeline = starts_on(m_cpu_pool.get_scheduler(), sndRunTableDownloads(move(downloads))) | then(move(notify_callback));

      m_job_scope.spawn(move(pipeline), "downloadTables");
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
         return safeErrorCallback(move(result_callback), ep);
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
      auto errorCallback = [this, result_callback](std::exception_ptr& ep) mutable noexcept
      {
         return safeErrorCallback(move(result_callback), ep);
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


