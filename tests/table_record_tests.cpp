// Tests for CSV -> TableRecord parsing via loadTableData() / CSVReader::for_each_row().

#include "ctb/tables/BottleInventoryTraits.h"
#include "ctb/tables/ConsumedWineTraits.h"
#include "ctb/tables/PendingWineTraits.h"
#include "ctb/tables/PrivateNotesTraits.h"
#include "ctb/tables/ProReviewsCacheTraits.h"
#include "ctb/tables/PurchasedWineTraits.h"
#include "ctb/tables/ReadyToDrinkTraits.h"
#include "ctb/tables/TaggedWinesTraits.h"
#include "ctb/tables/TastingNotesTraits.h"
#include "ctb/tables/WineListTraits.h"
#include "ctb/tables/table_data.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>


namespace ctb::tests
{
   namespace
   {
      namespace fs = std::filesystem;
      using Prop   = TastingNotesTraits::Prop;

      constexpr size_t TASTING_NOTES_COL_COUNT = 39;   // highest csv_col in TastingNotesTraits::Schema is 38

      /// Creates a temp folder holding a tasting-notes CSV with one data row, removes it on destruction.
      class TempTable
      {
      public:
         TempTable(std::string_view name, size_t col_count, const std::map<size_t, std::string>& row_values) :
            m_folder{ fs::temp_directory_path() / "ctb_table_record_tests" / name }
         {
            fs::create_directories(m_folder);
            std::ofstream out{ getTablePath(m_folder, TableId::Notes, DataFormatId::csv), std::ios::binary | std::ios::trunc };

            for (size_t i = 0; i < col_count; ++i)
               out << (i ? "," : "") << "col" << i;
            out << '\n';

            for (size_t i = 0; i < col_count; ++i)
            {
               auto it = row_values.find(i);
               out << (i ? "," : "") << (it == row_values.end() ? std::string{} : it->second);
            }
            out << '\n';
         }

         TempTable(const TempTable&)            = delete;
         TempTable& operator=(const TempTable&) = delete;

         ~TempTable()
         {
            std::error_code ec{};
            fs::remove_all(m_folder, ec);
         }

         auto load() const
         {
            return loadTableData<TastingNotesTable>(m_folder, TableId::Notes);
         }

      private:
         fs::path m_folder;
      };


      /// @brief Loads a single all-blank row for the specified table type. This runs the traits class's
      ///        onRecordParse(), which asserts (in debug builds) if it touches a property that isn't in its Schema.
      template<typename TraitsT>
      void checkBlankRowParses(std::string_view folder_name)
      {
         size_t col_count{};
         for (const auto& field : vws::values(TraitsT::Schema))
         {
            col_count = std::max(col_count, static_cast<size_t>(field.csv_col.value_or(0)) + 1);
         }

         const auto folder = fs::temp_directory_path() / "ctb_table_record_tests" / folder_name;
         fs::create_directories(folder);
         {
            std::ofstream out{ getTablePath(folder, TraitsT::getTableId(), DataFormatId::csv), std::ios::binary | std::ios::trunc };
            for (size_t i = 0; i < col_count; ++i)
               out << (i ? "," : "") << "col" << i;
            out << '\n' << std::string(col_count - 1, ',') << '\n';
         }
         auto result = loadTableData<CtDataTable<TraitsT>>(folder, TraitsT::getTableId());

         std::error_code ec{};
         fs::remove_all(folder, ec);

         INFO("table: " << folder_name);
         REQUIRE(result.has_value());
         REQUIRE(result->size() == 1);

         const auto& rec = result->front();
         for (const auto& field : vws::values(TraitsT::Schema))
         {
            CHECK(rec.hasProperty(field.prop_id));
         }
         CHECK_FALSE(rec.hasProperty(Prop::NoField));
         CHECK(rec[Prop::NoField].isNull());
      }

   }   // namespace


   TEST_CASE("loadTableData parses string_view fields into typed properties", "[TableRecord]")
   {
      using namespace std::chrono;

      TempTable table{ "typed", TASTING_NOTES_COL_COUNT,
                       {
                          {  0, "123"        }, // iTastingNoteId  UInt64
                          {  1, " 456 "      }, // iWineId         UInt64, padded
                          {  4, "2019"       }, // Vintage         UInt16
                          {  5, "   "        }, // WineName        String, whitespace-only
                          {  7, "Napa"       }, // Locale          String
                          { 18, "12/25/2026" }, // TastingDate     Date
                          { 19, "True"       }, // TastingFlawed   Boolean
                          { 25, "91-92"      }, // MyScore         Double, range
                          { 34, "90.5"       }, // CtScore         Double
      } };

      auto result = table.load();
      REQUIRE(result.has_value());
      REQUIRE(result->size() == 1);

      const auto& rec = result->front();
      CHECK(rec[Prop::iTastingNoteId].asUInt64() == 123u);
      CHECK(rec[Prop::iWineId].asUInt64() == 456u);
      CHECK(rec[Prop::Vintage].asUInt16() == 2019u);
      CHECK(rec[Prop::WineName].isNull());
      CHECK(rec[Prop::Locale].asString() == "Napa");
      CHECK(rec[Prop::TastingDate].asDate() == year_month_day{ 2026y / December / 25d });
      CHECK(rec[Prop::TastingFlawed].asBool() == true);
      CHECK(rec[Prop::MyScore].asDouble() == 91.0);
      CHECK(rec[Prop::CtScore].asDouble() == 90.5);
      CHECK(rec[Prop::TastingViewCount].isNull());   // empty field
   }


   TEST_CASE("loadTableData parses doubles in exponent notation", "[TableRecord]")
   {
      // CT writes some values (e.g. ready-to-drink quantities) in scientific notation. The '-' in the exponent
      // must not be mistaken for a score-range separator.
      TempTable table{ "exponent", TASTING_NOTES_COL_COUNT,
                       {
                          { 25, "91-92"                }, // MyScore              range, first value
                          { 34, "1.5e3"                }, // CtScore              lowercase, positive exponent
                          { 36, "7.77900552486188E-02" }, // TastingCtLikePercent uppercase, negative exponent
      } };

      auto result = table.load();
      REQUIRE(result.has_value());
      REQUIRE(result->size() == 1);

      const auto& rec = result->front();
      CHECK(rec[Prop::MyScore].asDouble() == 91.0);
      CHECK(rec[Prop::CtScore].asDouble() == 1500.0);
      CHECK(rec[Prop::TastingCtLikePercent].asDouble() == 7.77900552486188E-02);   // from_chars rounds correctly
   }


   TEST_CASE("loadTableData nulls invalid doubles", "[TableRecord]")
   {
      TempTable table{ "bad_double", TASTING_NOTES_COL_COUNT, { { 36, "not a num" } } };

      auto result = table.load();
      REQUIRE(result.has_value());
      REQUIRE(result->size() == 1);
      CHECK(result->front()[Prop::TastingCtLikePercent].isNull());
   }


   TEST_CASE("loadTableData nulls invalid dates", "[TableRecord]")
   {
      TempTable table{ "bad_date", TASTING_NOTES_COL_COUNT, { { 18, "13/45/2020" } } };

      auto result = table.load();
      REQUIRE(result.has_value());
      REQUIRE(result->size() == 1);
      CHECK(result->front()[Prop::TastingDate].isNull());
   }


   TEST_CASE("loadTableData nulls schema columns missing from the file", "[TableRecord]")
   {
      // Only 35 columns (0-34), so schema columns 35-38 don't exist in the file.
      TempTable table{ "narrow", 35, { { 34, "88" }, { 1, "456" } } };

      auto result = table.load();
      REQUIRE(result.has_value());
      REQUIRE(result->size() == 1);

      const auto& rec = result->front();
      CHECK(rec[Prop::CtScore].asDouble() == 88.0);
      CHECK(rec[Prop::iWineId].asUInt64() == 456u);
      CHECK(rec[Prop::TastingCtLikeCount].isNull());     // col 35
      CHECK(rec[Prop::TastingCtLikePercent].isNull());   // col 36
      CHECK(rec[Prop::TastingVoteCount].isNull());       // col 37
      CHECK(rec[Prop::TastingCommentCount].isNull());    // col 38
   }

}   // namespace ctb::tests


namespace ctb::tests
{
   TEST_CASE("every table type parses a blank row", "[TableRecord]")
   {
      checkBlankRowParses<BottleInventoryTraits>("inventory");
      checkBlankRowParses<ConsumedWineTraits>("consumed");
      checkBlankRowParses<PendingWineTraits>("pending");
      checkBlankRowParses<PrivateNotesTraits>("private_notes");
      checkBlankRowParses<ProReviewsCacheTraits>("pro_reviews");
      checkBlankRowParses<PurchasedWineTraits>("purchased");
      checkBlankRowParses<ReadyToDrinkTraits>("ready_to_drink");
      checkBlankRowParses<TaggedWinesTraits>("tagged");
      checkBlankRowParses<TastingNotesTraits>("tasting_notes");
      checkBlankRowParses<WineListTraits>("wine_list");
   }


   TEST_CASE("record property lookup uses the table's schema", "[TableRecord]")
   {
      using Record = CtTableRecord<ConsumedWineTraits>;

      // WineAndVintage is calculated by onRecordParse() and shown in the Consumed list, so it must be in the Schema.
      STATIC_CHECK(Record::hasProperty(Prop::WineAndVintage));
      STATIC_CHECK(Record::hasProperty(Prop::ConsumeYear));
      STATIC_CHECK_FALSE(Record::hasProperty(Prop::QtyOnHand));
      STATIC_CHECK_FALSE(Record::hasProperty(Prop::TagMaxPrice));   // largest Prop value, beyond this table's slot table

      Record rec{};
      CHECK(rec[Prop::WineAndVintage].isNull());
      CHECK(rec[Prop::TagMaxPrice].isNull());
   }
}   // namespace ctb::tests
