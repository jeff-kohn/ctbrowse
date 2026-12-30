// Characterization tests for CtDataset sorting, filtering, substring search, and cursor movement.
//
// These pin down the observable behavior of the dataset model (row order, filter results, distinct values, summary text)
// so that internal changes to how records are stored and filtered can be verified to not change results.

#include "alloc_counter.h"

#include "ctb/model/CtDataset.h"
#include "ctb/tables/WineListTraits.h"
#include "ctb/tables/table_data.h"

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>


namespace ctb::tests
{
   namespace
   {
      namespace fs = std::filesystem;
      using Ids    = std::vector<uint64_t>;

      constexpr size_t WINE_LIST_COL_COUNT = 65;   // highest csv_col in WineListTraits::Schema is 64

      /// @brief one row of the WineList CSV fixture, only the columns the tests care about.
      struct WineRow
      {
         uint64_t    id{};
         std::string name{};
         std::string vintage{};
         std::string locale{};
         std::string country{};
         std::string region{};
         std::string varietal{};
         std::string ct_score{};
         std::string my_score{};
         std::string qty_on_hand{};
         std::string qty_pending{};
         std::string size{};
         std::string my_price{};
         std::string end_consume{};
      };

      /// @brief maps a WineRow to the WineList CSV column indexes from WineListTraits::Schema
      auto toCsvColumns(const WineRow& row) -> std::map<size_t, std::string>
      {
         return {
            {  0, std::to_string(row.id) },
            {  2, row.qty_on_hand        },
            {  3, row.qty_pending        },
            {  4, row.size               },
            {  5, row.my_price           },
            { 12, row.vintage            },
            { 13, row.name               },
            { 14, row.locale             },
            { 15, row.country            },
            { 16, row.region             },
            { 25, row.varietal           },
            { 59, row.ct_score           },
            { 61, row.my_score           },
            { 64, row.end_consume        },
         };
      }

      /// @brief writes the rows to a temporary WineList CSV, loads it, and returns a dataset for it.
      auto loadWineList(std::string_view name, const std::vector<WineRow>& rows) -> DatasetPtr
      {
         const auto folder = fs::temp_directory_path() / "ctb_dataset_tests" / name;
         fs::create_directories(folder);
         {
            std::ofstream out{ getTablePath(folder, TableId::List, DataFormatId::csv), std::ios::binary | std::ios::trunc };
            for (size_t i = 0; i < WINE_LIST_COL_COUNT; ++i)
            {
               out << (i ? "," : "") << "col" << i;
            }
            out << '\n';

            for (const auto& row : rows)
            {
               const auto cols = toCsvColumns(row);
               for (size_t i = 0; i < WINE_LIST_COL_COUNT; ++i)
               {
                  auto it = cols.find(i);
                  out << (i ? "," : "") << (it == cols.end() ? std::string{} : it->second);
               }
               out << '\n';
            }
         }

         auto data = loadTableData<WineListTable>(folder, TableId::List);

         std::error_code ec{};
         fs::remove_all(folder, ec);

         if (!data) throw data.error();
         return CtDataset<WineListTable>::create(std::move(*data));
      }

      // clang-format off
      /// @brief small hand-checked fixture. Includes an NV vintage (parsed as the string "NV"), null scores, a
      ///        9999 drink-by year (parsed as null), and non-ASCII wine names.
      const std::vector<WineRow> WINES
      {
         //  id  name                           vintage  locale                            country   region       varietal              ct      my      oh   pend  size     price  end
         {   1, "Ridge Monte Bello",            "2016", "USA California Santa Cruz",      "USA",    "California", "Cabernet Sauvignon", "95.5", "96",   "2", "0", "750ml", "250", "2045" },
         {   2, "Château Margaux",              "2010", "France Bordeaux Margaux",        "France", "Bordeaux",   "Red Bordeaux Blend", "97.2", "",     "1", "1", "750ml", "900", "2050" },
         {   3, "Domaine Tempier Bandol Rosé",  "2022", "France Provence Bandol",         "France", "Provence",   "Rosé Blend",         "90.1", "91",   "6", "0", "750ml", "45",  "2025" },
         {   4, "Ridge Lytton Springs",         "2019", "USA California Dry Creek",       "USA",    "California", "Zinfandel Blend",    "92.5", "92.5", "0", "3", "750ml", "55",  "2030" },
         {   5, "Felsina Rancia",               "2016", "Italy Tuscany Chianti Classico", "Italy",  "Tuscany",    "Sangiovese",         "94.0", "",     "3", "0", "1.5L",  "70",  "2036" },
         {   6, "NAPA Valley Reserve",          "2018", "USA California Napa Valley",     "USA",    "California", "Cabernet Sauvignon", "",     "88",   "1", "0", "750ml", "120", ""     },
         {   7, "Ridge Monte Bello",            "2013", "USA California Santa Cruz",      "USA",    "California", "Cabernet Sauvignon", "96.8", "97",   "1", "0", "750ml", "230", "2048" },
         {   8, "Krug Grande Cuvée",            "1001", "France Champagne",               "France", "Champagne",  "Champagne Blend",    "95.0", "",     "2", "0", "750ml", "200", "9999" },
      };
      // clang-format on

      // indexes into WineListTraits::AvailableSorts
      constexpr size_t SORT_WINE_VINTAGE = 0;
      constexpr size_t SORT_VINTAGE_WINE = 1;
      constexpr size_t SORT_SCORE_CT     = 4;
      constexpr size_t SORT_QTY_TOTAL    = 8;

      /// @brief the iWineId of every navigable row, in row order.
      auto rowIds(const IDataset& ds) -> Ids
      {
         Ids ids{};
         for (uint32_t i = 0; i < ds.rowCount(); ++i)
         {
            ids.push_back(ds.getRowProperty(i, CtProp::iWineId).asUInt64().value_or(0));
         }
         return ids;
      }

      auto makeMultiValueFilter(CtProp prop_id, std::initializer_list<std::string_view> values) -> CtMultiValueFilter
      {
         CtMultiValueFilter filter{ prop_id, "test filter" };
         for (auto val : values)
         {
            filter.match_values.emplace(std::string{ val });
         }
         return filter;
      }

      auto stringSet(std::initializer_list<std::string_view> values) -> CtPropertyValueSet
      {
         CtPropertyValueSet result{};
         for (auto val : values)
         {
            result.emplace(std::string{ val });
         }
         return result;
      }


      /// @brief generates a larger deterministic WineList fixture for allocation and benchmark tests.
      auto makeSyntheticRows(size_t count) -> std::vector<WineRow>
      {
         static constexpr std::array producers{ "Ridge Vineyards",  "Domaine de la Romanee-Conti", "Chateau Montelena",
                                                "Fattoria di Felsina", "Bodegas Vega Sicilia",    "Weingut Keller",
                                                "Domaine Tempier",  "Penfolds Estate",             "Cayuse Vineyards",
                                                "Produttori del Barbaresco" };
         static constexpr std::array wines{ "Monte Bello",        "Estate Cabernet Sauvignon", "Reserve Chardonnay",
                                            "Old Vine Zinfandel", "Grand Cru Pinot Noir",      "Riesling Trocken",
                                            "Bandol Rouge" };
         static constexpr std::array countries{ "USA", "France", "Italy", "Spain", "Germany", "Australia" };
         static constexpr std::array regions{ "California North Coast", "Burgundy Cote de Nuits", "Tuscany Chianti Classico",
                                              "Ribera del Duero",       "Rheinhessen",            "South Australia Barossa" };
         static constexpr std::array varietals{ "Cabernet Sauvignon", "Pinot Noir", "Sangiovese", "Tempranillo",
                                                "Riesling",           "Shiraz",     "Zinfandel",  "Chardonnay" };

         std::vector<WineRow> rows{};
         rows.reserve(count);
         for (size_t i = 0; i < count; ++i)
         {
            const auto vintage = 1990 + ((i * 7) % 33);
            const auto ctry    = i % countries.size();
            rows.push_back(WineRow{
               .id          = i + 1,
               .name        = std::string{ producers[i % producers.size()] } + " " + wines[(i / producers.size()) % wines.size()],
               .vintage     = std::to_string(vintage),
               .locale      = std::string{ countries[ctry] } + " " + regions[ctry],
               .country     = countries[ctry],
               .region      = regions[ctry],
               .varietal    = varietals[i % varietals.size()],
               .ct_score    = std::to_string(85 + ((i * 13) % 15)) + "." + std::to_string(i % 10),
               .my_score    = (i % 3 == 0) ? std::string{} : std::to_string(84 + ((i * 11) % 16)),
               .qty_on_hand = std::to_string(i % 5),
               .qty_pending = (i % 7 == 0) ? "2" : "0",
               .size        = (i % 11 == 0) ? "1.5L" : "750ml",
               .my_price    = std::to_string(20 + ((i * 37) % 500)),
               .end_consume = std::to_string(vintage + 5 + (i % 20)),
            });
         }
         return rows;
      }

   }   // namespace


   TEST_CASE("CtDataset parses and calculates WineList properties", "[CtDataset]")
   {
      auto ds = loadWineList("parse", WINES);
      REQUIRE(ds->rowCount() == WINES.size());
      REQUIRE(ds->unfilteredRowCount() == WINES.size());

      // default sort is WineName, Vintage
      REQUIRE(rowIds(*ds) == Ids{ 2, 3, 5, 8, 6, 4, 7, 1 });

      // row 3 is the NV Krug
      CHECK(ds->getRowProperty(3, CtProp::Vintage).asString() == "NV");
      CHECK(ds->getRowProperty(3, CtProp::WineAndVintage).asString() == "NV Krug Grande Cuvée");
      CHECK(ds->getRowProperty(3, CtProp::EndConsume).isNull());   // 9999 means no drink-by year

      // row 0 is the Margaux, with 1 on hand + 1 pending
      CHECK(ds->getRowProperty(0, CtProp::QtyTotalNum).asUInt16() == 2u);
      CHECK(ds->getRowProperty(0, CtProp::QtyTotalDisplay).asString() == "1+(1)");
      CHECK(ds->getRowProperty(0, CtProp::MyScore).isNull());

      // row 5 is Lytton Springs, pending only
      CHECK(ds->getRowProperty(5, CtProp::QtyTotalDisplay).asString() == "(3)");
      CHECK(ds->getRowProperty(5, CtProp::CtScore).asDouble() == 92.5);

      // properties that aren't part of this table
      CHECK_FALSE(ds->hasProperty(CtProp::PendingStoreName));
      CHECK(ds->getRowProperty(0, CtProp::PendingStoreName).isNull());
      CHECK(ds->hasProperty(CtProp::WineAndVintage));
   }


   TEST_CASE("CtDataset sorting", "[CtDataset]")
   {
      auto ds    = loadWineList("sort", WINES);
      auto sorts = ds->availableSorts();

      SECTION("vintage, wine: NV string sorts before numeric vintages")
      {
         ds->applySort(sorts[SORT_VINTAGE_WINE]);
         CHECK(rowIds(*ds) == Ids{ 8, 2, 7, 5, 1, 6, 4, 3 });
      }
      SECTION("CT score descending, nulls last")
      {
         ds->applySort(sorts[SORT_SCORE_CT]);
         CHECK(rowIds(*ds) == Ids{ 2, 7, 1, 8, 5, 4, 3, 6 });
      }
      SECTION("total qty descending, ties broken by wine name descending")
      {
         ds->applySort(sorts[SORT_QTY_TOTAL]);
         CHECK(rowIds(*ds) == Ids{ 3, 4, 5, 1, 8, 2, 7, 6 });
      }
      SECTION("sorting back to the default restores the original order")
      {
         ds->applySort(sorts[SORT_SCORE_CT]);
         ds->applySort(sorts[SORT_WINE_VINTAGE]);
         CHECK(rowIds(*ds) == Ids{ 2, 3, 5, 8, 6, 4, 7, 1 });
      }
      SECTION("sorting resets the row position")
      {
         REQUIRE(ds->moveToRow(4));
         ds->applySort(sorts[SORT_VINTAGE_WINE]);
         CHECK(ds->rowPosition() == 0);
      }
   }


   TEST_CASE("CtDataset filtering", "[CtDataset]")
   {
      auto ds    = loadWineList("filter", WINES);
      auto sorts = ds->availableSorts();

      SECTION("multi-value filter")
      {
         REQUIRE(ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "France" })));
         CHECK(rowIds(*ds) == Ids{ 2, 3, 8 });
         CHECK(ds->rowCount() == 3);
         CHECK(ds->unfilteredRowCount() == 8);
      }
      SECTION("multi-value filter with several match values")
      {
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "France", "Italy" }));
         CHECK(rowIds(*ds) == Ids{ 2, 3, 5, 8 });
      }
      SECTION("two multi-value filters must both match")
      {
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "USA" }));
         ds->multivalFilters().addFilter(CtProp::Varietal, makeMultiValueFilter(CtProp::Varietal, { "Cabernet Sauvignon" }));
         CHECK(rowIds(*ds) == Ids{ 6, 7, 1 });
      }
      SECTION("disabled multi-value filter matches everything")
      {
         auto filter    = makeMultiValueFilter(CtProp::Country, { "France" });
         filter.enabled = false;
         ds->multivalFilters().addFilter(CtProp::Country, filter);
         CHECK(rowIds(*ds) == Ids{ 2, 3, 5, 8, 6, 4, 7, 1 });
      }
      SECTION("multi-value filter on a property the table doesn't have matches nothing")
      {
         auto filter = makeMultiValueFilter(CtProp::PendingStoreName, { "Some Store" });
         ds->multivalFilters().addFilter(CtProp::PendingStoreName, filter);
         CHECK(ds->rowCount() == 0);
      }
      SECTION("property filter, nulls excluded")
      {
         ds->propFilters().addFilter("score", CtPropertyFilter{ CtProp::CtScore, 95.0, CtPropFilterPredicate{ CtPredicateType::GreaterEqual } });
         CHECK(rowIds(*ds) == Ids{ 2, 8, 7, 1 });
      }
      SECTION("property filter on a property the table doesn't have matches nothing")
      {
         ds->propFilters().addFilter("store", CtPropertyFilter{ CtProp::PendingStoreName, std::string{ "x" },
                                                                CtPropFilterPredicate{ CtPredicateType::Equal } });
         CHECK(ds->rowCount() == 0);
      }
      SECTION("property filter combined with multi-value filter")
      {
         ds->propFilters().addFilter("score", CtPropertyFilter{ CtProp::CtScore, 95.0, CtPropFilterPredicate{ CtPredicateType::GreaterEqual } });
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "USA" }));
         CHECK(rowIds(*ds) == Ids{ 7, 1 });
      }
      SECTION("changing sort keeps the active filter")
      {
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "France" }));
         ds->applySort(sorts[SORT_VINTAGE_WINE]);
         CHECK(rowIds(*ds) == Ids{ 8, 2, 3 });
      }
      SECTION("replacing and clearing filters")
      {
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "France" }));
         ds->multivalFilters().replaceFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "Italy" }));
         CHECK(rowIds(*ds) == Ids{ 5 });

         ds->multivalFilters().clear();
         CHECK(rowIds(*ds) == Ids{ 2, 3, 5, 8, 6, 4, 7, 1 });
      }
      SECTION("frozen dataset defers filter and sort until unfrozen")
      {
         ds->freezeData();
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "France" }));
         ds->applySort(sorts[SORT_VINTAGE_WINE]);
         CHECK(ds->rowCount() == 8);

         ds->unfreezeData();
         CHECK(rowIds(*ds) == Ids{ 8, 2, 3 });
      }
   }


   TEST_CASE("CtDataset substring search", "[CtDataset]")
   {
      auto ds    = loadWineList("substring", WINES);
      auto sorts = ds->availableSorts();

      SECTION("matches list columns, case-insensitive")
      {
         REQUIRE(ds->filterBySubstring("ridge"));
         CHECK(rowIds(*ds) == Ids{ 4, 7, 1 });

         REQUIRE(ds->filterBySubstring("napa"));
         CHECK(rowIds(*ds) == Ids{ 6 });
      }
      SECTION("matches formatted numeric columns")
      {
         REQUIRE(ds->filterBySubstring("92.5"));
         CHECK(rowIds(*ds) == Ids{ 4 });

         REQUIRE(ds->filterBySubstring("97"));   // CtScore 97.2 and MyScore 97
         CHECK(rowIds(*ds) == Ids{ 2, 7 });
      }
      SECTION("case folding is ASCII-only, matching the classic locale")
      {
         REQUIRE(ds->filterBySubstring("château"));
         CHECK(rowIds(*ds) == Ids{ 2 });

         CHECK_FALSE(ds->filterBySubstring("CHÂTEAU"));
      }
      SECTION("no match returns false and leaves rows unfiltered")
      {
         CHECK_FALSE(ds->filterBySubstring("zzz"));
         CHECK(ds->rowCount() == 8);
      }
      SECTION("a failed search clears the previous search")
      {
         REQUIRE(ds->filterBySubstring("ridge"));
         CHECK_FALSE(ds->filterBySubstring("zzz"));
         CHECK(ds->rowCount() == 8);
      }
      SECTION("a new search replaces the previous one")
      {
         REQUIRE(ds->filterBySubstring("ridge"));
         REQUIRE(ds->filterBySubstring("monte"));
         CHECK(rowIds(*ds) == Ids{ 7, 1 });
      }
      SECTION("search on a single property")
      {
         REQUIRE(ds->filterBySubstring("france", CtProp::Country));
         CHECK(rowIds(*ds) == Ids{ 2, 3, 8 });
      }
      SECTION("search combined with filters, and re-applied when filters change")
      {
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "USA" }));
         REQUIRE(ds->filterBySubstring("ridge"));
         CHECK(rowIds(*ds) == Ids{ 4, 7, 1 });

         ds->multivalFilters().addFilter(CtProp::Varietal, makeMultiValueFilter(CtProp::Varietal, { "Cabernet Sauvignon" }));
         CHECK(rowIds(*ds) == Ids{ 7, 1 });
      }
      SECTION("search is re-applied after a sort")
      {
         REQUIRE(ds->filterBySubstring("ridge"));
         ds->applySort(sorts[SORT_VINTAGE_WINE]);
         CHECK(rowIds(*ds) == Ids{ 7, 1, 4 });
      }
      SECTION("clearing the search restores the filtered rows")
      {
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "USA" }));
         REQUIRE(ds->filterBySubstring("napa"));
         CHECK(rowIds(*ds) == Ids{ 6 });

         ds->clearSubStringFilter();
         CHECK(rowIds(*ds) == Ids{ 6, 4, 7, 1 });
      }
      SECTION("search resets the row position")
      {
         REQUIRE(ds->moveToRow(2));
         REQUIRE(ds->filterBySubstring("ridge"));
         CHECK(ds->rowPosition() == 0);
      }
   }


   TEST_CASE("CtDataset distinct values", "[CtDataset]")
   {
      auto ds = loadWineList("distinct", WINES);

      CHECK(ds->getDistinctValues(CtProp::Country, false) == stringSet({ "France", "Italy", "USA" }));
      CHECK(ds->getDistinctValues(CtProp::PendingStoreName, false).empty());

      ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "USA" }));
      CHECK(ds->getDistinctValues(CtProp::Varietal, true) == stringSet({ "Cabernet Sauvignon", "Zinfandel Blend" }));
      CHECK(ds->getDistinctValues(CtProp::Country, false) == stringSet({ "France", "Italy", "USA" }));

      SECTION("custom filter ignores the dataset's active filters")
      {
         CtMultiValueFilterMgr custom{};
         custom.addFilter(CtProp::Varietal, makeMultiValueFilter(CtProp::Varietal, { "Rosé Blend", "Sangiovese" }));
         CHECK(ds->getDistinctValues(CtProp::Country, custom) == stringSet({ "France", "Italy" }));
      }
      SECTION("empty custom filter matches all rows")
      {
         CtMultiValueFilterMgr custom{};
         CHECK(ds->getDistinctValues(CtProp::Region, custom).size() == 5);
      }
   }


   TEST_CASE("CtDataset summary", "[CtDataset]")
   {
      auto ds = loadWineList("summary", WINES);
      CHECK(ds->getDataSummary() == "8 Wines, with 16 Bottles Cellared and 4 Pending Delivery");

      ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "France" }));
      CHECK(ds->getDataSummary() == "3 Wines, with 9 Bottles Cellared and 1 Pending Delivery");
   }


   TEST_CASE("CtDataset list column display values", "[CtDataset]")
   {
      auto ds = loadWineList("display", WINES);

      auto displayRow = [&ds](uint32_t row) -> std::vector<std::string>
      {
         std::vector<std::string> values{};
         for (const auto& col : ds->availableListColumns())
         {
            values.push_back(col.getDisplayValue(ds->getRowProperty(row, col.prop_id)));
         }
         return values;
      };

      // columns: WineAndVintage, Locale, QtyTotalDisplay (Number), CtScore (Decimal 1), MyScore (Decimal 1), EndConsume (Number)
      using Strings = std::vector<std::string>;
      CHECK(displayRow(0) == Strings{ "2010 Château Margaux", "France Bordeaux Margaux", "1+(1)", "97.2", "", "2050" });   // id 2
      CHECK(displayRow(2) == Strings{ "2016 Felsina Rancia", "Italy Tuscany Chianti Classico", "3", "94.0", "", "2036" });  // id 5
      CHECK(displayRow(3) == Strings{ "NV Krug Grande Cuvée", "France Champagne", "2", "95.0", "", "" });                   // id 8
      CHECK(displayRow(5) == Strings{ "2019 Ridge Lytton Springs", "USA California Dry Creek", "(3)", "92.5", "92.5", "2030" });   // id 4

      SECTION("decimal places")
      {
         const CtPropertyVal score{ 91.25 };
         CHECK(CtListColumn{ CtProp::CtScore, CtListColumn::Format::Decimal, "score", 0 }.getDisplayValue(score) == "91");
         CHECK(CtListColumn{ CtProp::CtScore, CtListColumn::Format::Decimal, "score", 1 }.getDisplayValue(score) == "91.2");   // round-half-even
         CHECK(CtListColumn{ CtProp::CtScore, CtListColumn::Format::Decimal, "score", 3 }.getDisplayValue(score) == "91.250");
      }
   }


   TEST_CASE("CtDataset row navigation", "[CtDataset]")
   {
      auto ds = loadWineList("navigation", WINES);
      REQUIRE(ds->rowPosition() == 0);

      CHECK(ds->moveToRow(3));
      CHECK(ds->rowPosition() == 3);
      CHECK(ds->getProperty(CtProp::iWineId).asUInt64() == 8u);

      CHECK_FALSE(ds->moveToRow(ds->rowCount()));
      CHECK(ds->rowPosition() == 3);

      ds->moveLast();
      CHECK(ds->rowPosition() == 7);
      CHECK_FALSE(ds->advanceRow(1));
      CHECK(ds->rowPosition() == 7);

      CHECK(ds->advanceRow(-7));
      CHECK(ds->rowPosition() == 0);
      CHECK_FALSE(ds->advanceRow(-1));
      CHECK(ds->rowPosition() == 0);

      CHECK(ds->advanceRow(2));
      CHECK(ds->getProperty(CtProp::iWineId).asUInt64() == 5u);

      ds->moveFirst();
      CHECK(ds->rowPosition() == 0);
   }


   TEST_CASE("CtDataset filtering doesn't allocate per row", "[CtDataset][allocations]")
   {
      constexpr size_t ROW_COUNT       = 500;
      constexpr size_t MAX_ALLOCATIONS = ROW_COUNT / 10;   // anything proportional to row count blows well past this

      auto ds = loadWineList("allocations", makeSyntheticRows(ROW_COUNT));

      SECTION("multi-value filter")
      {
         auto        filter = makeMultiValueFilter(CtProp::Country, { "USA", "France" });
         ScopedAllocCounter counter{};
         ds->multivalFilters().addFilter(CtProp::Country, std::move(filter));
         const auto allocs = counter.count();

         INFO("allocations: " << allocs << ", matching rows: " << ds->rowCount());
         CHECK(allocs < MAX_ALLOCATIONS);
      }
      SECTION("sort with an active filter")
      {
         ds->multivalFilters().addFilter(CtProp::Country, makeMultiValueFilter(CtProp::Country, { "USA", "France" }));
         const auto& sort = ds->availableSorts()[SORT_VINTAGE_WINE];

         ScopedAllocCounter counter{};
         ds->applySort(sort);
         const auto allocs = counter.count();

         INFO("allocations: " << allocs << ", matching rows: " << ds->rowCount());
         CHECK(allocs < MAX_ALLOCATIONS);
      }
      SECTION("substring search")
      {
         // search a single string column. Searching numeric columns formats each value into a short std::string, which
         // doesn't allocate in Release (small string optimization) but does in Debug (MSVC iterator-debugging proxy).
         ScopedAllocCounter counter{};
         REQUIRE(ds->filterBySubstring("monte", CtProp::WineName));
         const auto allocs = counter.count();

         INFO("allocations: " << allocs << ", matching rows: " << ds->rowCount());
         CHECK(allocs < MAX_ALLOCATIONS);
      }
      SECTION("distinct values with a custom filter")
      {
         CtMultiValueFilterMgr custom{};
         custom.addFilter(CtProp::Varietal, makeMultiValueFilter(CtProp::Varietal, { "Pinot Noir" }));

         ScopedAllocCounter counter{};
         auto               values = ds->getDistinctValues(CtProp::Country, custom);
         const auto         allocs = counter.count();

         INFO("allocations: " << allocs << ", distinct values: " << values.size());
         CHECK(allocs < MAX_ALLOCATIONS);
      }
   }


   // Hidden by default, run explicitly with: ctb_test.exe "[benchmark]"   (use a Release build)
   TEST_CASE("CtDataset benchmarks", "[.][benchmark]")
   {
      constexpr size_t ROW_COUNT = 20'000;

      auto        ds    = loadWineList("benchmark", makeSyntheticRows(ROW_COUNT));
      const auto  sorts = ds->availableSorts();
      const auto  filter_a = makeMultiValueFilter(CtProp::Country, { "USA", "France" });
      const auto  filter_b = makeMultiValueFilter(CtProp::Country, { "Italy", "Spain", "Germany" });
      size_t      counter{};

      BENCHMARK("sort, unfiltered")
      {
         ds->applySort(sorts[++counter % 2]);
         return ds->rowCount();
      };

      BENCHMARK("multi-value filter change")
      {
         ds->multivalFilters().replaceFilter(CtProp::Country, (++counter % 2) ? filter_a : filter_b);
         return ds->rowCount();
      };

      BENCHMARK("sort, with active filter")
      {
         ds->applySort(sorts[++counter % 2]);
         return ds->rowCount();
      };

      ds->multivalFilters().clear();

      BENCHMARK("substring search")
      {
         return ds->filterBySubstring((++counter % 2) ? "monte" : "riesling");
      };

      ds->clearSubStringFilter();

      CtMultiValueFilterMgr custom{};
      custom.addFilter(CtProp::Varietal, makeMultiValueFilter(CtProp::Varietal, { "Pinot Noir", "Riesling" }));
      BENCHMARK("distinct values, custom filter")
      {
         return ds->getDistinctValues(CtProp::Region, custom).size();
      };

      BENCHMARK("list cell display values, one page")
      {
         constexpr uint32_t PAGE_ROWS = 40;
         size_t             chars{};
         const auto         cols = ds->availableListColumns();
         for (uint32_t row = 0; row < PAGE_ROWS; ++row)
         {
            for (const auto& col : cols)
            {
               chars += col.getDisplayValue(ds->getRowProperty(row, col.prop_id)).size();
            }
         }
         return chars;
      };
   }

}   // namespace ctb::tests
