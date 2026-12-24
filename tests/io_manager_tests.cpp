// Tests for IoManager::shutdown(): the io thread should finish outstanding work on its own and be joined, falling back to
// io_context::stop() only on timeout.

#include "async/IoManager.h"

#include <asio/co_spawn.hpp>
#include <asio/steady_timer.hpp>
#include <asio/use_awaitable.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/asio/use_sender.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

#include <atomic>
#include <chrono>
#include <exception>
#include <system_error>
#include <thread>


namespace ctb::tests
{
   namespace
   {
      using namespace std::chrono_literals;
      using std::chrono::steady_clock;

      template<typename FuncT>
      auto timeIt(FuncT&& func)
      {
         const auto start  = steady_clock::now();
         auto       result = std::forward<FuncT>(func)();
         return std::pair{ result, steady_clock::now() - start };
      }
   }   // namespace


   TEST_CASE("IoManager::shutdown returns promptly when idle", "[async][io_manager]")
   {
      async::IoManager io{};
      const auto [clean, elapsed] = timeIt(
         [&io]
         {
            return io.shutdown(2s);
         });
      CHECK(clean);
      CHECK(elapsed < 500ms);
   }


   TEST_CASE("IoManager::shutdown is idempotent", "[async][io_manager]")
   {
      async::IoManager io{};
      CHECK(io.shutdown(2s));
      CHECK(io.shutdown(2s));   // already joined: returns immediately
   }


   TEST_CASE("IoManager::shutdown lets canceled work finish instead of abandoning it", "[async][io_manager]")
   {
      // The scope must outlive the IoManager only if work could be abandoned; here it drains before shutdown returns,
      // so normal declaration order is fine.
      exec::async_scope scope{};
      async::IoManager  io{};
      std::atomic<bool> coroutine_finished{ false };

      auto ctx = io.get_context();
      scope.spawn(asio::co_spawn(
                     *ctx,
                     [ctx, &coroutine_finished]() -> asio::awaitable<void>   // NOLINT [cppcoreguidelines-avoid-capturing-lambda-coroutines]
                     {
                        try
                        {
                           asio::steady_timer timer{ *ctx, 1h };
                           co_await timer.async_wait(asio::use_awaitable);
                        }
                        catch (...)
                        {
                           coroutine_finished = true;   // canceled: operation_aborted
                           throw;
                        }
                     },
                     exec::asio::use_sender)
                  | stdexec::then([](std::exception_ptr) noexcept {})
                  | stdexec::upon_error([](std::exception_ptr) noexcept {}));

      std::this_thread::sleep_for(50ms);   // let the coroutine suspend on the timer
      scope.request_stop();

      const auto [clean, elapsed] = timeIt(
         [&io]
         {
            return io.shutdown(2s);
         });
      CHECK(clean);                // run() returned on its own; no stop() fallback
      CHECK(elapsed < 1s);
      CHECK(coroutine_finished);   // the coroutine actually ran to completion on the io thread
   }


   TEST_CASE("IoManager::shutdown falls back to stop() when work is still outstanding", "[async][io_manager]")
   {
      async::IoManager io{};

      // a plain asio wait nobody cancels: run() can't return on its own.
      asio::steady_timer timer{ io.get_executor(), 1h };
      timer.async_wait([](std::error_code) {});

      const auto [clean, elapsed] = timeIt(
         [&io]
         {
            return io.shutdown(200ms);
         });
      CHECK_FALSE(clean);    // needed the fallback
      CHECK(elapsed < 1s);   // but didn't hang
   }

}   // namespace ctb::tests
