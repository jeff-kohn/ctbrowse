#pragma once

#include "ctb/ctb.h"
#include "ctb/tables/CtSchema.h"


namespace ctb::detail
{

   /// @brief Concept for the record types the helpers in this file accept (TableRecord, or the MutableView passed to onRecordParse)
   template<typename T>
   concept CtRecordType = PropertyLookupType<T, CtProp, CtPropertyVal>;


   /// @brief Retrieve a property from a record.
   /// @return const reference to the requested property, or a null property if requested property is not found.
   inline auto getValueOrNull(const CtRecordType auto& rec, CtProp prop_id) -> const CtPropertyVal&
   {
      return rec[prop_id];   // records return a null value for properties they don't have
   }

   /// @brief Get the wine and vintage together as a combine string.
   inline auto getWineAndVintage(const CtRecordType auto& rec) -> CtPropertyVal
   {
      auto vintage   = getValueOrNull(rec, CtProp::Vintage ).asString();
      auto wine_name = getValueOrNull(rec, CtProp::WineName).asStringView();
      return ctb::format("{} {}", vintage, wine_name);
   }

   /// @brief Get formatted display of drinkable inventory (purchased - consumed + pending)
   /// @return string in the form of "Total-Drunk=Remaining", "Total", or "(Pending)"
   inline auto getRtdInventory(const CtRecordType auto& rec) -> CtPropertyVal
   {
      auto purchased = getValueOrNull(rec, CtProp::QtyPurchased).asUInt16().value_or(0);
      auto consumed  = getValueOrNull(rec, CtProp::QtyConsumed ).asUInt16().value_or(0);
      auto pending   = getValueOrNull(rec, CtProp::QtyPending  ).asUInt16().value_or(0);
      auto remaining = purchased + pending - consumed;

      CtPropertyVal result{};
      if (consumed)
      {
         if (pending)
            result = ctb::format("{}-{}+({})={}", purchased, consumed, pending, remaining);
         else
            result = ctb::format("{}-{}={}", purchased, consumed, remaining);
      }
      else if (purchased)
      {
         if (pending)
            result = ctb::format("{}+({})={}", purchased, pending, remaining);
         else
            result = ctb::format("{}", purchased);
      }
      else
      {
         result = ctb::format("({})", pending);
      }
      return result;
   }

   /// @brief  Get total quantity as formatted string
   /// @return string in format  "1" (in-stock only), "1+(1)" (in-stock + pending) or "(1)" (pending only)
   inline auto calcQtyTotalDisplay(const CtRecordType auto& rec) -> CtPropertyVal
   {
      auto qty     = getValueOrNull(rec, CtProp::QtyOnHand ).asUInt16().value_or(0U);
      auto pending = getValueOrNull(rec, CtProp::QtyPending).asUInt16().value_or(0U);

      CtPropertyVal result{};
      if (qty == 0)
      {
         result = ctb::format("({})", pending);
      }
      else if (pending == 0)
      {
         result = qty;
      }
      else
      {
         result = ctb::format("{}+({})", qty, pending);
      }
      return result;
   }

   /// @brief  Replace drink date of 9999 with null, same for 1001, which is used for non-vintage.
   inline void validateYear(CtPropertyVal& prop)
   {
      auto year = prop.asUInt16();
      if (year == constants::CT_NULL_YEAR)
      {
         prop.setNull();
      }
      else if (year == constants::CT_NV_YEAR)
      {
         prop = "NV";
      }
   }

   inline auto getDrinkWindow(const CtPropertyVal& drink_start, const CtPropertyVal& drink_end) -> std::string
   {
      if (drink_start.isNull() && drink_end.isNull())
         return "";

      if (drink_start.isNull() && drink_end.hasValue())
         return drink_end.asString("By {}");

      if (drink_end.isNull())
         return drink_start.asString("{}+");

      return ctb::format("{}-{}", drink_start.asString(), drink_end.asString());
   }

} // namespace ctb::detail
