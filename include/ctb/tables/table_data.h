/*******************************************************************
 * @file table_data.h
 *
 * @brief Header file for functionality in the ctb namespace to
 *        work with CT data tables
 * 
 * @copyright Copyright © 2025 Jeff Kohn. All rights reserved. 
 *
 *******************************************************************/
#pragma once

#include "ctb/ctb.h"
#include "ctb/utility.h"

#include <external/csv.hpp>

#include <algorithm>
#include <expected>
#include <filesystem>
#include <frozen/map.h>

#include <string>
#include <string_view>
#include <vector>


namespace ctb
{

   /// @brief enum for the data tables available from CT website. The enum names are important because
   ///        they map to the filenames used by CellarTracker.
   enum class TableId
   {
      List,           /// Wine Summary (does not include location or bin unless optional parameter Location=1)
      Inventory,      /// Individual Bottles
      Notes,          /// Tasting Notes
      PrivateNotes,   /// Private Notes
      Purchase,       /// Purchases
      Pending,        /// Pending Purchases(Futures)
      Consumed,       /// Consumed Bottles
      Availability,   /// Ready to Drink(Drinkability) report
      Tag,            /// Wishlists
      //ProReview,      /// Your manually - entered Professional Reviews
      //Bottles,    /// A special raw view showing all bottles with a BottleState parameter(-1 for pending, 1 for in - stock, 0 for consumed)
      //FoodTags,   /// Your food pairing tags
   };


   /// @brief enum for available data formats
   enum class DataFormatId
   {
      html,   // default if not specified
      xml,
      tab,
      csv,
   };

   /// @brief default table format (and currently the only format we support parsing)
   inline constexpr auto DEFAULT_TABLE_FORMAT = DataFormatId::csv;


   /// @brief type alias for a static map of TableId's to display name
   using TableDescriptionMap = frozen::map<TableId, std::string_view, enum_count<TableId>()>;


   /// @brief maps TableId to descriptive name.
   inline constexpr TableDescriptionMap TableDescriptions{
      { TableId::List,         constants::TABLE_NAME_LIST         },
      { TableId::Inventory,    constants::TABLE_NAME_INVENTORY    },
      { TableId::Notes,        constants::TABLE_NAME_NOTES        },
      { TableId::PrivateNotes, constants::TABLE_NAME_PRIVATENOTES },
      { TableId::Purchase,     constants::TABLE_NAME_PURCHASE     },
      { TableId::Pending,      constants::TABLE_NAME_PENDING      },
      { TableId::Consumed,     constants::TABLE_NAME_CONSUMED     },
      { TableId::Availability, constants::TABLE_NAME_AVAILABILITY },
      { TableId::Tag,          constants::TABLE_NAME_TAG          },
      //{ TableId::ProReview,    constants::TABLE_NAME_PROREVIEW    },
      //{ TableId::Bottles,      constants::TABLE_NAME_BOTTLES      },
      //{ TableId::FoodTags,     constants::TABLE_NAME_FOODTAGS     },
   };


   /// @brief struct that contains the table data (and metadata) for a downloaded CellarTracker table
   struct RawTableData
   {
      std::string  data{};
      TableId      table_id{};
      DataFormatId data_format{};
      TextEncoding encoding{};

      constexpr std::string_view tableName() const noexcept
      {
         return enum_to_string(table_id);
      }

      constexpr std::string_view formatName() const noexcept
      {
         return enum_to_string(data_format);
      }
   };


   /// @brief  Returns the user-facing descriptive name for a table, or empty string if not found
   ///
   inline auto getTableDescription(TableId tbl) -> std::string_view
   {
      const auto *it = TableDescriptions.find(tbl);
      if (it != TableDescriptions.end())
         return it->second;
      else
         return "";
   }


   /// @brief  combine enum values to generate a filename.
   ///
   inline auto getTableFileName(TableId tbl, DataFormatId fmt = DEFAULT_TABLE_FORMAT) -> std::string
   {
      return ctb::format("{}.{}", tbl, fmt);
   }


   /// @brief  get the fully qualified path for a table
   ///
   inline auto getTablePath(fs::path data_folder, TableId tbl, DataFormatId fmt = DEFAULT_TABLE_FORMAT) -> fs::path
   {
      return data_folder / getTableFileName(tbl, fmt);
   }


   /// @brief checks whether the requested table is available at the specified location
   ///
   inline auto isTableFileAvailable(fs::path file_path) -> bool
   {
      return fs::exists(file_path);
   }


   /// @brief checks whether the requested table is available at the specified location
   ///
   inline auto isTableAvailable(fs::path data_folder, TableId tbl, DataFormatId fmt = DEFAULT_TABLE_FORMAT) -> bool
   {
      return isTableFileAvailable(getTablePath(data_folder, tbl, fmt));
   }


   /// @brief get a list of available tables in the specified folder
   ///
   inline auto getAvailableTables(fs::path data_folder, DataFormatId fmt = DataFormatId::csv) -> std::vector<TableId>
   {
      std::vector<TableId> ids{};
      rng::for_each(vws::keys(TableDescriptions),
                    [&](TableId tbl)
                    {
                       if (isTableAvailable(data_folder, tbl, fmt)) ids.push_back(tbl);
                    });
      return ids;
   }


   /// @brief   load a table object for the given table from disk.
   /// @returns expected value is the requested table object, unexpected value is Error information if operation failed.
   ///
   /// Note the lack of a "format" parameter, we currently only support parsing CSV files.
   ///
   template<typename TableDataT>
   auto loadTableData(fs::path data_folder, TableId tbl) -> std::expected<TableDataT, Error>
   {
      auto table_path = getTablePath(data_folder, tbl, DataFormatId::csv);
      if (not isTableFileAvailable(table_path))
      {
         return std::unexpected{
            Error{ ERROR_FILE_NOT_FOUND, Error::Category::FileError, constants::FMT_ERROR_FILE_NOT_FOUND, table_path.generic_string() }
         };
      }

      TableDataT     data{};
      csv::CSVReader reader{ table_path.generic_string() };

      auto csv_error = reader.for_each_row(
         [&data](const csv::CSVRowView &row)
         {
            data.emplace_back(row);
         });

      if (csv_error)
      {
         return std::unexpected{
            Error{ Error::Category::ParseError, constants::FMT_ERROR_CSV_PARSE_FAILED, table_path.generic_string(), csv_error.message() }
         };
      }
      return data;
   }


}   // namespace ctb
