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
#include <wx/textctrl.h>
#include <wx/valgen.h>


namespace ctb::app
{

   namespace
   {
      constexpr std::array collection_commands{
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
      loadSavedPreferences();
      init();
   }


   void PreferencesDialog::init()
   {
      using namespace constants;

      //constexpr auto SPACER_HEIGHT      = 5;
      //constexpr auto PATH_CTL_MIN_WIDTH = 300;   // DIPs

      auto* dlg_sizer = new wxBoxSizer(wxVERTICAL);

      auto * notebook = new wxNotebook(this, wxID_ANY);
      dlg_sizer->Add(notebook, wxSizerFlags(1).Expand().Border(wxALL));

      // General settings page/tab
      auto* general_tab = new wxPanel(notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL);
      notebook->AddPage(general_tab, "General");
      auto* general_tab_sizer = new wxBoxSizer(wxVERTICAL);

      // default collection label and combo-list
      auto* default_collection_sizer = new wxBoxSizer(wxHORIZONTAL);
      auto* general_title            = new wxStaticText(general_tab, wxID_ANY, "Default Collection:");
      default_collection_sizer->Add(general_title, wxSizerFlags().Center().Border(wxALL));

      m_collection_combolist = new wxChoice{ general_tab, wxID_ANY };
      default_collection_sizer->Add(m_collection_combolist, wxSizerFlags(1).Expand().Border(wxALL));
      fillCollectionCombo(*m_collection_combolist);
      default_collection_sizer->AddSpacer(0 + wxSizerFlags::GetDefaultBorder());
      general_tab_sizer->Add(default_collection_sizer, wxSizerFlags().Expand().Border(wxTOP, wxSizerFlags::GetDefaultBorder()));

      // data sync on startup checkbox
      auto* sync_data_checkbox = new wxCheckBox(general_tab, wxID_ANY, "Automatically Sync Data Files on Startup");
      sync_data_checkbox->SetValidator(wxGenericValidator{ &m_dialog_data.sync_data_on_startup });
      general_tab_sizer->Add(sync_data_checkbox, wxSizerFlags().Expand().Border(wxALL));

      // auto export on data sync checkbox
      auto* export_data_checkbox = new wxCheckBox(general_tab, wxID_ANY, "Automatically Run Export Jobs After Sync");
      export_data_checkbox->SetValidator(wxGenericValidator{ &m_dialog_data.run_export_after_sync });
      general_tab_sizer->Add(export_data_checkbox, wxSizerFlags().Expand().Border(wxALL));

      // label downloads checkbox
      auto* download_labels_checkbox = new wxCheckBox(general_tab, wxID_ANY, "Enable Online Label Retrieval");
      download_labels_checkbox->SetValidator(wxGenericValidator{ &m_dialog_data.download_labels });
      general_tab_sizer->Add(download_labels_checkbox, wxSizerFlags().Expand().Border(wxALL));
      general_tab->SetSizerAndFit(general_tab_sizer);

      // Folder Locations tab/page
      auto* folder_locations_tab = new wxPanel(notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL);
      notebook->AddPage(folder_locations_tab, "Folder Locations");
      auto* folder_locations_tab_sizer = new wxBoxSizer(wxVERTICAL);

      // Label Folder directory picker and label.
      auto* label_folder_static = new wxStaticText(folder_locations_tab, wxID_ANY, "Label Folder:");
      folder_locations_tab_sizer->Add(label_folder_static, wxSizerFlags{}.Border(wxTOP|wxLEFT|wxRIGHT));

      // wx's prompt/wildcard defaults (wxDirSelectorPromptStr etc.) are extern char arrays, decay is how the API is used
      // NOLINTBEGIN(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
      auto* label_folder_dir_picker = new wxDirPickerCtrl(folder_locations_tab, wxID_ANY, wxEmptyString, wxDirSelectorPromptStr,
                                                          wxDefaultPosition, wxDefaultSize, wxDIRP_USE_TEXTCTRL | wxDIRP_DIR_MUST_EXIST);
      label_folder_dir_picker->GetTextCtrl()->SetValidator(wxGenericValidator{ &m_dialog_data.label_folder });
      folder_locations_tab_sizer->Add(label_folder_dir_picker, wxSizerFlags().Expand().Border(wxBOTTOM | wxLEFT | wxRIGHT));

      // Web Profile Folder directory picker and label
      auto* web_profile_static = new wxStaticText(folder_locations_tab, wxID_ANY, "Web Data Folder:");
      folder_locations_tab_sizer->Add(web_profile_static, wxSizerFlags{}.Border(wxTOP | wxLEFT | wxRIGHT));

      auto* web_profile_dir_picker = new wxDirPickerCtrl(folder_locations_tab, wxID_ANY, wxEmptyString, wxDirSelectorPromptStr,
                                                         wxDefaultPosition, wxDefaultSize, wxDIRP_USE_TEXTCTRL | wxDIRP_DIR_MUST_EXIST);
      web_profile_dir_picker->GetTextCtrl()->SetValidator(wxGenericValidator{ &m_dialog_data.web_client_data_folder });
      folder_locations_tab_sizer->Add(web_profile_dir_picker, wxSizerFlags().Expand().Border(wxBOTTOM|wxLEFT|wxRIGHT));

      // Web Browser file picker and label
      auto* web_browser_static = new wxStaticText(folder_locations_tab, wxID_ANY, "Web Browser:");
      folder_locations_tab_sizer->Add(web_browser_static, wxSizerFlags{}.Border(wxTOP | wxLEFT | wxRIGHT));

      auto* web_browser_file_picker = new wxFilePickerCtrl(folder_locations_tab, wxID_ANY, wxEmptyString, wxFileSelectorPromptStr,
                                                           wxFileSelectorDefaultWildcardStr, wxDefaultPosition, wxDefaultSize,
                                                           wxFLP_USE_TEXTCTRL | wxFLP_OPEN | wxFLP_FILE_MUST_EXIST);
      // NOLINTEND(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
      web_browser_file_picker->GetTextCtrl()->SetValidator(wxGenericValidator{ &m_dialog_data.web_client_app_path });
      folder_locations_tab_sizer->Add(web_browser_file_picker, wxSizerFlags().Expand().Border(wxBOTTOM | wxLEFT | wxRIGHT));

      folder_locations_tab->SetSizerAndFit(folder_locations_tab_sizer);

      auto* std_buttons = CreateStdDialogButtonSizer(wxOK | wxCANCEL | wxAPPLY);
      dlg_sizer->Add(CreateSeparatedSizer(std_buttons), wxSizerFlags().Expand().Border(wxALL));

      SetSizerAndFit(dlg_sizer);
      Centre(wxBOTH);

      // Event bindings
      Bind(wxEVT_UPDATE_UI, &PreferencesDialog::onApplyUpdateUI, this, wxID_APPLY);
      Bind(wxEVT_BUTTON, &PreferencesDialog::onApplyClicked, this, wxID_APPLY);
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


   void PreferencesDialog::onApplyClicked(wxCommandEvent& )
   {
      try
      {
         if (!Validate() || !TransferDataFromWindow()) return;

         savePreferences();
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void PreferencesDialog::onApplyUpdateUI(wxUpdateUIEvent& event)
   {
      if (TransferDataFromWindow())
         event.Enable(changesPending());
   }


   void PreferencesDialog::onOkClicked(wxCommandEvent&)
   {
      try
      {
         if (!Validate() || !TransferDataFromWindow()) return;

         savePreferences();
         AcceptAndClose();
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void PreferencesDialog::onOkUpdateUI(wxUpdateUIEvent& event)
   {
      TransferDataFromWindow();
      event.Enable(changesPending());
   }


   auto PreferencesDialog::TransferDataFromWindow() -> bool
   {
      if (!wxDialog::TransferDataFromWindow()) return false;

      // have to handle the default collection combo manually since we need to map the index to a command in our array
      const int idx = m_collection_combolist->GetSelection();
      if (idx == wxNOT_FOUND) return false;

      m_dialog_data.default_collection_cmd_id = collection_commands.at(static_cast<size_t>(idx)).first;
      return true;
   }


   auto PreferencesDialog::TransferDataToWindow() -> bool
   {
      if (!wxDialog::TransferDataToWindow()) return false;

      for (auto [idx, cmd] : vws::enumerate(collection_commands))
      {
         if (cmd.first == m_dialog_data.default_collection_cmd_id) m_collection_combolist->SetSelection(static_cast<int>(idx));
      }
      return true;
   }


   auto PreferencesDialog::Validate() -> bool
   {
      if (!wxDialog::Validate()) return false;

      try
      {
         if (m_collection_combolist->GetSelection() == wxNOT_FOUND)
            throw ctb::Error{ "Select a default collection to view when app is opened." };
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError());
         return false;
      }
      return true;
   }


   void PreferencesDialog::savePreferences()
   {
      auto& settings = wxGetApp().settings();
      settings.setAutoExportEnabled(m_dialog_data.run_export_after_sync);
      settings.setDataFolder(AppFolder::Labels, m_dialog_data.label_folder.utf8_string());
      settings.setLabelDownloadEnabled(m_dialog_data.download_labels);
      settings.setStartupCollectionCmd(m_dialog_data.default_collection_cmd_id);
      settings.setStartupSyncEnabled(m_dialog_data.sync_data_on_startup);
      settings.setWebClientPath(m_dialog_data.web_client_app_path.utf8_string());
      settings.setWebDataFolder(m_dialog_data.web_client_data_folder.utf8_string());
      m_saved_data = m_dialog_data;
   }


   void PreferencesDialog::loadSavedPreferences()
   {
      auto& settings                         = wxGetApp().settings();
      m_saved_data.default_collection_cmd_id = settings.getStartupCollectionCmd();
      m_saved_data.download_labels           = settings.isLabelDownloadEnabled();
      m_saved_data.label_folder              = settings.getDataFolder(AppFolder::Labels);
      m_saved_data.run_export_after_sync     = settings.isAutoExportEnabled();
      m_saved_data.sync_data_on_startup      = settings.isStartupSyncEnabled();
      m_saved_data.web_client_app_path       = settings.getWebClientPath();
      m_saved_data.web_client_data_folder    = settings.getWebDataFolder();

      m_dialog_data = m_saved_data;
   }


   auto PreferencesDialog::changesPending() const -> bool
   {
      return m_dialog_data != m_saved_data;
   }


}   // namespace ctb::app
