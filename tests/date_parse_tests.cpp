// Tests for parseDate() and its fast paths for FMT_PARSE_DATE_SHORT ("%m/%d/%Y") and FMT_PARSE_ISO_DATE_ONLY ("%F").

#include "ctb/utility_chrono.h"

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <string>
#include <string_view>


namespace ctb::tests
{
   namespace
   {
      using namespace std::chrono;
      using namespace std::string_view_literals;

      // The fast paths are constexpr, so check a couple of cases at compile time too.
      static_assert(detail::tryParseDateShort("12/25/2026") == year_month_day{ 2026y / December / 25d });
      static_assert(detail::tryParseIsoDate("2026-12-25") == year_month_day{ 2026y / December / 25d });
      static_assert(!detail::tryParseDateShort("02/30/2026").has_value());

      /// Inputs for the equivalence tests: valid, invalid, and edge cases for both formats.
      constexpr auto EQUIVALENCE_INPUTS = std::array{
         // well-formed short dates
         "12/25/2026"sv, "1/5/2026"sv, "01/05/2026"sv, "2/29/2024"sv, "12/31/1999"sv, "1/1/0001"sv,
         // well-formed ISO dates
         "2026-12-25"sv, "2026-1-5"sv, "2024-02-29"sv,
         // invalid calendar dates
         "02/29/2025"sv, "02/30/2026"sv, "13/01/2026"sv, "00/10/2026"sv, "10/00/2026"sv, "2025-02-29"sv, "2026-13-01"sv,
         // malformed, or forms the fast path rejects and leaves to chrono::parse
         ""sv, "   "sv, "/"sv, "12/25"sv, "12/25/"sv, "12/25/26"sv, "12/25/226"sv, "12/25/20261"sv, " 12/25/2026"sv,
         "12/25/2026 "sv, "12/25/2026 10:30 AM"sv, "12-25-2026"sv, "123/1/2026"sv, "1/123/2026"sv, "12//2026"sv, "a/b/cccc"sv,
         "+1/5/2026"sv, "-1/5/2026"sv, "2026/12/25"sv, "2026-12-25T10:30:00"sv, "26-12-25"sv,
      };

   }   // namespace


   TEST_CASE("tryParseDateShort parses well-formed m/d/Y dates", "[parseDate]")
   {
      CHECK(detail::tryParseDateShort("12/25/2026") == year_month_day{ 2026y / December / 25d });
      CHECK(detail::tryParseDateShort("01/05/2026") == year_month_day{ 2026y / January / 5d });
      CHECK(detail::tryParseDateShort("1/5/2026") == year_month_day{ 2026y / January / 5d });
      CHECK(detail::tryParseDateShort("2/29/2024") == year_month_day{ 2024y / February / 29d });   // leap year
   }


   TEST_CASE("tryParseDateShort rejects malformed or invalid dates", "[parseDate]")
   {
      for (auto input : { ""sv, "12/25"sv, "12/25/26"sv, "12/25/20261"sv, " 12/25/2026"sv, "12/25/2026 "sv, "12-25-2026"sv,
                          "123/1/2026"sv, "12//2026"sv, "2026-12-25"sv, "13/01/2026"sv, "00/10/2026"sv, "02/30/2026"sv,
                          "2/29/2025"sv })
      {
         INFO("input: '" << input << "'");
         CHECK_FALSE(detail::tryParseDateShort(input).has_value());
      }
   }


   TEST_CASE("tryParseIsoDate parses well-formed ISO dates", "[parseDate]")
   {
      CHECK(detail::tryParseIsoDate("2026-12-25") == year_month_day{ 2026y / December / 25d });
      CHECK(detail::tryParseIsoDate("2026-01-05") == year_month_day{ 2026y / January / 5d });
      CHECK(detail::tryParseIsoDate("2024-02-29") == year_month_day{ 2024y / February / 29d });
   }


   TEST_CASE("tryParseIsoDate rejects malformed or invalid dates", "[parseDate]")
   {
      for (auto input : { ""sv, "2026-12"sv, "26-12-25"sv, "2026/12/25"sv, "2026-12-25T10:30:00"sv, " 2026-12-25"sv,
                          "12/25/2026"sv, "2026-13-01"sv, "2026-12-32"sv, "2025-02-29"sv })
      {
         INFO("input: '" << input << "'");
         CHECK_FALSE(detail::tryParseIsoDate(input).has_value());
      }
   }


   TEST_CASE("parseDate returns a ParseError for invalid input", "[parseDate]")
   {
      auto result = parseDate("not a date", constants::FMT_PARSE_DATE_SHORT);
      REQUIRE_FALSE(result.has_value());
      CHECK(result.error().category == Error::Category::ParseError);
   }


   TEST_CASE("parseDate defaults to ISO format", "[parseDate]")
   {
      CHECK(parseDate("2026-12-25") == year_month_day{ 2026y / December / 25d });
   }


   TEST_CASE("parseDate handles formats without a fast path", "[parseDate]")
   {
      CHECK(parseDate("25.12.2026", "%d.%m.%Y") == year_month_day{ 2026y / December / 25d });
   }


   TEST_CASE("parseDate fast path matches chrono::parse for FMT_PARSE_DATE_SHORT", "[parseDate]")
   {
      for (auto input : EQUIVALENCE_INPUTS)
      {
         INFO("input: '" << input << "'");
         auto fast = parseDate(input, constants::FMT_PARSE_DATE_SHORT);
         auto slow = detail::parseDateWithStream(input, constants::FMT_PARSE_DATE_SHORT);

         REQUIRE(fast.has_value() == slow.has_value());
         if (fast) CHECK(*fast == *slow);
      }
   }


   TEST_CASE("parseDate fast path matches chrono::parse for FMT_PARSE_ISO_DATE_ONLY", "[parseDate]")
   {
      for (auto input : EQUIVALENCE_INPUTS)
      {
         INFO("input: '" << input << "'");
         auto fast = parseDate(input, constants::FMT_PARSE_ISO_DATE_ONLY);
         auto slow = detail::parseDateWithStream(input, constants::FMT_PARSE_ISO_DATE_ONLY);

         REQUIRE(fast.has_value() == slow.has_value());
         if (fast) CHECK(*fast == *slow);
      }
   }


   // Hidden benchmark, run explicitly with: ctb_test "[.benchmark]"  (use a Release build for meaningful numbers)
   TEST_CASE("parseDate benchmark", "[.benchmark][parseDate]")
   {
      // runtime strings so the compiler can't constant-fold the parse
      const std::string short_date{ "12/25/2026" };
      const std::string iso_date{ "2026-12-25" };

      BENCHMARK("parseDate short (format compare + fast path)")
      {
         return parseDate(short_date, constants::FMT_PARSE_DATE_SHORT);
      };
      BENCHMARK("tryParseDateShort (fast path only, no format compare)")
      {
         return detail::tryParseDateShort(short_date);
      };
      BENCHMARK("parseDateWithStream short (old path)")
      {
         return detail::parseDateWithStream(short_date, constants::FMT_PARSE_DATE_SHORT);
      };
      BENCHMARK("parseDate ISO (two format compares + fast path)")
      {
         return parseDate(iso_date);
      };
      BENCHMARK("parseDateWithStream ISO (old path)")
      {
         return detail::parseDateWithStream(iso_date, constants::FMT_PARSE_ISO_DATE_ONLY);
      };
   }

}   // namespace ctb::tests
