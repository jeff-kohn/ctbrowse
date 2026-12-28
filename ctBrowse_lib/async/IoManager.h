#pragma once

#include "AsioPipelineScheduler.h"
#include "ctb/ctb.h"

#include <asio/any_io_executor.hpp>
#include <asio/executor_work_guard.hpp>
#include <asio/io_context.hpp>
#include <exec/asio/use_sender.hpp>
#include <exec/task.hpp>
#include <openssl/crypto.h>

#include <chrono>
#include <expected>
#include <future>
#include <memory>
#include <thread>


namespace ctb::async
{

   /// @brief Class for running ASIO network/IO tasks on a background thread. Uses a jthread to
   ///        run an io_context in the background with a work_guard to keep it alive.
   ///
   /// Can be used as a bridge for different async I/O approaches since it supports:
   ///   a) getting an any_executor
   ///   b) getting a stdexec scheduler
   ///   c) getting a shared_ptr to the io_context itself
   ///
   /// This class also implements some stdexec sender/coroutine methods for file I/O. These senders
   /// are non-throwing and always return an expected<result, ctb::Error> so that error handling approach
   /// can be left to the caller.
   ///
   class IoManager
   {
   public:
      using ContextPtr = std::shared_ptr<asio::io_context>;


      /// @brief get an executor to run tasks on
      [[nodiscard]] asio::any_io_executor get_executor() const;

      // For passing explicitly to stream_file or co_spawn
      [[nodiscard]] ContextPtr get_context();

      // for stdexec pipelines
      AsioPipelineScheduler get_scheduler() const;


      /// @brief The result type for sndReadFile
      using ReadFileResult = std::expected<Buffer, ctb::Error>;

      /// @brief stdexec sender to read a file into a buffer.
      /// @param file_path - path the file to load
      /// @return  sender to retrieve the result asynchronously
      [[nodiscard]] exec::task<ReadFileResult> sndReadFile(fs::path file_path) const noexcept;


      /// @brief return type for sndWriteFile, expected value is bytes written
      using WriteFileResult = std::expected<size_t, Error>;

      /// @brief asynchronously write a file to disk.
      ///        Note that the buf param is a universal/forwarding ref, which could bind to a reference if you're not careful.
      ///        This is fine if the reference is coming from let_value() or a local var inside a coroutine that co_awaits.
      ///        For other scenarios such as passing a function parameter that is a reference, extra care should be taken.
      template<rng::range RngT>
      [[nodiscard]] exec::task<WriteFileResult>
      sndWriteFile(std::string file_path, RngT&& buf) const noexcept   // NOLINT [cppcoreguidelines-avoid-reference-coroutine-parameters]
      {
         try
         {
            asio::stream_file file{ get_executor(), file_path,
                                    asio::stream_file::write_only | asio::stream_file::create | asio::stream_file::truncate };
            co_return co_await asio::async_write(
               file, asio::buffer(std::forward<RngT>(buf)),
               exec::asio::use_sender);   // NOLINT(clang-analyzer-core.StackAddressEscape)
                                          // false positive in exec::asio::use_sender internals
         }
         catch (...)
         {
            auto err     = packageError();
            err.category = Error::Category::FileError;
            co_return std::unexpected{ std::move(err) };
         }
      }

      /// @brief lets the io thread finish its outstanding work, then joins it.
      ///
      /// Releases the work guard so io_context::run() returns once all pending operations have completed, and waits up to
      /// timeout for that. On timeout, falls back to io_context::stop() (abandoning any remaining handlers) before joining.
      /// Callers should cancel/drain their async work first so the fallback isn't needed.
      ///
      /// Idempotent. Must not be called from the io thread itself.
      /// @return true if the io thread finished its work on its own, false if the stop() fallback was needed or the
      ///         call was invalid.
      bool shutdown(std::chrono::milliseconds timeout) noexcept;

      /// @brief default timeout used by the destructor if shutdown() wasn't called explicitly
      static constexpr auto DEFAULT_SHUTDOWN_TIMEOUT = std::chrono::milliseconds{ 2000 };

      ~IoManager();

      // no copy or move
      IoManager()                            = default;
      IoManager(IoManager&)                  = delete;
      IoManager(IoManager&&)                 = delete;
      IoManager& operator=(const IoManager&) = delete;
      IoManager& operator=(IoManager&&)      = delete;

   private:
      using WorkGuard = asio::executor_work_guard<asio::io_context::executor_type>;

      // declaration order matters: the thread starts running during construction and uses the members above it.
      ContextPtr         m_ctx{ std::make_shared<ContextPtr::element_type>(1) };
      WorkGuard          m_work_guard{ asio::make_work_guard(*m_ctx) };
      std::promise<void> m_thread_finished{};   // set when run() returns, so shutdown() can wait with a timeout
      std::future<void>  m_thread_finished_future{ m_thread_finished.get_future() };
      std::jthread       m_thread{
         [this]
         {
            m_ctx->run();
            OPENSSL_thread_stop();   // release this thread's OpenSSL TLS state (required since OpenSSL is statically linked)
            m_thread_finished.set_value();
         }
      };
   };

}   // namespace ctb::async
