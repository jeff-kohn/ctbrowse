/*********************************************************************
 * @file       PreferencesDialog.h
 *
 * @brief      Declaration for the class PreferencesDialog
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include "App.h"
#include "AppSettings.h"

#include <wx/dialog.h>

#include <set>
#include <vector>


class wxChoice;
class wxNotebook;


namespace ctb::app
{


   class PreferencesDialog : public wxDialog
   {
   public:
      PreferencesDialog(wxWindow* parent);


   private:
      void init();
      void fillCollectionCombo(wxChoice& collection_combolist);
      void onOkClicked(wxCommandEvent& event);
      void onOkUpdateUI(wxUpdateUIEvent& event);
      void onBrowseClicked(wxCommandEvent& event);


      struct DataBindings
      {
         uint16_t    default_collection_cmd_id{ CmdId::CMD_COLLECTION_MY_CELLAR };
         bool        sync_data_on_startup{ false };
         bool        run_export_after_sync{ false };
         bool        download_labels{ true };
         std::string label_folder{};
         std::string web_data_folder{};
         std::string web_browser_path{};
      };

      DataBindings m_current_bindings{};
      DataBindings m_saved_bindings{};
   };

}   // namespace ctb::app
