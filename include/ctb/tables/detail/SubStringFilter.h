/*******************************************************************
 * @file SubStringFilter.h
 *
 * @brief defines the template class SubStringFilter
 *
 * @copyright Copyright © 2025 Jeff Kohn. All rights reserved.
 *******************************************************************/
#pragma once

#include "ctb/ctb.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>


namespace ctb::detail
{

   /// @brief implements a substring-matching filter for a table entry/record
   ///
   template<TableRecordType RecordTypeT>
   struct SubStringFilter
   {
      using Record = RecordTypeT;
      using Prop   = Record::Prop;

      /// @brief the substring to search for, stored lower-cased (ASCII) so it's only converted once.
      std::string search_value{};

      /// @brief the properties to search in.
      std::vector<Prop> search_props{};

      /// @brief construct a filter that searches the specified properties for search_text.
      SubStringFilter(std::string search_text, std::vector<Prop> props)
         : search_value{ std::move(search_text) },
           search_props{ std::move(props) }
      {
         rng::transform(search_value, search_value.begin(), toLowerAscii);
      }

      /// @brief  function operator used to perform the substring search.
      ///
      /// this function will check each specified property to see if it contains
      /// the search substring, returning true if a match was round. case-neutral
      /// search is used
      auto operator()(const Record& rec) const -> bool
      {
         for (auto prop : search_props)
         {
            const auto& val = rec.getProperty(prop);
            if (val.hasString())
            {
               if (containsNoCase(val.asStringView())) return true;
            }
            else if (containsNoCase(val.asString()))   // format non-string values so numbers etc. can be searched
            {
               return true;
            }
         }
         return false;
      }

   private:
      /// @brief ASCII-only lower-casing. This matches the previous boost::icontains() behavior, which used the classic
      ///        "C" locale (the app never changes the global C++ locale). Multi-byte UTF-8 characters are compared as-is.
      static constexpr auto toLowerAscii(char ch) noexcept -> char
      {
         return (ch >= 'A' and ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
      }

      /// @brief case-insensitive check whether text contains search_value (which is already lower-case).
      auto containsNoCase(std::string_view text) const -> bool
      {
         if (search_value.empty()) return true;

         return !rng::search(text, search_value, rng::equal_to{}, toLowerAscii).empty();
      }
   };


}   // namespace ctb::detail
