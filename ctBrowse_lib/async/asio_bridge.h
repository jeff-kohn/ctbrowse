/*********************************************************************
 * @file       asio_bridge.h
 *
 * @brief      Generic adapters for using asio operations and coroutines in stdexec pipelines.
 *
 * Everything in this header is domain-independent: it encodes how asio's completion conventions map onto stdexec's
 * value/error/stopped channels, so that domain classes don't have to.
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include "async/AsioPipelineScheduler.h"

#include <asio/co_spawn.hpp>
#include <asio/post.hpp>
#include <asio/use_awaitable.hpp>
#include <exec/any_sender_of.hpp>
#include <exec/asio/use_sender.hpp>
#include <exec/start_detached.hpp>
#include <stdexec/execution.hpp>

#include <chrono>
#include <exception>
#include <future>
#include <memory>
#include <type_traits>
#include <utility>


namespace ctb::async
{
   // completion tokens used throughout ctb::async
   using asio::use_awaitable;
   using exec::asio::use_sender;


   /// @brief type-erased sender that completes with a ValueT, an exception_ptr error, or stopped.
   ///
   /// Useful at API boundaries where a function may return different concrete sender types.
   template<typename ValueT>
   using AnySender = exec::any_sender<exec::any_receiver<
      stdexec::completion_signatures<stdexec::set_value_t(ValueT), stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>
   >>;


   namespace detail
   {
      // Similar to exec::asio::use_sender's adapter (which does the equivalent for a leading error_code), but wraps the
      // receiver by composition instead of inheritance, since some receivers (e.g. exec::any_receiver) are final.

      template<typename ReceiverT>
      struct UnwrapExceptionReceiver
      {
         using receiver_concept = stdexec::receiver_t;

         ReceiverT rcvr;

         template<typename... ArgsT>
         void set_value(std::exception_ptr ep, ArgsT&&... args) && noexcept
         {
            if (ep)
               stdexec::set_error(static_cast<ReceiverT&&>(rcvr), std::move(ep));
            else
               stdexec::set_value(static_cast<ReceiverT&&>(rcvr), std::forward<ArgsT>(args)...);
         }

         template<typename ErrorT>
         void set_error(ErrorT&& error) && noexcept
         {
            stdexec::set_error(static_cast<ReceiverT&&>(rcvr), std::forward<ErrorT>(error));
         }

         void set_stopped() && noexcept
         {
            stdexec::set_stopped(static_cast<ReceiverT&&>(rcvr));
         }

         [[nodiscard]] auto get_env() const noexcept
         {
            return stdexec::get_env(rcvr);   // forwards the stop token etc.
         }
      };

      // maps each set_value_t(exception_ptr, Args...) signature to set_value_t(Args...) + set_error_t(exception_ptr)
      inline constexpr auto unwrap_exception_value_sig = []<typename FirstT = void, typename... ArgsT>() noexcept
      {
         if constexpr (std::is_same_v<std::remove_cvref_t<FirstT>, std::exception_ptr>)
            return stdexec::completion_signatures<stdexec::set_value_t(ArgsT...), stdexec::set_error_t(std::exception_ptr)>();
         else if constexpr (std::is_same_v<FirstT, void>)
            return stdexec::completion_signatures<stdexec::set_value_t()>();
         else
            return stdexec::completion_signatures<stdexec::set_value_t(FirstT, ArgsT...)>();
      };

      template<typename SenderT>
      struct UnwrapExceptionSender
      {
         using sender_concept = stdexec::sender_t;

         template<typename SelfT, typename... EnvT>
         static consteval auto get_completion_signatures()
         {
            return exec::transform_completion_signatures(
               stdexec::get_completion_signatures<stdexec::__copy_cvref_t<SelfT, SenderT>, EnvT...>(),
               unwrap_exception_value_sig);
         }

         template<stdexec::receiver ReceiverT>
         auto connect(ReceiverT rcvr) &&
         {
            return stdexec::connect(static_cast<SenderT&&>(sndr), UnwrapExceptionReceiver<ReceiverT>{ static_cast<ReceiverT&&>(rcvr) });
         }

         template<stdexec::receiver ReceiverT>
         auto connect(ReceiverT rcvr) const&
         {
            return stdexec::connect(sndr, UnwrapExceptionReceiver<ReceiverT>{ static_cast<ReceiverT&&>(rcvr) });
         }

         SenderT sndr;
      };

   }   // namespace detail


   /// @brief Adapts a sender that reports failure as a leading exception_ptr *value*, the way asio does
   ///        (e.g. co_spawn's void(std::exception_ptr, T) completion), into normal stdexec channels.
   ///
   /// set_value(exception_ptr, args...) becomes set_error(ep) if ep is non-null, otherwise set_value(args...).
   template<stdexec::sender SenderT>
   [[nodiscard]] auto unwrapException(SenderT&& sndr)
   {
      return detail::UnwrapExceptionSender<std::remove_cvref_t<SenderT>>{ std::forward<SenderT>(sndr) };
   }


   /// @brief Sender that runs an asio coroutine (via co_spawn) on the specified executor or execution context.
   ///
   /// Completes with the coroutine's return value (none for awaitable<void>), set_error(exception_ptr) if the coroutine
   /// throws, or set_stopped. The receiver's stop token is delivered to the coroutine as asio cancellation, so pending
   /// cancellable asio operations it awaits (timers, channels, sockets, ...) are aborted when a stop is requested; the
   /// coroutine then typically exits with an operation_aborted exception.
   ///
   /// The coroutine doesn't start until the sender is started.
   /// @param executor - executor or execution context (e.g. io_context&) to run the coroutine on
   /// @param coro_fn  - callable returning asio::awaitable<T>. A capturing lambda coroutine is safe here: co_spawn keeps
   ///                   the callable alive for the lifetime of the coroutine.
   template<typename ExecutorT, typename CoroFnT>
   [[nodiscard]] auto sndCoSpawn(ExecutorT&& executor, CoroFnT&& coro_fn)
   {
      return unwrapException(asio::co_spawn(std::forward<ExecutorT>(executor), std::forward<CoroFnT>(coro_fn), exec::asio::use_sender));
   }


   /// @brief Sender that completes on the specified executor or execution context *even if a stop has been requested*.
   ///
   /// Use this (rather than the stop-aware AsioPipelineScheduler) for cleanup work that must still run during shutdown.
   /// asio::post() ignores cancellation, so this only completes with set_stopped if the io_context is stopped and the
   /// posted work is abandoned.
   template<typename ExecutorT>
   [[nodiscard]] auto sndPostWithoutCancellation(ExecutorT&& executor)
   {
      return asio::post(std::forward<ExecutorT>(executor), exec::asio::use_sender);
   }


   /// @brief Starts a sender and blocks until it completes or the timeout elapses, whichever comes first.
   ///
   /// Meant for senders like async_scope::on_empty() that can't be canceled, so a when_any() race with a timer would never
   /// finish. The sender is started detached and signals a shared promise, so on timeout the detached operation is left
   /// running safely (it never refers to the caller's stack frame). The sender must not complete with an error.
   ///
   /// Must not be called from a thread the sender needs in order to complete, or it will just time out.
   /// @return true if the sender completed (value or stopped), false on timeout.
   template<stdexec::sender SenderT>
   [[nodiscard]] bool syncWaitFor(SenderT&& sndr, std::chrono::milliseconds timeout) noexcept(false)
   {
      auto completed = std::make_shared<std::promise<void>>();
      auto future    = completed->get_future();

      exec::start_detached(std::forward<SenderT>(sndr)
                           | stdexec::then(
                              // NOLINTNEXTLINE(bugprone-exception-escape) only one of then/upon_stopped runs, once
                              [completed](auto&&...) noexcept
                              {
                                 completed->set_value();
                              })
                           | stdexec::upon_stopped(
                              // NOLINTNEXTLINE(bugprone-exception-escape) only one of then/upon_stopped runs, once
                              [completed]() noexcept
                              {
                                 completed->set_value();
                              }));

      return future.wait_for(timeout) == std::future_status::ready;
   }

}   // namespace ctb::async
