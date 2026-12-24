#include "IoManager.h"

#include <fmt/chrono.h>


namespace ctb::async
{

   asio::any_io_executor IoManager::get_executor() const
   {
      return m_ctx->get_executor();
   }


   IoManager::ContextPtr IoManager::get_context()
   {
      return m_ctx;
   }


   AsioPipelineScheduler IoManager::get_scheduler() const
   {
      return AsioPipelineScheduler{ get_executor() };   // NOLINT(clang-analyzer-core.StackAddressEscape) false positive, any_io_executor is stored by value
   }


   exec::task<IoManager::ReadFileResult> IoManager::sndReadFile(fs::path file_path) const noexcept
   {
      try
      { 
         if (!fs::exists(file_path))
         {
            co_return std::unexpected{
               Error{ ERROR_FILE_NOT_FOUND, Error::Category::FileError, "File \"{}\" not found.", file_path.generic_string() }
            };
         }

         asio::stream_file file{ get_executor(), file_path.generic_string(), asio::stream_file::read_only };

         auto   file_size = file.size();
         Buffer buf(file_size);

         co_await asio::async_read(file, asio::buffer(buf), exec::asio::use_sender);   // NOLINT(clang-analyzer-core.StackAddressEscape) false positive in exec::asio::use_sender internals
         co_return buf;
      }
      catch (...)
      {
         auto err     = packageError();
         err.category = Error::Category::FileError;
         co_return std::unexpected{ std::move(err) };
      }
   }

   bool IoManager::shutdown(std::chrono::milliseconds timeout) noexcept
   {
      try
      {
         if (!m_thread.joinable()) return true;   // already shut down

         if (std::this_thread::get_id() == m_thread.get_id())
         {
            SPDLOG_DEBUG("IoManager::shutdown called from the io thread, which can't join itself.");
            return false;
         }

         // Let run() return on its own once outstanding work completes, so pending handlers run instead of being abandoned.
         m_work_guard.reset();

         bool finished_cleanly = true;
         if (m_thread_finished_future.wait_for(timeout) != std::future_status::ready)
         {
            log::warn("IoManager: io thread still had outstanding work after {}, stopping io_context.", timeout);
            m_ctx->stop();
            finished_cleanly = false;
         }

         m_thread.join();
         return finished_cleanly;
      }
      catch (...)
      {
         SPDLOG_DEBUG("IoManager::shutdown caught an exception: {}", packageError().formattedMessage());
         return false;
      }
   }


   IoManager::~IoManager()
   {
      shutdown(DEFAULT_SHUTDOWN_TIMEOUT);
   }

}   // namespace ctb::async
