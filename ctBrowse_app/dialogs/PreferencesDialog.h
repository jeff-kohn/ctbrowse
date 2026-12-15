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
      void onApplyClicked(wxCommandEvent& event);
      void onApplyUpdateUI(wxUpdateUIEvent& event);

      auto TransferDataFromWindow() -> bool override;
      auto TransferDataToWindow() -> bool override;

      void applyChanges();
      void loadSavedPreferences();

      auto changesPending() const -> bool;

      struct DataBindings
      {
         uint16_t    default_collection_cmd_id{ CmdId::CMD_COLLECTION_MY_CELLAR };
         bool        download_labels{ true };
         wxFileName  label_folder{};
         bool        run_export_after_sync{ false };
         bool        sync_data_on_startup{ false };
         wxFileName  web_client_data_folder{};
         wxFileName  web_client_app_path{};

         [[nodiscard]] auto operator<=>(const DataBindings&) const = default;
      };

      DataBindings m_current_bindings{};
      DataBindings m_saved_bindings{};
      wxChoice*    m_collection_combolist{};
   };

}   // namespace ctb::app
