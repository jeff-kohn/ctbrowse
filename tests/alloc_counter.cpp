// Replacement global operator new/delete that count allocations for ScopedAllocCounter.

#include "alloc_counter.h"

#include <cstdlib>
#include <new>


namespace
{
   thread_local bool        t_counting{ false };
   thread_local std::size_t t_alloc_count{ 0 };

   auto allocate(std::size_t size) -> void*
   {
      if (t_counting) ++t_alloc_count;

      if (size == 0) size = 1;
      void* ptr = std::malloc(size);   // NOLINT [cppcoreguidelines-no-malloc] implementing operator new
      if (!ptr) throw std::bad_alloc{};
      return ptr;
   }

}   // namespace


// NOLINTBEGIN [cppcoreguidelines-no-malloc, misc-new-delete-overloads] replacing the global allocation functions
auto operator new(std::size_t size) -> void*
{
   return allocate(size);
}

auto operator new[](std::size_t size) -> void*
{
   return allocate(size);
}

void operator delete(void* ptr) noexcept
{
   std::free(ptr);
}

void operator delete[](void* ptr) noexcept
{
   std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
   std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept
{
   std::free(ptr);
}
// NOLINTEND


namespace ctb::tests
{
   ScopedAllocCounter::ScopedAllocCounter() noexcept : m_start{ t_alloc_count }, m_was_counting{ t_counting }
   {
      t_counting = true;
   }

   ScopedAllocCounter::~ScopedAllocCounter() noexcept
   {
      t_counting = m_was_counting;
   }

   auto ScopedAllocCounter::count() const noexcept -> std::size_t
   {
      return t_alloc_count - m_start;
   }

}   // namespace ctb::tests
