/*********************************************************************
 * @file       stdexec_helpers.h
 *
 * @brief      Generic stdexec vocabulary and helpers used by the async pipelines in ctb::async.
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include "ctb/ctb.h"

#include <exec/start_detached.hpp>
#include <stdexec/execution.hpp>

#include <exception>
#include <utility>


namespace ctb::async
{
   // Pipeline vocabulary for code in ctb::async, so pipeline expressions read cleanly without pulling all of stdexec into
   // scope (especially since stdexec will probably become std::execution).
   using exec::start_detached;
   using std::move;
   using stdexec::continues_on;
   using stdexec::inplace_stop_source;
   using stdexec::inplace_stop_token;
   using stdexec::just;
   using stdexec::let_error;
   using stdexec::let_stopped;
   using stdexec::let_value;
   using stdexec::starts_on;
   using stdexec::stopped_as_error;
   using stdexec::then;
   using stdexec::upon_error;
   using stdexec::write_env;


   /// @brief Sender that invokes func(args...) on the specified scheduler, and never completes with an error.
   ///
   /// Any exception thrown by func (or by the scheduler hop) is logged at debug level and swallowed. As with any
   /// scheduler hop, the invocation is skipped (the sender completes with set_stopped) if a stop has been requested and
   /// the scheduler is stop-aware.
   template<stdexec::scheduler SchedulerT, typename FuncT, typename... ArgsT>
   [[nodiscard]] auto sndInvokeNoThrow(SchedulerT scheduler, FuncT&& func, ArgsT&&... args)
   {
      return stdexec::just(std::forward<ArgsT>(args)...)
           | stdexec::continues_on(std::move(scheduler))
           | stdexec::then(std::forward<FuncT>(func))
           | stdexec::upon_error(
                []([[maybe_unused]] std::exception_ptr ep) noexcept
                {
                   try
                   {
                      SPDLOG_DEBUG("sndInvokeNoThrow swallowed an exception from the invoked function: {}",
                                   packageError(ep).formattedMessage());
                   }
                   catch (...)   // NOLINT [bugprone-empty-catch] logging failure has nowhere else to go
                   {}
                });
   }


   /// @brief Forwards a stop request from a stop token to target.request_stop() for as long as the returned object is
   ///        alive.
   ///
   /// Useful for linking a nested scope (e.g. a local stdexec::counting_scope) or stop source to the stop token of the
   /// operation that owns it, since work spawned into a scope only sees the scope's own stop source. If a stop has
   /// already been requested, target.request_stop() is called immediately. The returned object isn't movable, so bind it
   /// to a local variable (guaranteed copy elision), declared *after* target so it's destroyed first.
   /// @param token  - the stop token to observe
   /// @param target - object with a noexcept-callable request_stop(), which must outlive the returned object
   template<stdexec::stoppable_token TokenT, typename StoppableT>
   [[nodiscard]] auto linkStopRequest(TokenT token, StoppableT& target)
   {
      auto on_stop = [&target]() noexcept
      {
         target.request_stop();
      };
      return stdexec::stop_callback_for_t<TokenT, decltype(on_stop)>{ std::move(token), on_stop };
   }

}   // namespace ctb::async
