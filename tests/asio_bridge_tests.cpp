// Tests for the generic asio/stdexec adapters in async/asio_bridge.h and async/TaskScope.h

#include "async/IoManager.h"
#include "async/TaskScope.h"
#include "async/asio_bridge.h"

#include <asio/steady_timer.hpp>
#include <asio/use_awaitable.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>

#include <atomic>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <thread>


namespace ctb::tests
{
   using namespace std::chrono_literals;


   TEST_CASE("sndCoSpawn completes with the coroutine's return value", "[async][asio_bridge]")
   {
      async::IoManager io{};
      auto [value] = stdexec::sync_wait(async::sndCoSpawn(*io.get_context(),
                                                          []() -> asio::awaitable<int>
                                                          {
                                                             co_return 42;
                                                          }))
                        .value();
      CHECK(value == 42);
   }


   TEST_CASE("sndCoSpawn completes with set_value() for awaitable<void>", "[async][asio_bridge]")
   {
      async::IoManager io{};
      auto             result = stdexec::sync_wait(async::sndCoSpawn(*io.get_context(),
                                                                     []() -> asio::awaitable<void>
                                                                     {
                                                            co_return;
                                                                     }));
      CHECK(result.has_value());
   }


   TEST_CASE("sndCoSpawn turns a coroutine exception into set_error", "[async][asio_bridge]")
   {
      async::IoManager io{};

      auto throwing_coro = []() -> asio::awaitable<int>
      {
         throw std::runtime_error{ "boom" };
         co_return 0;   // NOLINT [clang-diagnostic-unreachable-code] makes this a coroutine
      };

      CHECK_THROWS_AS(stdexec::sync_wait(async::sndCoSpawn(*io.get_context(), throwing_coro)), std::runtime_error);
   }


   TEST_CASE("TaskScope::spawnCoro work is canceled by requestStop and drained by waitIdle", "[async][task_scope]")
   {
      async::IoManager io{};
      async::TaskScope tasks{};
      auto             ctx = io.get_context();

      tasks.spawnCoro(
         *ctx,
         [ctx]() -> asio::awaitable<void>   // NOLINT [cppcoreguidelines-avoid-capturing-lambda-coroutines]
         {
            asio::steady_timer timer{ *ctx, 1h };
            co_await timer.async_wait(asio::use_awaitable);
         },
         "timer");

      CHECK_FALSE(tasks.waitIdle(50ms));   // still waiting on the timer
      CHECK(tasks.requestStop());
      CHECK(tasks.stopRequested());
      CHECK(tasks.waitIdle(1s));   // canceled timer -> coroutine exits -> scope empties
   }


   TEST_CASE("TaskScope::spawn absorbs errors instead of terminating", "[async][task_scope]")
   {
      async::TaskScope tasks{};
      tasks.spawn(stdexec::just_error(std::make_exception_ptr(std::runtime_error{ "boom" })), "error");
      CHECK(tasks.waitIdle(1s));
   }


   TEST_CASE("sndPostWithoutCancellation work still runs after the scope is stopped", "[async][asio_bridge][task_scope]")
   {
      async::IoManager  io{};
      async::TaskScope  tasks{};
      std::atomic<bool> ran{ false };

      tasks.spawn(async::sndPostWithoutCancellation(*io.get_context())
                     | stdexec::then(
                        [&ran]() noexcept
                        {
                           ran = true;
                        }),
                  "cleanup");
      tasks.requestStop();

      CHECK(tasks.waitIdle(1s));
      CHECK(ran);
   }

}   // namespace ctb::tests
