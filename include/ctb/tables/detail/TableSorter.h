/*******************************************************************
 * @file TableSorter.h
 *
 * @brief defines the TableSorter template class
 * 
 * @copyright Copyright © 2025 Jeff Kohn. All rights reserved. 
 *******************************************************************/
#pragma once

#include "ctb/ctb.h"

#include <compare>
#include <vector>


namespace ctb::detail
{

   /// @brief Defines a functor that can be used to sort a container/range of table entries.
   template<EnumType PropT, PropertyMapType PropMapT>
   struct TableSorter
   {
      using PropertyMap = PropMapT;
      using Prop        = PropT;

      std::vector<Prop> sort_props{};       // properties to use for sorting, in order they will be checked.
      std::string       sort_name{};        // for display purposes in selection lists etc
      bool              reverse{ false };   // set to true to sort in reverse order

      /// @brief function operator that does the comparison. Properties a record doesn't have compare as null.
      template<PropertyLookupType<Prop, typename PropertyMap::mapped_type> RecordT>
      auto operator()(const RecordT& r1, const RecordT& r2) const -> bool
      {
         for (auto prop : sort_props)
         {
            auto cmp = r1[prop] <=> r2[prop];
            if (cmp < 0)
            {
               return reverse ? false : true;
            }
            else if (cmp > 0)
            {
               return reverse ? true : false;
            }
         }
         return false;   // all props equal
      }

      auto operator==(const TableSorter& other) const -> bool
      {
         return reverse == other.reverse and sort_props == other.sort_props and sort_name == other.sort_name;
      }
   };


}   // namespace ctb::detail
