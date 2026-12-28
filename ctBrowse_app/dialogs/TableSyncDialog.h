/*********************************************************************
 * @file       TableSyncDialog.h
 *
 * @brief      Declaration for the class TableSyncDialog
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include "App.h"
#include <ctb/tables/table_data.h>

#include <wx/checkbox.h>
#include <wx/checklst.h>
#include <wx/dialog.h>
#include <vector>


namespace ctb::app
{

   /// @brief class implementing a dialog for syncing data from CellarTraker.com
   ///
   class TableSyncDialog final : public wxDialog
   {
   public:
      /// @brief  ctor for two-phase window creation, requires manually calling Create()
      ///
      TableSyncDialog() = default;

      /// @brief ctor for implicit window creation, no need to call create.
      ///
      explicit TableSyncDialog(wxWindow* parent);

      /// @brief create the window object
      ///
      /// this should only be called if this object was default-constructed
      ///
      bool Create(wxWindow* parent);

      /// @brief retrieve the list of tables the user selected for download
      ///
      [[nodiscard]] std::vector<TableId> selectedTables() const;

   private:
      bool            m_save_default_val{ false };
      bool            m_startup_sync_val{ false };
      wxCheckBox*     m_save_default_ctrl{};  
      wxCheckBox*     m_startup_sync_ctrl{};  
      wxArrayInt      m_table_selection_val{};
      wxCheckListBox* m_table_selection_ctrl{};

      void onOkUpdateUI(wxUpdateUIEvent& event);
      void onOkClicked(wxCommandEvent& event);
      void onDeselectAll(wxCommandEvent& event);
      void onDeselectAllUpdateUI(wxUpdateUIEvent& event);
      void onSelectAll(wxCommandEvent& event);
      void onSelectAllUpdateUI(wxUpdateUIEvent& event);
      void createImpl();

      size_t checkedTableCount() const
      {
         wxArrayInt dummy{};
         m_table_selection_ctrl->GetCheckedItems(dummy);
         return dummy.size();
      }

   };

}  // namespace ctb::app
