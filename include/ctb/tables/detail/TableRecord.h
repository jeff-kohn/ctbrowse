/*******************************************************************
* @file  TableRecord.h
*
* @brief defines the template class TableRecord as well as some
*        small related types.
* 
* @copyright Copyright © 2025 Jeff Kohn. All rights reserved. 
*******************************************************************/
#pragma once

#include "ctb/ctb.h"
#include "ctb/tables/detail/FieldSchema.h"
#include "ctb/utility.h"
#include "ctb/utility_chrono.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <external/csv.hpp>
#include <span>
#include <utility>


namespace ctb::detail
{
   /// @brief type of the entries in a record's slot table, which map property identifiers to value slots.
   using PropertySlot = uint8_t;

   /// @brief slot table value for properties that aren't part of a table
   inline constexpr PropertySlot NO_PROPERTY_SLOT = 0xFF;


   /// @brief Mutable view of a record's property values, passed to a traits class's onRecordParse() so it can fix up
   ///        parsed values and set calculated properties.
   ///
   /// This type doesn't depend on the traits class, so the traits class can name it in a regular (non-template) function.
   /// Only properties in the table's Schema can be accessed through the non-const operator[]. Accessing any other property
   /// is a bug in the traits class: it asserts in debug builds, and the write is discarded in release builds.
   template<EnumType PropT, PropertyValueType PropertyValT>
   class MutableRecordView
   {
   public:
      using Prop        = PropT;
      using PropertyVal = PropertyValT;

      /// @param slots - the record type's slot table, indexed by Prop value
      /// @param values - the record's property values, indexed by slot
      MutableRecordView(std::span<const PropertySlot> slots, std::span<PropertyVal> values) noexcept : m_slots{ slots }, m_values{ values }
      {}

      /// @brief returns a reference to the property value, which must be in the table's Schema
      auto operator[](Prop prop_id) noexcept -> PropertyVal&
      {
         const auto slot = slotOf(prop_id);
         if (slot == NO_PROPERTY_SLOT)
         {
            assert(false and "property is not in this table's Schema, this is a bug in the traits class.");
            m_discard.setNull();
            return m_discard;
         }
         return m_values[slot];
      }

      /// @brief returns a const reference to the property value, or a null value if it's not part of this table
      auto operator[](Prop prop_id) const noexcept -> const PropertyVal&
      {
         static constexpr auto null_prop = PropertyVal{};

         const auto slot = slotOf(prop_id);
         return slot == NO_PROPERTY_SLOT ? null_prop : m_values[slot];
      }

      /// @brief returns true if the property is part of this table, false otherwise
      auto hasProperty(Prop prop_id) const noexcept -> bool
      {
         return slotOf(prop_id) != NO_PROPERTY_SLOT;
      }

   private:
      std::span<const PropertySlot> m_slots;
      std::span<PropertyVal>        m_values;
      PropertyVal                   m_discard{};

      auto slotOf(Prop prop_id) const noexcept -> PropertySlot
      {
         const auto idx = static_cast<size_t>(std::to_underlying(prop_id));
         return idx < m_slots.size() ? m_slots[idx] : NO_PROPERTY_SLOT;
      }
   };


   /// @brief class representing one record (row) of a table, parsed from CSV.
   ///
   /// Property values are stored in a fixed-size array with one slot per property in Traits::Schema, rather than a
   /// map. A compile-time lookup table (SLOTS), shared by all records of this type, maps each Prop enum value to its slot,
   /// or to NO_PROPERTY_SLOT if the property isn't part of this table. So a property lookup is two array indexes, and properties
   /// this table doesn't have return a null value, same as a map lookup that isn't found.
   ///
   /// RecordTraitsT must meet the requirements of the RecordTraitsType concept, and provide a static
   /// onRecordParse(MutableRecordView<Prop, PropertyVal>&) function that will be called after a CSV row is parsed.
   ///
   template<RecordTraitsType RecordTraitsT>
   class TableRecord
   {
   public:
      using Traits      = RecordTraitsT;
      using Prop        = Traits::Prop;
      using PropType    = detail::PropType;
      using PropertyVal = Traits::PropertyVal;
      using RowType     = csv::CSVRowView;

      /// @brief mutable view of a record that's passed to Traits::onRecordParse()
      using MutableView = MutableRecordView<Prop, PropertyVal>;

      /// @brief Construct a TableRecord from a RowType
      explicit TableRecord(const RowType& row)
      {
         parseRow(row);
      }

      TableRecord()                              = default;
      TableRecord(const TableRecord&)            = default;
      TableRecord(TableRecord&&)                 = default;
      TableRecord& operator=(TableRecord&&)      = default;
      TableRecord& operator=(const TableRecord&) = delete;
      ~TableRecord()                             = default;

      /// @brief parse a CSV row into property values for each property in Traits::Schema
      ///
      void parseRow(const RowType& row)
      {
         // parse all the CSV properties
         auto csv_cols = vws::values(Traits::Schema)
                       | vws::filter(
                            [](auto& field)
                            {
                               return field.csv_col.has_value();
                            });

         for (auto& fld_schema : csv_cols)
         {
            auto& value = m_values[slotOf(fld_schema.prop_id)];   // NOLINT [cppcoreguidelines-pro-bounds-constant-array-index] in Schema
            try
            {
               auto col_idx = fld_schema.csv_col.value();   // NOLINT [bugprone-unchecked-optional-access] we checked above with filter.

               // CSVRowView::operator[] is unchecked, so guard against a schema column that's missing from the file.
               if (col_idx >= row.size())
               {
                  value.setNull();
                  continue;
               }
               value = fieldToProperty(row[col_idx], fld_schema.prop_type);
            }
            catch (...)
            {
               value.setNull();
               SPDLOG_DEBUG("TableRecord::Parse() encountered error parsing field {}. {}", enum_to_string(fld_schema.prop_id),
                            packageError().formattedMessage());
            }
         }

         // give the traits class a chance to provide any missing values (calculated values not in the CSV)
         MutableView view{ SLOTS, m_values };
         Traits::onRecordParse(view);
      }

      /// @brief Indicates whether the requested property is part of this record's table
      /// @return true if the property exists, false if not
      ///
      static constexpr auto hasProperty(Prop prop_id) noexcept -> bool
      {
         return slotOf(prop_id) != NO_PROPERTY_SLOT;
      }

      /// @brief Get the property value corresponding to the property identifier
      ///
      /// If you need to distinguish between null and missing properties, you should
      /// check hasProperty() first.
      ///
      /// @return the requested property value if found, or a null property value if not
      ///
      auto getProperty(Prop prop_id) const noexcept -> const PropertyVal&
      {
         static constexpr auto null_prop = PropertyVal{};

         const auto slot = slotOf(prop_id);
         if (slot == NO_PROPERTY_SLOT) return null_prop;

         return m_values[slot];   // NOLINT [cppcoreguidelines-pro-bounds-constant-array-index] valid slot
      }

      /// @brief Get the property value corresponding to the property identifier
      ///
      /// If you need to distinguish between null and missing properties, you should
      /// check hasProperty() first.
      ///
      /// @return the requested property value if found, or a null property value if not
      ///
      auto operator[](Prop prop_id) const noexcept -> const PropertyVal&
      {
         return getProperty(prop_id);
      }


   private:
      using Slot = PropertySlot;

      static_assert(Traits::Schema.size() < NO_PROPERTY_SLOT, "Schema has too many properties for the slot table");

      /// @brief size of the SLOTS table, which only needs to cover Prop values up to the largest one in the Schema
      static constexpr size_t SLOT_TABLE_SIZE = []
      {
         size_t max_prop{};
         for (const auto& entry : Traits::Schema)
         {
            max_prop = std::max(max_prop, static_cast<size_t>(std::to_underlying(entry.first)));
         }
         return max_prop + 1;
      }();

      /// @brief maps each Prop enum value (as an index) to its slot in m_values, or NO_PROPERTY_SLOT if it's not in this table
      static constexpr auto SLOTS = []
      {
         std::array<Slot, SLOT_TABLE_SIZE> slots{};
         rng::fill(slots, NO_PROPERTY_SLOT);

         Slot slot{};
         for (const auto& entry : Traits::Schema)
         {
            slots[std::to_underlying(entry.first)] = slot++;   // NOLINT [cppcoreguidelines-pro-bounds-constant-array-index] sized to fit
         }
         return slots;
      }();

      /// @brief returns the slot in m_values for the specified property, or NO_PROPERTY_SLOT if this table doesn't have it.
      static constexpr auto slotOf(Prop prop_id) noexcept -> Slot
      {
         const auto idx = static_cast<size_t>(std::to_underlying(prop_id));
         return idx < SLOTS.size() ? SLOTS[idx] : NO_PROPERTY_SLOT;   // NOLINT [cppcoreguidelines-pro-bounds-constant-array-index] checked
      }

      std::array<PropertyVal, Traits::Schema.size()> m_values{};

      // @brief converts a CSVField into a PropertyValue
      PropertyVal fieldToProperty(csv::CSVField& fld, PropType prop_type)
      {
         if (fld.is_null()) return {};

         switch (prop_type)
         {
            case PropType::String: return PropertyVal{ fld.get<std::string>() };

            case PropType::UInt16: return fld.is_int() ? PropertyVal{ fld.get<uint16_t>() } : PropertyVal{};

            case PropType::UInt64: return fld.is_int() ? PropertyVal{ fld.get<uint64_t>() } : PropertyVal{};

            case PropType::Double:
               {
                  long double val{};
                  if (fld.try_parse_decimal(val))
                  {
                     return PropertyVal{ static_cast<double>(val) };
                  }
                  else
                  {
                     auto str_val = fld.get<std::string_view>();
                     if (auto dash_pos = str_val.find_last_of('-'); dash_pos < str_val.size())
                     {
                        // score field may have a range like 91-92, we'll try taking the higher number.
                        return PropertyVal::template parse<double>(str_val.substr(dash_pos + 1));
                     }
                     SPDLOG_DEBUG("PropertyValue::fieldToProperty - Unable to parse value '{}' as a double", fld.get<std::string_view>());
                     return {};
                  }
               }
            case PropType::Date:
               {
                  auto result = parseDate(fld.get<std::string_view>(), constants::FMT_PARSE_DATE_SHORT);
                  if (result)
                  {
                     return PropertyVal{ *result };
                  }
                  else
                  {
                     SPDLOG_DEBUG("PropertyValue::fieldToProperty - Unable to parse value '{}' as a date", fld.get<std::string_view>());
                     return PropertyVal{};
                  }
               }
            case PropType::Boolean:
               {
                  auto str = fld.get<std::string_view>();
                  return PropertyVal::template parse<bool>(str);
               }
            default:
               assert(false and "PropType enum contains unexpected value, this is a bug!");
               throw Error{ "PropType enum contains unexpected value, this is a bug!" };
         }
      }

      // @brief converts a string_view field value into a PropertyValue
      PropertyVal fieldToProperty(std::string_view fld_val, PropType prop_type)
      {
         // treat whitespace-only fields as null, matching CSVField::is_null()
         fld_val = trim_view(fld_val);
         if (fld_val.empty()) return {};

         switch (prop_type)
         {
            case PropType::String: return PropertyVal{ std::string{ fld_val } };

            case PropType::UInt16: return PropertyVal::template parse<uint16_t>(fld_val);

            case PropType::UInt64: return PropertyVal::template parse<uint64_t>(fld_val);

            case PropType::Double:
               // from_chars (via from_str) parses the longest valid number and stops at the first character that can't
               // continue it. For a score range like "91-92" that's the dash, so we get the first value (matching what CT
               // displays). Exponent notation like "7.779E-02" parses in full, since the '-' is part of the number.
               return PropertyVal::template parse<double>(fld_val);
            case PropType::Date:
               {
                  auto result = parseDate(fld_val, constants::FMT_PARSE_DATE_SHORT);
                  if (result)
                  {
                     return PropertyVal{ *result };
                  }
                  else
                  {
                     SPDLOG_DEBUG("PropertyValue::fieldToProperty - Unable to parse value '{}' as a date", fld_val);
                     return PropertyVal{};
                  }
               }
            case PropType::Boolean:
               {
                  return PropertyVal::template parse<bool>(fld_val);
               }
            default:
               assert(false and "PropType enum contains unexpected value, this is a bug!");
               throw Error{ "PropType enum contains unexpected value, this is a bug!" };
         }
      }
   };


}   // namespace ctb::detail
