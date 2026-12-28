// Isolation tests for stop-request propagation from an exec::async_scope into asio coroutines launched via
// asio::co_spawn(..., exec::asio::use_sender). This is the mechanism HeadlessBrowser::spawnCoro() relies on.
//
// These tests deliberately use only asio + stdexec (no ctBrowse code), so a failure points at the library
// interaction rather than at our implementation.

#include <asio/any_completion_handler.hpp>
#include <asio/associated_cancellation_slot.hpp>
#include <asio/async_result.hpp>
#include <asio/co_spawn.hpp>
#include <asio/dispatch.hpp>
#include <asio/executor_work_guard.hpp>
#include <asio/io_context.hpp>
#include <asio/post.hpp>
#include <asio/steady_timer.hpp>
#include <asio/use_awaitable.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/asio/use_sender.hpp>
#include <exec/async_scope.hpp>
#include <exec/start_detached.hpp>
#include <stdexec/execution.hpp>

#include <atomic>
#include <chrono>
#include <exception>
#include <future>
#include <memory>
#include <system_error>
#include <thread>
#include <unordered_map>


namespace ctb::tests
{
   namespace
   {
      using namespace std::chrono_literals;

      constexpr auto DRAIN_TIMEOUT   = 1s;
      constexpr int  RACE_ITERATIONS = 50;


      /// io_context running on a background thread, like IoManager.
      struct IoThread
      {
         asio::io_context                                           ctx{ 1 };
         asio::executor_work_guard<asio::io_context::executor_type> guard{ ctx.get_executor() };
         std::jthread                                               thread{ [this]
                                                                            {
                                 ctx.run();
                              } };

         IoThread()                           = default;
         IoThread(const IoThread&)            = delete;
         IoThread& operator=(const IoThread&) = delete;
         IoThread(IoThread&&)                 = delete;
         IoThread& operator=(IoThread&&)      = delete;

         ~IoThread()
         {
            guard.reset();
            ctx.stop();   // tests that fail leave work behind; don't hang the test run
         }
      };


      /// how a spawned coroutine finished, as observed by the stdexec pipeline
      enum class Outcome : int
      {
         Pending,
         Value,       // coroutine returned normally
         Exception,   // coroutine exited with an exception (e.g. operation_aborted from cancellation)
         Error,       // set_error
         Stopped,     // set_stopped
      };


      /// blocks until the sender completes or the timeout elapses (same approach as senders::syncWaitFor)
      template<stdexec::sender SenderT>
      bool waitFor(SenderT&& sndr, std::chrono::milliseconds timeout)
      {
         auto done   = std::make_shared<std::promise<void>>();
         auto future = done->get_future();
         exec::start_detached(std::forward<SenderT>(sndr)
                              | stdexec::then(
                                 [done]() noexcept
                                 {
                                    done->set_value();
                                 }));
         return future.wait_for(timeout) == std::future_status::ready;
      }


      /// spawn an asio coroutine into the scope the same way HeadlessBrowser::spawnCoro() does
      template<typename CoroFnT>
      void spawnCoro(exec::async_scope& scope, asio::io_context& ctx, CoroFnT&& coro_fn, std::atomic<Outcome>& outcome)
      {
         scope.spawn(asio::co_spawn(ctx, std::forward<CoroFnT>(coro_fn), exec::asio::use_sender)
                     | stdexec::then(
                        [&outcome](std::exception_ptr ep) noexcept
                        {
                           outcome = ep ? Outcome::Exception : Outcome::Value;
                        })
                     | stdexec::upon_error(
                        [&outcome](std::exception_ptr) noexcept
                        {
                           outcome = Outcome::Error;
                        })
                     | stdexec::upon_stopped(
                        [&outcome]() noexcept
                        {
                           outcome = Outcome::Stopped;
                        }));
      }


      /// Mimics HeadlessBrowser::coroSendCommand(): async_initiate stores the handler in a map and registers a
      /// cancellation slot handler that completes it with operation_aborted. No "response" ever arrives.
      struct PendingCommands
      {
         using Handler = asio::any_completion_handler<void(std::error_code)>;

         asio::io_context&                ctx;
         std::unordered_map<int, Handler> handlers{};
         int                              next_id{ 1 };
         std::atomic<int>                 slot_handler_calls{ 0 };

         asio::awaitable<void> coroWaitForResponse(bool dispatch_first = true)
         {
            if (dispatch_first)
            {
               co_await asio::dispatch(ctx, asio::use_awaitable);   // same as coroSendCommand
            }

            co_await asio::async_initiate<decltype(asio::use_awaitable), void(std::error_code)>(
               [this](auto handler)
               {
                  const int id = next_id++;

                  // Store first: constructing the any_completion_handler installs its own cancellation_state on the
                  // handler's slot, replacing anything assigned there earlier. Assign to the stored handler's slot.
                  auto& stored = handlers[id];
                  stored       = std::move(handler);
                  if (auto slot = asio::get_associated_cancellation_slot(stored); slot.is_connected())
                  {
                     slot.assign(
                        [this, id](asio::cancellation_type type)
                        {
                           ++slot_handler_calls;
                           if (type == asio::cancellation_type::none) return;
                           // post (not dispatch): complete() clears this slot, which must not happen while this
                           // cancellation handler is still executing.
                           asio::post(ctx,
                                      [this, id]
                                      {
                                         complete(id, asio::error::operation_aborted);
                                      });
                        });
                  }
               },
               asio::use_awaitable);
         }

         void complete(int id, std::error_code ec)
         {
            auto it = handlers.find(id);
            if (it == handlers.end()) return;
            auto handler = std::move(it->second);
            handlers.erase(it);
            asio::get_associated_cancellation_slot(handler).clear();
            asio::post(ctx,
                       [h = std::move(handler), ec]() mutable
                       {
                          std::move(h)(ec);
                       });
         }
      };


      enum class StopTiming
      {
         Immediate,      // request_stop() right after spawn() on the same (non-io) thread: the HeadlessBrowser::stop() case
         AfterSuspend,   // request_stop() after the coroutine has had time to suspend
      };


      /// Runs one spawn + stop cycle. Returns true if the scope drained after the stop request.
      ///
      /// On failure the scope is intentionally leaked: destroying a non-empty async_scope asserts, and the pending
      /// coroutine still references it.
      template<typename MakeCoroFnT>
      bool runCycle(IoThread& io, StopTiming timing, MakeCoroFnT&& make_coro, Outcome& outcome_out)
      {
         auto scope   = std::make_unique<exec::async_scope>();
         auto outcome = std::make_unique<std::atomic<Outcome>>(Outcome::Pending);

         spawnCoro(*scope, io.ctx, make_coro(), *outcome);
         if (timing == StopTiming::AfterSuspend)
         {
            std::this_thread::sleep_for(100ms);
         }
         scope->request_stop();

         const bool drained = waitFor(scope->on_empty(), DRAIN_TIMEOUT);
         outcome_out        = outcome->load();
         if (!drained)
         {
            // is the io thread still processing handlers, or is it blocked?
            auto probe = std::make_shared<std::promise<void>>();
            auto fut   = probe->get_future();
            asio::post(io.ctx,
                       [probe]
                       {
                          probe->set_value();
                       });
            UNSCOPED_INFO("io thread responsive after failed drain: " << (fut.wait_for(1s) == std::future_status::ready));

            (void)scope.release();     // NOLINT [bugprone-unused-return-value] intentional leak, see above
            (void)outcome.release();   // NOLINT [bugprone-unused-return-value] referenced by the pending pipeline
         }
         return drained;
      }

   }   // namespace


   TEST_CASE("async_scope stop cancels co_spawn'd timer wait (stop after suspend)", "[async][cancellation]")
   {
      IoThread   io{};
      Outcome    outcome{};
      const bool drained = runCycle(
         io, StopTiming::AfterSuspend,
         [&io]
         {
            return [&io]() -> asio::awaitable<void>   // NOLINT [cppcoreguidelines-avoid-capturing-lambda-coroutines]
            {
               asio::steady_timer timer{ io.ctx, 1h };
               co_await timer.async_wait(asio::use_awaitable);
            };
         },
         outcome);
      INFO("outcome = " << static_cast<int>(outcome));
      CHECK(drained);
   }


   TEST_CASE("async_scope stop cancels co_spawn'd timer wait (stop immediately after spawn)", "[async][cancellation]")
   {
      IoThread io{};
      int      failures = 0;
      for (int i = 0; i < RACE_ITERATIONS; ++i)
      {
         Outcome outcome{};
         if (!runCycle(
                io, StopTiming::Immediate,
                [&io]
                {
                   return [&io]() -> asio::awaitable<void>   // NOLINT [cppcoreguidelines-avoid-capturing-lambda-coroutines]
                   {
                      asio::steady_timer timer{ io.ctx, 1h };
                      co_await timer.async_wait(asio::use_awaitable);
                   };
                },
                outcome))
         {
            ++failures;
         }
      }
      INFO(failures << " of " << RACE_ITERATIONS << " cycles failed to drain");
      CHECK(failures == 0);
   }


   TEST_CASE("async_scope stop cancels pending custom async op (stop after suspend)", "[async][cancellation]")
   {
      IoThread   io{};
      auto       pending = std::make_unique<PendingCommands>(io.ctx);
      Outcome    outcome{};
      const bool drained = runCycle(
         io, StopTiming::AfterSuspend,
         [&pending]
         {
            return [p = pending.get()]
            {
               return p->coroWaitForResponse();
            };
         },
         outcome);
      INFO("outcome = " << static_cast<int>(outcome) << ", slot handler calls = " << pending->slot_handler_calls.load());
      CHECK(drained);
      if (!drained) (void)pending.release();   // NOLINT [bugprone-unused-return-value] still referenced by the stuck coroutine
   }


   TEST_CASE("async_scope stop cancels pending custom async op (stop immediately after spawn)", "[async][cancellation]")
   {
      IoThread io{};
      auto     pending  = std::make_unique<PendingCommands>(io.ctx);
      int      failures = 0;
      for (int i = 0; i < RACE_ITERATIONS; ++i)
      {
         Outcome outcome{};
         if (!runCycle(
                io, StopTiming::Immediate,
                [&pending]
                {
                   return [p = pending.get()]
                   {
                      return p->coroWaitForResponse();
                   };
                },
                outcome))
         {
            ++failures;
         }
      }
      INFO(failures << " of " << RACE_ITERATIONS << " cycles failed to drain; slot handler calls = " << pending->slot_handler_calls.load());
      CHECK(failures == 0);
      if (failures > 0) (void)pending.release();   // NOLINT [bugprone-unused-return-value] still referenced by stuck coroutines
   }

}   // namespace ctb::tests


namespace ctb::tests
{
   // Variants to isolate what makes the custom async op uncancellable.

   TEST_CASE("async_scope stop cancels pending custom async op without preceding dispatch", "[async][cancellation][variant]")
   {
      IoThread   io{};
      auto       pending = std::make_unique<PendingCommands>(io.ctx);
      Outcome    outcome{};
      const bool drained = runCycle(
         io, StopTiming::AfterSuspend,
         [&pending]
         {
            return [p = pending.get()]
            {
               return p->coroWaitForResponse(false);
            };
         },
         outcome);
      INFO("outcome = " << static_cast<int>(outcome) << ", slot handler calls = " << pending->slot_handler_calls.load());
      CHECK(drained);
      if (!drained) (void)pending.release();   // NOLINT [bugprone-unused-return-value]
   }


   TEST_CASE("async_scope stop cancels timer wait after preceding dispatch", "[async][cancellation][variant]")
   {
      IoThread   io{};
      Outcome    outcome{};
      const bool drained = runCycle(
         io, StopTiming::AfterSuspend,
         [&io]
         {
            return [&io]() -> asio::awaitable<void>   // NOLINT [cppcoreguidelines-avoid-capturing-lambda-coroutines]
            {
               co_await asio::dispatch(io.ctx, asio::use_awaitable);
               asio::steady_timer timer{ io.ctx, 1h };
               co_await timer.async_wait(asio::use_awaitable);
            };
         },
         outcome);
      INFO("outcome = " << static_cast<int>(outcome));
      CHECK(drained);
   }

}   // namespace ctb::tests


#include "ctb/Error.h"

#include <asio/error.hpp>

namespace ctb::tests
{
   TEST_CASE("packageError maps canceled asio operations to Category::OperationCanceled", "[error][cancellation]")
   {
      // what use_awaitable throws when an operation is aborted by a stop request
      const auto canceled =
         packageError(std::make_exception_ptr(std::system_error{ asio::error::make_error_code(asio::error::operation_aborted) }));
      CHECK(canceled.category == Error::Category::OperationCanceled);

      // other system errors are not cancellations
      const auto failed =
         packageError(std::make_exception_ptr(std::system_error{ asio::error::make_error_code(asio::error::connection_refused) }));
      CHECK(failed.category != Error::Category::OperationCanceled);
   }

}   // namespace ctb::tests
