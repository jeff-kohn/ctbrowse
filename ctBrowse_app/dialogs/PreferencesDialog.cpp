/*********************************************************************
 * @file       PreferencesDialog.cpp
 *
 * @brief      Implementation for the class PreferencesDialog
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#include "PreferencesDialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/filepicker.h>
#include <wx/gdicmn.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/valgen.h>


namespace ctb::app
{

   namespace
   {
      static constexpr std::array collection_commands{
         std::pair{ CMD_COLLECTION_MY_CELLAR,        constants::TABLE_NAME_LIST         },
         std::pair{ CMD_COLLECTION_BOTTLE_INVENTORY, constants::TABLE_NAME_INVENTORY    },
         std::pair{ CMD_COLLECTION_PENDING_WINE,     constants::TABLE_NAME_PENDING      },
         std::pair{ CMD_COLLECTION_READY_TO_DRINK,   constants::TABLE_NAME_AVAILABILITY },
         std::pair{ CMD_COLLECTION_TAGGED_WINES,     constants::TABLE_NAME_TAG          },
         std::pair{ CMD_COLLECTION_TASTING_NOTES,    constants::TABLE_NAME_NOTES        },
         std::pair{ CMD_COLLECTION_PRIVATE_NOTES,    constants::TABLE_NAME_PRIVATENOTES },
         std::pair{ CMD_COLLECTION_PURCHASED_WINE,   constants::TABLE_NAME_PURCHASE     },
         std::pair{ CMD_COLLECTION_CONSUMED,         constants::TABLE_NAME_CONSUMED     },
      };
   }


   PreferencesDialog::PreferencesDialog(wxWindow* parent)
      : wxDialog{ parent,
                  wxID_ANY,   //
                  constants::TITLE_PREFERENCES,
                  wxDefaultPosition,
                  wxDefaultSize,
                  wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER }
   {
      init();
   }


   void PreferencesDialog::init()
   {
      using namespace constants;

      //constexpr auto SPACER_HEIGHT      = 5;
      //constexpr auto PATH_CTL_MIN_WIDTH = 300;   // DIPs

      auto* dlg_sizer = new wxBoxSizer(wxVERTICAL);

      auto notebook = new wxNotebook(this, wxID_ANY);
      dlg_sizer->Add(notebook, wxSizerFlags().Border(wxALL));

      // General settings page/tab
      auto* general_tab = new wxPanel(notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL);
      notebook->AddPage(general_tab, "General");
      auto* general_tab_sizer = new wxBoxSizer(wxVERTICAL);

      // default collection label and combo-list
      auto* default_collection_sizer = new wxBoxSizer(wxHORIZONTAL);
      auto* general_title            = new wxStaticText(general_tab, wxID_ANY, "Default Collection:");
      default_collection_sizer->Add(general_title, wxSizerFlags().Center().Border(wxALL));

      auto* collection_combolist = new wxChoice(general_tab, wxID_ANY);
      default_collection_sizer->Add(collection_combolist, wxSizerFlags(1).Expand().Border(wxALL));
      default_collection_sizer->AddSpacer(0 + wxSizerFlags::GetDefaultBorder());
      general_tab_sizer->Add(default_collection_sizer, wxSizerFlags().Expand().Border(wxTOP, wxSizerFlags::GetDefaultBorder()));

      // data sync on startup checkbox
      auto* sync_data_checkbox = new wxCheckBox(general_tab, wxID_ANY, "Automatically Sync Data Files on Startup");
      sync_data_checkbox->SetValidator(wxGenericValidator{ &m_current_bindings.sync_data_on_startup });
      general_tab_sizer->Add(sync_data_checkbox, wxSizerFlags().Expand().Border(wxALL));

      // auto export on data sync checkbox
      auto* export_data_checkbox = new wxCheckBox(general_tab, wxID_ANY, "Automatically Run Export Jobs After Sync");
      export_data_checkbox->SetValidator(wxGenericValidator{ &m_current_bindings.run_export_after_sync });
      general_tab_sizer->Add(export_data_checkbox, wxSizerFlags().Expand().Border(wxALL));

      // label downloads checkbox
      auto* download_labels_checkbox = new wxCheckBox(general_tab, wxID_ANY, "Enable Online Label Retrieval");
      download_labels_checkbox->SetValidator(wxGenericValidator{ &m_current_bindings.download_labels });
      general_tab_sizer->Add(download_labels_checkbox, wxSizerFlags().Expand().Border(wxALL));
      general_tab->SetSizerAndFit(general_tab_sizer);

      // Folder Locations tab/page
      auto* folder_locations_tab = new wxPanel(notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL);
      notebook->AddPage(folder_locations_tab, "Folder Locations");
      auto* folder_locations_tab_sizer = new wxBoxSizer(wxVERTICAL);

      // Label Folder directory picker and label.
      auto* label_folder_sizer  = new wxBoxSizer(wxHORIZONTAL);
      auto* label_folder_static = new wxStaticText(folder_locations_tab, wxID_ANY, "Label Folder:");
      label_folder_sizer->Add(label_folder_static, wxSizerFlags().Center().Border(wxALL));

      auto* label_folder_dir_picker = new wxDirPickerCtrl(folder_locations_tab, wxID_ANY, wxEmptyString, wxDirSelectorPromptStr,
                                                          wxDefaultPosition, wxDefaultSize, wxDIRP_USE_TEXTCTRL | wxDIRP_DIR_MUST_EXIST);
      label_folder_sizer->Add(label_folder_dir_picker, wxSizerFlags(1).Expand().Border(wxALL));
      folder_locations_tab_sizer->Add(label_folder_sizer, wxSizerFlags(1).Expand());

      // Web Profile Folder directory picker and label
      auto* web_profile_sizer  = new wxBoxSizer(wxHORIZONTAL);
      auto* web_profile_static = new wxStaticText(folder_locations_tab, wxID_ANY, "Web Data Folder:");
      web_profile_sizer->Add(web_profile_static, wxSizerFlags().Center().Border(wxALL));

      auto* web_profile_dir_picker = new wxDirPickerCtrl(folder_locations_tab, wxID_ANY, wxEmptyString, wxDirSelectorPromptStr,
                                                         wxDefaultPosition, wxDefaultSize, wxDIRP_USE_TEXTCTRL | wxDIRP_DIR_MUST_EXIST);
      web_profile_sizer->Add(web_profile_dir_picker, wxSizerFlags(1).Expand().Border(wxALL));
      folder_locations_tab_sizer->Add(web_profile_sizer, wxSizerFlags(1).Expand());

      // Web Browser file picker and label
      auto* web_browser_sizer  = new wxBoxSizer(wxHORIZONTAL);
      auto* web_browser_static = new wxStaticText(folder_locations_tab, wxID_ANY, "Web Data Folder:");
      web_browser_sizer->Add(web_browser_static, wxSizerFlags().Center().Border(wxALL));

      auto* web_browser_file_picker = new wxFilePickerCtrl(folder_locations_tab, wxID_ANY, wxEmptyString, wxFileSelectorPromptStr,
                                                           wxFileSelectorDefaultWildcardStr, wxDefaultPosition, wxDefaultSize,
                                                           wxFLP_USE_TEXTCTRL | wxFLP_OPEN | wxFLP_FILE_MUST_EXIST);
      web_browser_sizer->Add(web_browser_file_picker, wxSizerFlags(1).Expand().Border(wxALL));
      folder_locations_tab_sizer->Add(web_browser_sizer, wxSizerFlags(1).Expand());

      SetSizerAndFit(dlg_sizer);
      Centre(wxBOTH);

      // Event bindings
      Bind(wxEVT_UPDATE_UI, &PreferencesDialog::onOkUpdateUI, this, wxID_OK);
      Bind(wxEVT_BUTTON, &PreferencesDialog::onOkClicked, this, wxID_OK);
   }

   void PreferencesDialog::fillCollectionCombo(wxChoice& collection_combolist)
   {
      rng::for_each(collection_commands,
                    [&](const auto& collection_cmd)
                    {
                       collection_combolist.Append(collection_cmd.second);
                    });
   }

   void PreferencesDialog::onOkClicked(wxCommandEvent& event)
   {}

   void PreferencesDialog::onOkUpdateUI(wxUpdateUIEvent& event)
   {}

   void PreferencesDialog::onBrowseClicked(wxCommandEvent& event)
   {}

}   // namespace ctb::app
