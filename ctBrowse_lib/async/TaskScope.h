/*********************************************************************
 * @file       TaskScope.h
 *
 * @brief      Tracks fire-and-forget async work so it can be canceled and waited for as a group.
 *
 * @copyright  Copyright © 2026 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include "async/asio_bridge.h"

#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

#include <chrono>
#include <concepts>
#include <exception>
#include <type_traits>
#include <utility>


namespace ctb::async
{
   /// @brief Tracks fire-and-forget async work so it can be canceled and waited for as a group.
   ///
   /// A thin wrapper around exec::async_scope that encodes this library's conventions:
   ///  - results of spawned work are discarded; exceptions are logged (debug level). Cancellation typically shows up as an
   ///    operation_aborted exception, so it's logged too. (async_scope::spawn() itself would terminate on set_error.)
   ///  - every spawned sender receives the scope's stop token, so requestStop() cancels all of it. Work spawned after
   ///    requestStop() still starts, but sees a stop token that's already stopped.
   ///  - the owner calls requestStop(), then waitIdle(), before destroying anything the spawned work uses.
   ///
   /// Not copyable or movable.
   class TaskScope
   {
   public:
      /// @brief start a sender as tracked background work.
      /// @param sndr        - the work to run. Its value result is discarded.
      /// @param description - string literal identifying the work in log messages
      template<stdexec::sender SenderT>
      void spawn(SenderT&& sndr, const char* description) noexcept
      {
         try
         {
            m_scope.spawn(std::forward<SenderT>(sndr)
                          | stdexec::then([](auto&&...) noexcept {})
                          | stdexec::upon_error(
                             [description]<typename ErrorT>(const ErrorT& error) noexcept
                             {
                                if constexpr (std::same_as<std::remove_cvref_t<ErrorT>, std::exception_ptr>)
                                   logException(description, error);
                                else
                                   logException(description, nullptr);
                             }));
         }
         catch (...)
         {
            logException(description, std::current_exception());
         }
      }


      /// @brief start an asio coroutine (see sndCoSpawn()) as tracked background work.
      /// @param executor    - executor or execution context (e.g. io_context&) to run the coroutine on
      /// @param coro_fn     - callable returning asio::awaitable<T>
      /// @param description - string literal identifying the work in log messages
      template<typename ExecutorT, typename CoroFnT>
      void spawnCoro(ExecutorT&& executor, CoroFnT&& coro_fn, const char* description) noexcept
      {
         try
         {
            spawn(sndCoSpawn(std::forward<ExecutorT>(executor), std::forward<CoroFnT>(coro_fn)), description);
         }
         catch (...)
         {
            logException(description, std::current_exception());
         }
      }


      /// @brief cancels all current and future work in this scope. Permanent: the scope can't be restarted.
      /// @return true if this call requested the stop, false if it was already requested.
      bool requestStop() noexcept
      {
         return m_scope.request_stop();
      }

      /// @brief returns true once requestStop() has been called
      [[nodiscard]] bool stopRequested() const noexcept
      {
         return m_scope.get_stop_token().stop_requested();
      }

      /// @brief blocks until all spawned work has finished, or until timeout. Doesn't request a stop.
      ///
      /// Must not be called from a thread the spawned work needs in order to finish.
      /// @return true if all work finished, false on timeout.
      [[nodiscard]] bool waitIdle(std::chrono::milliseconds timeout) noexcept(false)
      {
         return syncWaitFor(m_scope.on_empty(), timeout);
      }

   private:
      /// @brief logs an exception (if any) that escaped from spawned work
      static void logException(const char* description, std::exception_ptr ep) noexcept;

      exec::async_scope m_scope{};
   };

}   // namespace ctb::async
