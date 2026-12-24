/*******************************************************************
 * @file AsioPipelineScheduler.h
 *
 * @brief stdexec scheduler that runs work on an asio executor and honors stop requests.
 *
 * @copyright Copyright © 2025 Jeff Kohn. All rights reserved.
 *******************************************************************/
#pragma once

#include <asio/any_io_executor.hpp>
#include <asio/post.hpp>
#include <stdexec/execution.hpp>

#include <exception>
#include <utility>


namespace ctb::async
{
   /// @brief satisfies the stdexec scheduler concept so an asio executor can be used in a stdexec pipeline via continues_on().
   ///
   /// The schedule operation is a cancellation point: when the posted work runs on the asio executor, it checks the receiver's
   /// stop token and completes with set_stopped() instead of set_value() if a stop has been requested. This matches the behavior
   /// of exec::static_thread_pool, so hops to either scheduler behave the same way when a pipeline is canceled.
   struct AsioPipelineScheduler
   {
      using scheduler_concept = stdexec::scheduler_t;

      asio::any_io_executor executor{};


      /// @brief operation state for the schedule sender. Posts to the executor, then completes the receiver from the asio thread.
      ///
      /// Immovable because the posted handler refers back to this object by address.
      template<typename Receiver>
      class ScheduleOp
      {
      public:
         using operation_state_concept = stdexec::operation_state_t;

         ScheduleOp(asio::any_io_executor exec, Receiver rcvr) noexcept : m_executor{ std::move(exec) }, m_rcvr{ std::move(rcvr) }
         {}

         void start() & noexcept
         {
            try
            {
               asio::post(m_executor,
                          [this]() noexcept
                          {
                             if (stdexec::get_stop_token(stdexec::get_env(m_rcvr)).stop_requested())
                             {
                                stdexec::set_stopped(std::move(m_rcvr));
                             }
                             else
                             {
                                stdexec::set_value(std::move(m_rcvr));
                             }
                          });
            }
            catch (...)
            {
               stdexec::set_error(std::move(m_rcvr), std::current_exception());
            }
         }

         ~ScheduleOp() = default;

         ScheduleOp(const ScheduleOp&)            = delete;
         ScheduleOp(ScheduleOp&&)                 = delete;
         ScheduleOp& operator=(const ScheduleOp&) = delete;
         ScheduleOp& operator=(ScheduleOp&&)      = delete;

      private:
         asio::any_io_executor m_executor;
         Receiver              m_rcvr;
      };


      /// @brief sender returned by schedule().
      ///
      /// Named type (not auto) so that schedule()'s return type isn't circularly dependent on
      /// stdexec::scheduler<AsioPipelineScheduler> itself.
      class ScheduleSender
      {
      public:
         using sender_concept        = stdexec::sender_t;
         using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(),
                                                                      stdexec::set_error_t(std::exception_ptr),
                                                                      stdexec::set_stopped_t()>;

         explicit ScheduleSender(asio::any_io_executor exec) noexcept : m_executor(std::move(exec))
         {}

         struct Env
         {
            asio::any_io_executor executor;

            [[nodiscard]] auto query(stdexec::get_completion_scheduler_t<stdexec::set_value_t>, auto&&...) const noexcept
               -> AsioPipelineScheduler
            {
               return AsioPipelineScheduler{ executor };
            }
         };

         [[nodiscard]] auto get_env() const noexcept -> Env
         {
            return Env{ m_executor };
         }

         template<typename Receiver>
         [[nodiscard]] auto connect(Receiver rcvr) const noexcept -> ScheduleOp<Receiver>
         {
            return { m_executor, std::move(rcvr) };
         }

      private:
         asio::any_io_executor m_executor;
      };


      [[nodiscard]] auto schedule() const noexcept -> ScheduleSender
      {
         return ScheduleSender{ executor };
      }

      // for stdexec scheduler concept
      bool operator==(const AsioPipelineScheduler& rhs) const = default;
   };

}   // namespace ctb::async
