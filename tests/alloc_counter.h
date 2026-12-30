/*******************************************************************
 * @file alloc_counter.h
 *
 * @brief Test helper that counts global operator new calls within a scope.
 *
 * @copyright Copyright © 2025 Jeff Kohn. All rights reserved.
 *******************************************************************/
#pragma once

#include <cstddef>


namespace ctb::tests
{
   /// @brief Counts calls to global operator new on the current thread while an instance is alive.
   ///
   /// The replacement operator new/delete live in alloc_counter.cpp. Counting is per-thread, so allocations made by
   /// background threads (e.g. the async tests' io threads) are never included.
   class ScopedAllocCounter
   {
   public:
      ScopedAllocCounter() noexcept;
      ~ScopedAllocCounter() noexcept;

      /// @brief number of allocations made on this thread since construction
      [[nodiscard]] auto count() const noexcept -> std::size_t;

      ScopedAllocCounter(const ScopedAllocCounter&)            = delete;
      ScopedAllocCounter(ScopedAllocCounter&&)                 = delete;
      ScopedAllocCounter& operator=(const ScopedAllocCounter&) = delete;
      ScopedAllocCounter& operator=(ScopedAllocCounter&&)      = delete;

   private:
      std::size_t m_start{};
      bool        m_was_counting{};
   };

}   // namespace ctb::tests
