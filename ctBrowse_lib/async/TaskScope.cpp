#include "TaskScope.h"

#include "ctb/ctb.h"


namespace ctb::async
{
   void TaskScope::logException([[maybe_unused]] const char* description, std::exception_ptr ep) noexcept
   {
      try
      {
         // operation_aborted is the normal result of a stop request, so everything is logged at debug level.
         if (ep)
         {
            SPDLOG_DEBUG("Background task '{}' exited with exception: {}", description, packageError(ep).formattedMessage());
         }
         else
         {
            SPDLOG_DEBUG("Background task '{}' completed with a non-exception error.", description);
         }
      }
      catch (...)   // NOLINT [bugprone-empty-catch] logging failure has nowhere else to go
      {}
   }

}   // namespace ctb::async
