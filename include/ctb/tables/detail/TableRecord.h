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

#include <cassert>
#include <external/csv.hpp>


namespace ctb::detail
{


   /// @brief base class providing common functionality for our table record objects
   ///
   /// this class provides support for parsing CSV records into C++ objects. The derived class
   /// must meet the requirements of the RecordTraitsType concept.
   ///
   /// it may seem a little odd to use a template param and deducing this for CRTP, but the
   /// template param gives us access to types from the derived class from outside function
   /// bodies (e.g. member variables).
   ///
   template<RecordTraitsType RecordTraitsT, PropertyMapType PropertyMapT>
   class TableRecord
   {
   public:
      using Traits      = RecordTraitsT;
      using Prop        = Traits::Prop;
      using PropType    = detail::PropType;
      using PropertyMap = PropertyMapT;
      using PropertyVal = PropertyMap::mapped_type;
      using RowType     = csv::CSVRowView;

      /// @brief Construct a TableRecord from a RowType
      explicit TableRecord(const RowType& row)
      {
         parseRow(row);
      }

      /// @brief Construct a TableRecord from a PropertyMap.
      explicit TableRecord(PropertyMap props) : m_props{ std::move(props) }
      {}

      TableRecord()                              = default;
      TableRecord(const TableRecord&)            = default;
      TableRecord(TableRecord&&)                 = default;
      TableRecord& operator=(TableRecord&&)      = default;
      TableRecord& operator=(const TableRecord&) = delete;
      ~TableRecord()                             = default;

      /// @brief parse a CSV row into TableProperties for each property in m_props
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
            try
            {
               auto col_idx = fld_schema.csv_col.value();   // NOLINT [bugprone-unchecked-optional-access] we checked above with filter.

               // CSVRowView::operator[] is unchecked, so guard against a schema column that's missing from the file.
               if (col_idx >= row.size())
               {
                  m_props[fld_schema.prop_id].setNull();
                  continue;
               }
               m_props[fld_schema.prop_id] = fieldToProperty(row[col_idx], fld_schema.prop_type);
            }
            catch (...)
            {
               m_props[fld_schema.prop_id].setNull();
               SPDLOG_DEBUG("TableRecord::Parse() encountered error parsing field {}. {}", enum_to_string(fld_schema.prop_id),
                            packageError().formattedMessage());
            }
         }

         // give the traits class a chance to provide any missing values (calculated values not in the CSV)
         Traits::onRecordParse(m_props);
      }

      /// @brief Indicates whether the requested property is available in this record
      /// @return true if the property exists, false if not
      ///
      auto hasProperty(Prop prop_id) const -> bool
      {
         return m_props.contains(prop_id);
      }

      /// @brief Get the property value corresponding to the property identifier
      ///
      /// If you need to distinguish between null and missing properties, you should
      /// check hasProperty() first.
      ///
      /// @return the requested property value if found, or a null property value if not
      ///
      auto getProperty(Prop prop_id) const -> const PropertyVal&
      {
         static constexpr auto null_prop = PropertyVal{};

         auto it = m_props.find(prop_id);
         return it == m_props.end() ? null_prop : it->second;
      }

      /// @brief Get the property value corresponding to the property identifier
      ///
      /// If you need to distinguish between null and missing properties, you should
      /// check hasProperty() first.
      ///
      /// @return the requested property value if found, or a null property value if not
      ///
      auto operator[](Prop prop_id) const -> const PropertyVal&
      {
         return getProperty(prop_id);
      }

      /// @brief  Gets a reference to the map of all properties for this record.
      ///
      auto getProperties() const -> const PropertyMap&
      {
         return m_props;
      }


   private:
      PropertyMap m_props{ Traits::Schema.size() };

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
