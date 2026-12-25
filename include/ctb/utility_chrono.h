/*******************************************************************
* @file utility_chrono.h
*
* @brief Header file for some chrono-related helper functions
* 
* @copyright Copyright © 2025 Jeff Kohn. All rights reserved. 
*******************************************************************/#pragma once

#include "ctb/ctb.h"

#include <fmt/chrono.h>
#include <chrono>
#include <expected>
#include <optional>
#include <spanstream>
#include <string_view>
#include <string>


namespace ctb
{
   using namespace std::literals::chrono_literals;
   namespace chrono = std::chrono;


   namespace detail
   {
      using chrono::duration;

      template<class T>
      struct is_duration : std::false_type
      {};

      template<class RepT, class PeriodT>
      struct is_duration<duration<RepT, PeriodT>> : std::true_type
      {};

      template<class RepT, class PeriodT>
      struct is_duration<const duration<RepT, PeriodT>> : std::true_type
      {};

      template<class RepT, class PeriodT>
      struct is_duration<volatile duration<RepT, PeriodT>> : std::true_type
      {};

      template<class RepT, class PeriodT>
      struct is_duration<const volatile duration<RepT, PeriodT>> : std::true_type
      {};

   }   // namespace detail



   /// @brief Concept requiring a type to be a chrono::duration
   template<typename T>
   concept DurationType = detail::is_duration<T>::value;


   /// @brief Parse an ISO date-time string and return it as a UTC timepoint. 
   /// 
   /// Values returned from this function will always be UTC, even if the string
   /// contained a timezone offset. 
   /// 
   /// @return expected value parsed date, unexpected value is exception object containing error information
   /// 
   [[nodiscard]] inline auto parseIsoDateTime(std::string_view dt_str) -> std::expected<chrono::sys_seconds, ctb::Error>
   {
      // first try parsing with time zone offset, if that fails try parsing as UTC.
      std::ispanstream dt_strm{ dt_str };
      chrono::sys_seconds ts{};

      dt_strm >> parse(constants::FMT_PARSE_ISO_DATETIME_LOCAL, ts);
      if (dt_strm.fail())
      {
         dt_strm = std::ispanstream{ dt_str };
         dt_strm >> parse(constants::FMT_PARSE_ISO_DATETIME_UTC, ts);
      }
      if (dt_strm.fail())
         return std::unexpected{ Error{ Error::Category::ParseError, "The intput string '{}' could not be parsed as a valid date/time", dt_str } };
      else return ts;
   }


   namespace detail
   {
      /// @brief consumes between min_digits and max_digits decimal digits from the front of str.
      /// @return the parsed value, or nullopt if fewer than min_digits digits were found. str is only advanced on success.
      [[nodiscard]] constexpr auto consumeDigits(std::string_view& str, size_t min_digits, size_t max_digits) noexcept
         -> std::optional<unsigned>
      {
         constexpr unsigned BASE = 10;

         unsigned val   = 0;
         size_t   count = 0;
         while (count < max_digits and count < str.size() and str[count] >= '0' and str[count] <= '9')
         {
            val = (val * BASE) + static_cast<unsigned>(str[count] - '0');
            ++count;
         }
         if (count < min_digits) return std::nullopt;

         str.remove_prefix(count);
         return val;
      }

      /// @brief consumes the character ch from the front of str.
      /// @return true if str started with ch (and str was advanced), false otherwise.
      [[nodiscard]] constexpr auto consumeChar(std::string_view& str, char ch) noexcept -> bool
      {
         if (str.empty() or str.front() != ch) return false;

         str.remove_prefix(1);
         return true;
      }

      /// @brief build a year_month_day from its parts.
      /// @return the date, or nullopt if it isn't a valid calendar date (e.g. 2/30).
      [[nodiscard]] constexpr auto makeValidDate(unsigned year, unsigned month, unsigned day) noexcept
         -> std::optional<chrono::year_month_day>
      {
         auto ymd = chrono::year_month_day{ chrono::year{ static_cast<int>(year) }, chrono::month{ month }, chrono::day{ day } };
         return ymd.ok() ? std::optional{ ymd } : std::nullopt;
      }

      /// @brief fast path for constants::FMT_PARSE_DATE_SHORT ("%m/%d/%Y", e.g. 12/25/2026).
      ///
      /// Accepts a 1-2 digit month and day and a 4-digit year, and the whole string must match. Anything else,
      /// including invalid dates, returns nullopt so parseDate() can fall back to chrono::parse.
      [[nodiscard]] constexpr auto tryParseDateShort(std::string_view str) noexcept -> std::optional<chrono::year_month_day>
      {
         auto month = consumeDigits(str, 1, 2);
         if (!month or !consumeChar(str, '/')) return std::nullopt;

         auto day = consumeDigits(str, 1, 2);
         if (!day or !consumeChar(str, '/')) return std::nullopt;

         auto year = consumeDigits(str, 4, 4);
         if (!year or !str.empty()) return std::nullopt;

         return makeValidDate(*year, *month, *day);
      }

      /// @brief fast path for constants::FMT_PARSE_ISO_DATE_ONLY ("%F", e.g. 2026-12-25).
      ///
      /// Accepts a 4-digit year and a 1-2 digit month and day, and the whole string must match. Anything else,
      /// including invalid dates, returns nullopt so parseDate() can fall back to chrono::parse.
      [[nodiscard]] constexpr auto tryParseIsoDate(std::string_view str) noexcept -> std::optional<chrono::year_month_day>
      {
         auto year = consumeDigits(str, 4, 4);
         if (!year or !consumeChar(str, '-')) return std::nullopt;

         auto month = consumeDigits(str, 1, 2);
         if (!month or !consumeChar(str, '-')) return std::nullopt;

         auto day = consumeDigits(str, 1, 2);
         if (!day or !str.empty()) return std::nullopt;

         return makeValidDate(*year, *month, *day);
      }

      /// @brief general-purpose date parsing using std::chrono::parse. Handles any format, but is much slower than the
      ///        fast paths since it constructs a stream for each call.
      [[nodiscard]] inline auto parseDateWithStream(std::string_view dt_str, const char* format_str)
         -> std::expected<chrono::year_month_day, Error>
      {
         std::ispanstream dt_strm{ dt_str };
         chrono::sys_days days{};
         if ((dt_strm >> parse(format_str, days)))
            return chrono::year_month_day(days);
         else
            return std::unexpected{ Error{ Error::Category::ParseError, "The intput string '{}' could not be parsed as a valid date", dt_str } };
      }

   }   // namespace detail


   /// @brief Parse a date string into a year_month_day, using the specified std::chrono::parse format string.
   ///
   /// constants::FMT_PARSE_DATE_SHORT and constants::FMT_PARSE_ISO_DATE_ONLY use a fast, allocation-free parser for
   /// well-formed input. Other formats, and any input the fast path doesn't fully match, fall back to std::chrono::parse,
   /// so the results are the same either way.
   ///
   [[nodiscard]] inline auto parseDate(std::string_view dt_str, const char* format_str = constants::FMT_PARSE_ISO_DATE_ONLY) -> std::expected<chrono::year_month_day, Error>
   {
      const std::string_view fmt{ format_str };

      std::optional<chrono::year_month_day> fast_result{};
      if (fmt == constants::FMT_PARSE_DATE_SHORT)
         fast_result = detail::tryParseDateShort(dt_str);
      else if (fmt == constants::FMT_PARSE_ISO_DATE_ONLY)
         fast_result = detail::tryParseIsoDate(dt_str);

      if (fast_result) return *fast_result;

      return detail::parseDateWithStream(dt_str, format_str);
   }


   /// @brief Format a date/time as ISO string that can be used with REST calls.
   ///
   /// This function should work for time_point's and month_day_year's, as well as any other
   /// value that format() knows how to format as a date/time.
   /// 
   template<typename DateType>
   [[nodiscard]] inline std::string toIsoDateTime(DateType&& date_val)
   {
      return format("{:%FT%TZ}", chrono::floor<chrono::seconds>(std::forward<DateType>(date_val)) );
   }


   /// @brief  Convert a year_month_day to a ISO date string
   /// 
   [[nodiscard]] inline std::string toIsoDate(const chrono::year_month_day& date)
   {
      return format("{:%F}", date);
   }


   /// @brief For a given time_point, return a time_point that represents only the date portion of the original time_point
   ///        (in other words, midnight).
   /// @return a year_month_day representing the date portion of the provided time_point.
   [[nodiscard]] constexpr chrono::year_month_day getCalendarDate(chrono::system_clock::time_point tp = chrono::system_clock::now())
   {
      return chrono::year_month_day{ chrono::floor<chrono::days>(tp) };
   }

   //template <typename ClockT, typename DurationT> getCalendarDate(chrono::time_point<ClockT, DurationT> tp) -> getCalendarDate<ClockT, DurationT>;

} // namespace ctb
