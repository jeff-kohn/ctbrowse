#include "CtDataViewModel.h"

#include <utility>


namespace ctb::app
{

   [[nodiscard]] auto CtDataViewModel::create(const IDataset* dataset) -> ModelPtr
   {
      return ModelPtr{ new CtDataViewModel{ dataset } };
   }


   auto CtDataViewModel::getDataset() -> const IDataset* 
   {
      return m_dataset;
   }


   void CtDataViewModel::setDataset(const IDataset* dataset)
   {
      m_dataset = dataset;
      reQuery();
   }


   void CtDataViewModel::reQuery()
   {
      Cleared();
   }


   void CtDataViewModel::associateView(wxDataViewCtrl* view) 
   {
      view->AssociateModel(this);
   }


   void CtDataViewModel::GetValueByRow(wxVariant& variant, unsigned row, unsigned col) const 
   {
      // this gets called for every visible cell whenever the list repaints, so avoid unnecessary work/copies
      const auto row_count = m_dataset->rowCount();
      const auto list_cols = m_dataset->availableListColumns();
      if (std::cmp_greater_equal(row, row_count) or std::cmp_greater_equal(col, list_cols.size()))
      {
         SPDLOG_DEBUG("CtDataViewModel::GetValueByRow() called with invalid coordinates {} (max {}), {} (max{}).", row, row_count, col,
                      list_cols.size());
         return;
      }
      const auto& list_col = list_cols[col];
      const auto& val      = m_dataset->getRowProperty(row, list_col.prop_id);

      // String and Number columns display string values as-is, so we can skip the intermediate std::string copy.
      using Format = CtListColumn::Format;
      if (val.hasString() and (list_col.format == Format::String or list_col.format == Format::Number))
      {
         const auto str = val.asStringView();
         variant        = wxString::FromUTF8(str.data(), str.size());
         return;
      }

      // format as string and return it to caller
      variant = list_col.getDisplayValue(val);
   }


   auto CtDataViewModel::SetValueByRow(const wxVariant&, unsigned, unsigned) -> bool 
   {
      return false; // editing not supported
   }


   unsigned int CtDataViewModel::GetCount()	const 
   {
      // this may get by base class (via event handler) when our dataset is null because we received a DatasetRemoved() event.
      if (m_dataset)
         return m_dataset->rowCount();

      return 0;
   }


} // namespace ctb::app
