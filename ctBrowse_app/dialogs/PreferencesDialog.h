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

#include <ctb/model/CtDatasetMgr.h>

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
      explicit PreferencesDialog(wxWindow* parent);

   private:
      void init();
      void fillCollectionCombo(wxChoice& collection_combolist);
      void onApplyClicked(wxCommandEvent& event);
      void onApplyUpdateUI(wxUpdateUIEvent& event);
      void onOkClicked(wxCommandEvent& event);
      void onOkUpdateUI(wxUpdateUIEvent& event);

      auto TransferDataFromWindow() -> bool override;
      auto TransferDataToWindow() -> bool override;
      auto Validate() -> bool override;

      void savePreferences();
      void loadSavedPreferences();

      auto changesPending() const -> bool;

      struct DataBindings
      {
         uint16_t    default_collection_cmd_id{ CmdId::CMD_COLLECTION_MY_CELLAR };
         bool        download_labels{ true };
         wxString    label_folder{ wxGetApp().settings().getDataFolder(AppFolder::Labels) };
         bool        run_export_after_sync{ false };
         bool        sync_data_on_startup{ false };
         wxString    web_client_data_folder{ DatasetMgrOptions::DEFAULT_BROWSER_DATA_PATH };
         wxString    web_client_app_path{};

         [[nodiscard]] auto operator<=>(const DataBindings&) const = default;
      };

      wxChoice*    m_collection_combolist{};
      DataBindings m_dialog_data{};
      DataBindings m_saved_data{};
   };

}   // namespace ctb::app
