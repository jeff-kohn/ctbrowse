/*******************************************************************
* @file CtDataset.h
*
* @brief Header file declaring the CtDataset template class
* 
* @copyright Copyright © 2025 Jeff Kohn. All rights reserved. 
*******************************************************************/
#pragma once

#include "ctb/interfaces/IDataset.h"

#include "ctb/tables/detail/FilterManager.h"
#include "ctb/tables/detail/PropertyFilter.h"
#include "ctb/tables/detail/SubStringFilter.h"

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <optional>
#include <vector>

namespace ctb
{
   /// @brief This is the data model class for interacting with CellarTracker datasets.
   ///
   /// This class implements a dataset representing one of the CT user tables (Wine List, Pending Wines, etc)
   /// It provides access to all properties of the underlying dataset, but also has ListColumns, which are
   /// the properties displayed in the main list-view. There are a number of sorting/filteriing operations as well.
   ///
   /// This dataset models a "current row", with properties like
   ///
   /// THIS CLASS IS NOT THREADSAFE. It doesn't need to be since UI code in GUI frameworks like wxWidgets is tied to main message thread.
   /// Any background threads should work on their own data and send messages to the main thread/window.
   ///
   template<DataTableType DataTableT>
   class CtDataset final : public IDataset
   {
   public:
      using base                = IDataset;
      using DataTable           = DataTableT;
      using FieldSchama         = base::FieldSchema;
      using ListColumn          = base::ListColumn;
      using ListColumnSpan      = base::ListColumnSpan;
      using MultiValueFilterMgr = base::MultiValueFilterMgr;
      using Prop                = base::Prop;
      using PropType            = detail::PropType;
      using PropertyVal         = base::PropertyVal;
      using PropertyFilterMgr   = base::PropertyFilterMgr;
      using PropertyMap         = base::PropertyMap;
      using PropertyValueSet    = base::PropertyValueSet;
      using Record              = DataTable::value_type;
      using SubStringFilter     = detail::SubStringFilter<Record>;
      using TableSort           = base::TableSort;
      using TableSortSpan       = base::TableSortSpan;
      using Traits              = Record::Traits;

      /// @brief Create a data model object for the specified table
      ///
      /// @return shared_ptr to the requested object, will throw an exception
      ///         if data is empty().
      static auto create(DataTable data) -> DatasetPtr
      {
         if (data.empty()) throw Error{ Error::Category::DatasetError, constants::FMT_ERROR_EMPTY_DATASET, Traits::getTableName() };

         return DatasetPtr{ static_cast<IDataset*>(new CtDataset{ std::move(data) }) };
      }

      /// @brief Returns the TableId enum for this dataset's underlying table.
      auto getTableId() const -> TableId override
      {
         return Traits::getTableId();
      }

      /// @brief Returns the filter_name of the CT table this dataset represents. Not meant to be
      ///         displayed to the user, this is for internal use.
      auto getTableName() const -> std::string_view override
      {
         return Traits::getTableName();
      }

      /// @brief Returns the saved collection name.
      ///
      /// defaults to getTableDescription() but can be overridden with a custom value for a specific configuration.
      ///
      /// @return A reference to the collection name string.
      auto getCollectionName() const -> const std::string& override
      {
         return m_collection_name;
      }

      /// @brief Sets the name of the collection.
      /// @param name - The new name to assign to the collection.
      void setCollectionName(std::string_view name) override
      {
         m_collection_name = name;
      }

      auto getAvailableFields() const -> std::vector<Prop> override
      {
         return Traits::Schema | vws::keys | rng::to<std::vector>();
      }

      /// @brief Retrieves a short text summary of the data in the table
      auto getDataSummary() const -> std::string override
      {
         std::string result{ constants::SUMMARY_EMPTY };
         if (m_view_rows.empty())
         {
            return result;
         }

         switch (getTableId())
         {
            case TableId::Availability:
               {
                  auto wines   = rowCount();
                  auto bottles = foldValues(CtProp::RtdQtyDefault, int32_t{}, std::plus{});
                  result       = ctb::format(constants::FMT_SUMMARY_AVAILABILITY, wines, bottles);
                  break;
               }
            case TableId::Pending:
               {
                  auto wines   = rowCount();
                  auto stores  = getDistinctValues(CtProp::PendingStoreName, true).size();
                  auto bottles = foldValues(CtProp::QtyPending, int32_t{}, std::plus{});
                  result       = ctb::format(constants::FMT_SUMMARY_PENDING, wines, stores, bottles);
                  break;
               }
            case TableId::List:
               {
                  auto wines    = rowCount();
                  auto on_hand  = foldValues(CtProp::QtyOnHand, int32_t{}, std::plus{});
                  auto on_order = foldValues(CtProp::QtyPending, int32_t{}, std::plus{});
                  result        = ctb::format(constants::FMT_SUMMARY_MY_CELLAR, wines, on_hand, on_order);
                  break;
               }
            case TableId::Consumed:
               {
                  auto wine_count = rowCount();
                  if (wine_count)
                  {
                     // get earliest year (return values are sorted).
                     auto first_year = getDistinctValues(CtProp::ConsumeYear, true).begin()->asUInt16().value_or(0);
                     result          = ctb::format(constants::FMT_SUMMARY_CONSUMED, wine_count, first_year);
                  }
                  break;
               }
            case TableId::Purchase:
               {
                  auto wines         = getDistinctValues(CtProp::iWineId, true).size();
                  auto bottles_total = foldValues(CtProp::PurchaseQtyOrdered, int32_t{}, std::plus{});
                  auto bottles_left  = foldValues(CtProp::PurchaseQtyRemaining, int32_t{}, std::plus{});
                  result             = ctb::format(constants::FMT_SUMMARY_PURCHASED, wines, bottles_total, bottles_left);
                  break;
               }
            case TableId::Notes:
               {
                  auto wines = getDistinctValues(CtProp::iWineId, true).size();
                  result     = ctb::format(constants::FMT_SUMMARY_TASTING_NOTES, unfilteredRowCount(), wines);
                  break;
               }
            case TableId::Tag:
               {
                  auto tags  = getDistinctValues(CtProp::TagName, true).size();
                  auto wines = getDistinctValues(CtProp::iWineId, true).size();
                  result     = ctb::format(constants::FMT_SUMMARY_TAGGED_WINES, tags, wines);
                  break;
               }
            case TableId::Inventory:
               {
                  auto bottle_count  = rowCount();
                  auto wine_count    = getDistinctValues(CtProp::iWineId, true).size();
                  auto vintage_count = getDistinctValues(CtProp::Vintage, true).size();
                  result             = ctb::format(constants::FMT_SUMMARY_BOTTLE_INVENTORY, wine_count, bottle_count, vintage_count);
                  break;
               }
            case TableId::PrivateNotes:
               {
                  auto note_count = rowCount();
                  result          = ctb::format(constants::FMT_SUMMARY_PRIVATE_NOTES, note_count);
                  break;
               }
            default: assert(false);
         }
         return result;
      }

      /// @brief Retrieves the schema information for a specified property.
      ///
      /// @param prop_id - The identifier of the property whose schema is to be retrieved.
      /// @return An optional FieldSchema containing the schema information for the specified property,
      ///  or std::nullopt if the property does not exist.
      auto getFieldSchema(Prop prop_id) const -> std::optional<FieldSchema> override
      {
         auto it = Traits::Schema.find(prop_id);
         if (it == Traits::Schema.end())
         {
            return std::nullopt;
         }
         return it->second;
      }

      /// @brief Gets the collection of available display columns for this dataset
      auto availableListColumns() const -> CtListColumnSpan override
      {
         return Traits::DefaultListColumns;
      }

      /// @brief retrieves list of available sorters, in order of display
      ///
      /// the index in this vector corresponds to the index in the sort_index
      /// property.
      auto availableSorts() const -> TableSortSpan override
      {
         return Traits::AvailableSorts;
      }

      /// @brief returns the currently active sort option
      auto activeSort() const -> const TableSort& override
      {
         return m_current_sort;
      }

      /// @brief specifies a new sort option
      void applySort(const TableSort& sort) override
      {
         if (sort != m_current_sort)
         {
            m_current_sort = sort;
            sortData();
         }
      }

      /// @brief retrieves a list of available filters for this table.
      auto availableMultiValueFilters() const -> CtMultiValueFilterSpan override
      {
         return Traits::MultiValueFilters;
      }

      /// @brief Retrieve the filter manager for PropertyFilter's
      auto propFilters() -> PropertyFilterMgr& override
      {
         return m_prop_filters;
      }

      /// @brief Retrieve the filter manager for PropertyFilter's
      auto propFilters() const -> const PropertyFilterMgr& override
      {
         return m_prop_filters;
      }

      /// @brief Retrieve the filter manager for MultiValueFilter's
      auto multivalFilters() -> MultiValueFilterMgr& override
      {
         return m_mval_filters;
      }

      /// @brief Retrieve the filter manager for MultiValueFilter's
      auto multivalFilters() const -> const MultiValueFilterMgr& override
      {
         return m_mval_filters;
      }

      /// @brief Apply a search filter that does substring matching on ANY column in the table view
      ///
      /// If applied this filter will replace any previous substring filter, as there can be only
      /// one at a time.
      ///
      /// @return true if filter was applied, false if there were no matches in which
      ///  case the filter was not applied.
      auto filterBySubstring(std::string_view substr) -> bool override
      {
         // this overload searches all columns in the current list view, so get the prop_id's 
         auto cols = availableListColumns() | vws::transform([](const CtListColumn& disp_col) -> auto { return disp_col.prop_id; })
                                   | rng::to<std::vector>();

         return applySubStringFilter(SubStringFilter{ std::string{substr}, cols });
      }

      /// @brief Apply a search filter that does substring matching on the specified column
      ///
      /// If applied this filter will replace any previous substring filter, as there can be only
      /// one at a time.
      ///
      /// @return true if filter was applied, false if there were no matches in which
      ///  case the filter was not applied.
      auto filterBySubstring(std::string_view substr, CtProp prop_id) -> bool override
      {
         auto cols = std::vector{ prop_id };
         return applySubStringFilter(SubStringFilter{ std::string{ substr }, cols });
      }

      /// @brief clear the substring filter
      void clearSubStringFilter() override
      {
         m_substring_filter = std::nullopt;
         applyFilters();
      }

      /// @brief Check whether the current dataset supports the given property
      ///
      /// Since getProperty() will return a null value for missing properties, calling this function
      /// is the only way to distinguish between a null property value and a property that is missing
      /// altogether.
      ///
      /// @return True if the property is available, false if not.
      auto hasProperty(CtProp prop_id) const -> bool override
      {
         return Traits::hasProperty(prop_id);
      }

      /// @brief Retrieve a property from the specified row in the dataset.
      ///
      /// This method allows retrieving data from a row at row_index without using or
      /// altering rowPosition(). Since row_index is bounds-checked, there could be
      /// performance implications. Using the row-based methods should be preferred,
      /// especially when retrieving multiple property values from any given row.
      ///
      /// This function returns a reference to null for not-found properties. Since
      /// found properties could also have null value, the only way to differentiate
      /// is by calling hasProperty()
      ///
      /// The returned reference will remain valid until a modifying (non-const) method
      /// is called on this dataset, after which it may be invalid. You should copy-construct
      /// a new object if you need to hold onto it for a while rather than holding the reference.
      ///
      /// @return const reference to the requested property. It may contain a null value, but it
      ///  will always be a valid CtPropertyVal reference
      [[nodiscard]] auto getRowProperty(uint32_t row_index, CtProp prop_id) const noexcept(false) -> const PropertyVal& override
      {
         assert(rowCount() > row_index and "This is a logic bug, invalid index should never happen here.");

         return m_data[m_view_rows.at(row_index)][prop_id];
      }

      /// @brief Retrieve a property for from the current row in the dataset
      ///
      /// This function returns a reference to null for not-found properties. Since
      /// found properties could also have null value, the only way to differentiate
      /// is by checking hasProperty()
      ///
      /// The returned reference will remain valid until a modifying (non-const) method
      /// is called on this dataset, after which it may be invalid. You should copy-construct
      /// a new object if you need to hold onto it for a while rather than holding the reference.
      ///
      /// @return const reference to the requested property. It may contain a null value, but it
      ///  will always be a valid CtPropertyVal&.
      auto getProperty(CtProp prop_id) const noexcept -> const PropertyVal& override
      {
         assert(rowCount() > m_current_row and "This is a logic bug, m_current_row should never be invalid.");

         return m_data[m_view_rows[m_current_row]][prop_id];
      }

      /// @brief Get a list of all distinct values from the table for the specified property.
      ///
      /// This can be used to get filter values for match-filters.
      [[nodiscard]] auto getDistinctValues(CtProp prop_id, bool use_current_filters) const -> PropertyValueSet override
      {
         PropertyValueSet values{};
         if (!hasProperty(prop_id)) return values;

         if (use_current_filters)
         {
            for (auto row_idx : m_view_rows)
            {
               values.emplace(m_data[row_idx][prop_id]);
            }
         }
         else
         {
            for (const Record& rec : m_data)
            {
               values.emplace(rec[prop_id]);
            }
         }
         return values;
      }

      /// @brief Get a list of all distinct values from the dataset for the specified property.
      ///
      /// This can be used to get filter values for match-filters. The supplied custom_filter will be used to limit
      /// values to only those from records that match the filter.
      [[nodiscard]] auto getDistinctValues(CtProp prop_id, const MultiValueFilterMgr& custom_filter) const -> PropertyValueSet override
      {
         PropertyValueSet values{};
         for (const Record& rec : m_data)
         {
            if (custom_filter(rec))
            {
               values.emplace(rec[prop_id]);
            }
         }
         return values;
      }

      /// @brief returns the number of records in the underlying dataset
      ///
      /// This returns the number of navigable rows with current active filters. If you want a total count of unfiltered
      /// rows, use unfilteredRowCount()
      auto rowCount() const noexcept -> uint32_t override
      {
         return static_cast<uint32_t>(m_view_rows.size());
      }

      /// @brief returns to total number of records in the underlying dataset, ignoring current filters
      auto unfilteredRowCount() const noexcept -> uint32_t override
      {
         return static_cast<uint32_t>(m_data.size());
      }

      /// @brief returns the current row position in the dataset.
      ///
      /// This will always be a valid row position, gets reset to 0 (first row) whenever changes are made to the active
      /// dataset (filtering/sorting/etc).
      auto rowPosition() const noexcept -> uint32_t override
      {
         return m_current_row;
      }

      /// @brief Move to the first row in the dataset.
      ///
      /// Since a dataset cannot be created without at least one row, this method will never fail.
      void moveFirst() noexcept override
      {
         m_current_row = 0;
      }

      /// @brief Move to the last row in the dataset.
      ///
      /// Since a dataset cannot be created without at least one row, this method will never fail.
      void moveLast() noexcept override
      {
         assert(rowCount() > 0);
         m_current_row = rowCount() - 1;
      }

      /// @brief move to a specific row in the dataset
      /// @param row_index - zero-based row index to move to
      /// @return true if successful, false if row_index was invalid.
      auto moveToRow(uint32_t row_index) noexcept -> bool override
      {
         if (row_index < rowCount())
         {
            m_current_row = row_index;
            return true;
         }
         return false;
      }

      /// @brief Move the current row position forwards/backwards
      ///
      /// If moving by increment rows would result in invalid position, this will be a no-op. No partial moves.
      ///
      /// @param increment number of rows to move by. negative number moves backwards.
      /// @return true if successful, false if row position was unchanged.
      auto advanceRow(int32_t increment) noexcept -> bool override
      {
         const auto new_pos = static_cast<int64_t>(m_current_row) + increment;
         if (new_pos >= 0 and new_pos < static_cast<int64_t>(rowCount()))
         {
            m_current_row = static_cast<uint32_t>(new_pos);
            return true;
         }
         return false;
      }

      void freezeData() noexcept override
      {
         m_frozen = true;
      }

      void unfreezeData() override
      {
         if (!m_frozen) return;

         m_frozen = false;
         sortData();   // also applies filters, so it's a full refresh
      }

      // default dtor, others are deleted since this object is meant to be used through IDataset* ptr to heap object.
      ~CtDataset() noexcept override
      {
         m_mval_filters.unsubscribeChanges();
         m_prop_filters.unsubscribeChanges();
      }

      CtDataset()                            = delete;
      CtDataset(const CtDataset&)            = delete;
      CtDataset(CtDataset&&)                 = delete;
      CtDataset& operator=(const CtDataset&) = delete;
      CtDataset& operator=(CtDataset&&)      = delete;

   private:
      using ListColumns          = std::vector<ListColumn>;
      using MaybeSubStringFilter = std::optional<SubStringFilter>;
      using RowIndex             = uint32_t;
      using RowIndexes           = std::vector<RowIndex>;

      // Records in m_data are never copied or reordered after construction. Sorting and filtering only rearrange
      // the row indexes in m_sorted_rows/m_view_rows, which index into m_data.

      // If true, data will not requery when filter/sort options are changed, until unfreezeData() is called.
      bool                 m_frozen{ false };
      DataTable            m_data{};           // the underlying data records for this table, in file order.
      RowIndexes           m_sorted_rows{};    // index of every row in m_data, ordered by m_current_sort
      RowIndexes           m_view_rows{};      // subset of m_sorted_rows matching all active filters. These are the navigable rows.
      ListColumns          m_list_columns{};   // columns that will be displayed in the dataset list-view
      MultiValueFilterMgr  m_mval_filters{};   // active multi-match filters
      PropertyFilterMgr    m_prop_filters{};   // active property filters
      MaybeSubStringFilter m_substring_filter{};
      std::string          m_collection_name{};
      TableSort            m_current_sort{};
      uint32_t             m_current_row{};

      // private construction, use static factory method create();
      explicit CtDataset(DataTable&& data)
         : m_data{ std::move(data) },
           m_list_columns{ std::from_range, Traits::DefaultListColumns },
           m_collection_name{ getTableDescription(getTableId()) },
           m_current_sort{ availableSorts()[0] }
      {
         sortData();
         m_mval_filters.subscribeChanges(
            [this]
            {
               applyFilters();
            });
         m_prop_filters.subscribeChanges(
            [this]
            {
               applyFilters();
            });
      }

      /// @brief rebuild m_view_rows from m_sorted_rows, applying all active filters (including substring filter)
      void applyFilters()
      {
         if (m_frozen) return;

         applyPropertyFilters();

         // re-apply the substring filter on top of the property filters. If it no longer matches anything
         // it gets dropped, same as when a new search has no matches.
         if (m_substring_filter)
         {
            auto matches = getSubStringMatches(*m_substring_filter);
            if (matches.empty())
            {
               m_substring_filter.reset();
            }
            else
            {
               m_view_rows.swap(matches);
            }
         }
         m_current_row = 0;
      }

      /// @brief rebuild m_view_rows from m_sorted_rows using the multi-value and property filters (not the substring filter)
      void applyPropertyFilters()
      {
         if (m_mval_filters.empty() and m_prop_filters.empty())
         {
            m_view_rows = m_sorted_rows;
            return;
         }

         m_view_rows.clear();
         m_view_rows.reserve(m_sorted_rows.size());
         for (auto row_idx : m_sorted_rows)
         {
            const auto& rec = m_data[row_idx];
            if (m_mval_filters(rec) and m_prop_filters(rec))
            {
               m_view_rows.push_back(row_idx);
            }
         }
      }

      /// @brief returns the subset of m_view_rows that match the substring filter
      [[nodiscard]] auto getSubStringMatches(const SubStringFilter& search_filter) const -> RowIndexes
      {
         RowIndexes matches{};
         matches.reserve(m_view_rows.size());
         for (auto row_idx : m_view_rows)
         {
            if (search_filter(m_data[row_idx]))
            {
               matches.push_back(row_idx);
            }
         }
         return matches;
      }

      auto applySubStringFilter(SubStringFilter search_filter) -> bool
      {
         // clear any existing substring filter first, since we can only have one at a time. The
         // new filter will be applied if there are any matches. If no matches, substring filter
         // will be cleared (we don't restore old one because previous search text is no longer
         // in the toolbar, which would be confusing).
         if (m_substring_filter.has_value())
         {
            m_substring_filter.reset();
            applyPropertyFilters();
            m_current_row = 0;
         }

         auto matches = getSubStringMatches(search_filter);
         if (matches.empty()) return false;

         m_substring_filter = std::move(search_filter);
         m_view_rows.swap(matches);
         m_current_row = 0;
         return true;
      }

      void sortData()
      {
         if (m_frozen) return;   // unfreezeData() will call us again

         // Always sort starting from file order with a stable sort, so rows that compare equal keep a consistent
         // order no matter which sorts were applied previously.
         m_sorted_rows.resize(m_data.size());
         rng::iota(m_sorted_rows, RowIndex{ 0 });

         rng::stable_sort(m_sorted_rows,
                          [this](RowIndex row1, RowIndex row2) -> bool
                          {
                             return m_current_sort(m_data[row1], m_data[row2]);
                          });

         // re-apply any filters so the view reflects the new sort order.
         applyFilters();
      }

      /// @brief Apply a left-fold to the values for the specified prop_id
      ///
      /// Note that ValT should be a type that can be used to call CtPropertyVal::as<ValT>()
      ///
      /// @param prop_id - dataset property to get values for
      /// @param initial_val - starting value for the fold, also determins return type
      /// @param fn - the function to apply for the fold operation
      /// @param filtered_only - if true, only rows matching active filters are included, if false ALL rows are included
      /// @return - the result of the fold
      template<ArithmeticType ValT, typename FoldFunctionT>
      auto foldValues(Prop prop_id, ValT initial_val, FoldFunctionT fn, bool filtered_only = true) const -> ValT
      {
         constexpr auto getVal = [](auto&& prop) -> ValT
         {
            return prop.template as<ValT>().value_or(ValT{});
         };
         if (filtered_only)
         {
            return rng::fold_left(getSeriesFiltered(prop_id) | vws::transform(getVal), initial_val, fn);
         }
         else
         {
            return rng::fold_left(getSeriesRaw(prop_id) | vws::transform(getVal), initial_val, fn);
         }
      }

      [[nodiscard]] auto getSeriesFiltered(CtProp prop_id) const
      {
         return vws::transform(m_view_rows,
                               [this, prop_id](RowIndex row_idx) -> const CtPropertyVal&
                               {
                                  return m_data[row_idx][prop_id];
                               });
      }

      [[nodiscard]] auto getSeriesRaw(CtProp prop_id) const
      {
         return vws::transform(m_data,
                               [prop_id](const Record& row) -> const CtPropertyVal&
                               {
                                  return row[prop_id];
                               });
      }
   };

}   // namespace ctb
