#pragma once

#include "ctb/ctb.h"
#include "ctb/tables/detail/FieldSchema.h"
#include "ctb/tables/detail/FilterManager.h"
#include "ctb/tables/detail/ListColumn.h"
#include "ctb/tables/detail/MultiValueFilter.h"
#include "ctb/tables/detail/PropertyFilter.h"
#include "ctb/tables/detail/PropertyValue.h"
#include "ctb/tables/detail/TableRecord.h"
#include "ctb/tables/detail/TableSorter.h"

#include <boost/unordered/unordered_flat_map.hpp>
#include <chrono>


namespace ctb
{
   /// @brief Enumeration for all of the properties supported by CellarTracker data tables.
   /// 
   /// Some properties are common across all tables, some are table-specific. 
   enum class CtProp : uint16_t
   {
      NoField = 0,
      iWineId,
      WineName,
      Vintage,
      WineAndVintage,   // calculated, not from CSV
      WineAndSize,      // calculated export field, contains "(size)" for non-standard bottle sizes.
      Country,
      Locale,
      Region,
      SubRegion,
      Appellation,
      Producer,    

      Category,
      Color,
      Varietal,         // actually MasterVarietal in the CSV
      Size,

      Currency,
      MyPrice,
      CtPrice,
      AuctionPrice,

      BeginConsume,
      EndConsume,
      CtBeginConsume, 
      CtEndConsume,


      QtyPending,
      QtyOnHand,
      QtyTotalNum,          // Pending + OnHand, not from CSV 
      QtyTotalDisplay,       // string value - "2 + (1)"
      QtyPurchased,     
      QtyConsumed,      

      CtScore,
      MyScore,

      // Specific to Pending Wines table
      PendingOrderNumber,
      PendingOrderDate,
      PendingOrderQty,
      PendingStoreName,
      PendingDeliveryDate,
      PendingPurchaseId,

      // Specific to Ready To Drink table
      RtdQtyDefault,
      RtdQtyLinear,
      RtdQtyBellCurve,
      RtdQtyEarlyCurve,
      RtdQtyLateCurve,
      RtdQtyFastMaturing,
      RtdQtyEarlyAndLate,
      RtdQtyBottlesPerYear,
      RtdInventorySummary,    // string summary of total bottles purchased/consumed/on-hand
      RtdInventoryLogical,    // number of logical 750ml bottles in inventory
      RtdInventoryPhysical,   // number of physical bottles in inventory (might be different than logical for 375's etc)

      // Pro Scores and Drinking Dates, also from RTD table.
      DR_ScoreDisplay,
      DR_ScoreNumeric,
      DR_DrinkBegin,
      DR_DrinkEnd,
      JD_ScoreDisplay,
      JD_ScoreNumeric,
      JR_ScoreDisplay,
      JR_ScoreNumeric,
      JR_DrinkBegin,
      JR_DrinkEnd,
      WFW_ScoreDisplay,
      WFW_ScoreNumeric,

      // Specific to Consumed Bottles and/or Bottle Inventory tables
      iConsumeId,
      ConsumeDate,
      ConsumeYear,
      ConsumeMonth,
      ConsumeReason,
      ConsumeNote,
      PurchaseNote,
      BottleNote,
      Location,
      Bin,

      // Specific to Purchased Wines table
      PurchaseComplete,          // as opposed to Pending orders
      PurchaseQtyOrdered,
		PurchaseQtyRemaining,      // remaining from this purchase, could be others


		// Specific to Tasting Notes table
      iTastingNoteId,
      TastingDate,
      TastingFlawed,
      TastingLiked,
      TastingNotes,
      TastingCommentCount,
      TastingViewCount,
      TastingVoteCount,
      TastingCtNoteCount,
      TastingCtLikePercent,
      TastingCtLikeCount,

      // Private Notes
      iPrivateNoteId,
      PrivateNote,

      // Specific to Tagged Wines table
      TagName,
      TagWineNote,
      TagMaxPrice,
   };

   
   /// @brief  Type alias for data types supported by CtFieldSchema
   using CtPropType = detail::PropType;

   
   /// @brief Type alias for a CtProp-based field schema object 
   using CtFieldSchema = detail::FieldSchema<CtProp>;

   // promote non-template PropType to ctb namespace.
   using detail::PropType;
  
   
   /// @brief Type alias for the property type used in CellarTracker data tables
   using CtPropertyVal = detail::PropertyValue<std::string, uint16_t, uint64_t, double, std::chrono::year_month_day, bool>;

   
   /// @brief Type alias for a sorted collection of property values
   using CtPropertyValueSet = std::set<CtPropertyVal>;


   /// @brief 'Null' property value. Can be used when returning reference that doesn't have lifetime issues.
   static inline constexpr CtPropertyVal ct_null_prop{};


   /// @brief Type alias for a table record indexed on a property enum instead of zero-based index
   using CtPropertyMap = boost::unordered_flat_map<CtProp, CtPropertyVal>; 


   /// @brief Type alias for a CtProp-based record in a CellarTracker data table
   template <RecordTraitsType RecordTraits>
   using CtTableRecord = detail::TableRecord<RecordTraits>;


   /// @brief Type alias for the mutable record view passed to a traits class's onRecordParse()
   using CtMutableRecordView = detail::MutableRecordView<CtProp, CtPropertyVal>;


   /// @brief Type alias for a CtProp-based ListColumn in a CellarTracker data table
   using CtListColumn = detail::ListColumn<CtProp>;


   /// @brief Type alias for a readonly span/view of CtListColumns.
   using CtListColumnSpan = std::span<const CtListColumn>;


   /// @brief Type alias for a CtProp-based data table of CellarTracker records
   template <RecordTraitsType RecordTraits>
   using CtDataTable = std::vector<CtTableRecord<RecordTraits> >;


   /// @brief Type alias for CtProp-based multi-match filter
   using CtMultiValueFilter = detail::MultiValueFilter<CtProp, CtPropertyMap>;


   /// @brief Type alias for CtProp-based multi-match filter
   using CtMultiValueFilterSpan = std::span<const CtMultiValueFilter>;
   

   /// @brief Type alias for a CtProp-based table property filter
   using CtPropertyFilter = detail::PropertyFilter<CtProp, CtPropertyMap>;


   /// @brief Type alias for a filter predicate used with CtPropertyFilter
   using CtPropFilterPredicate = CtPropertyFilter::ComparePred;


   using CtPredicateType = CtPropFilterPredicate::PredicateType;

   /// @brief Type alias for a filter manager for working with CtPropertyFilter
   using CtPropertyFilterMgr = detail::FilterManager<CtPropertyFilter, std::string, CtProp, CtPropertyMap>;


   /// @brief Type alias for a filter manager for working with CtMultiValueFilters
   using CtMultiValueFilterMgr = detail::FilterManager<CtMultiValueFilter, CtProp, CtProp, CtPropertyMap>;


   /// @brief Type alias for CtProp-based table sorter
   using CtTableSort = detail::TableSorter<CtProp, CtPropertyMap>;
   

   /// @brief Type alias for span of CtTableSorts
   using CtTableSortSpan = std::span<const CtTableSort>;


   class WineScoresCache
   {
   public:
      struct CacheItem
      {
         uint64_t wine_id{};

         std::string display_name{};
         
         std::string url{};

         CtPropertyVal value{};
      };

      auto getScores(uint64_t wine_id) const 
      {
         auto matches = m_cache.equal_range(wine_id);
         return rng::subrange{ matches.first, matches.second } | rng::views::values;
      }

   private:
      std::multimap<uint64_t, CacheItem> m_cache{};

   };

} // namespace ctb
