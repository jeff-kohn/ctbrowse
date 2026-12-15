/*********************************************************************
 * @file       MainFrame.cpp
 *
 * @brief      Implementation for the class MainFrame
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#include "MainFrame.h"
#include "App.h"
#include "CtCredentialManager.h"
#include "CtDatasetExportOptions.h"

#include "dialogs/ExportDatasetDialog.h"
#include "dialogs/PreferencesDialog.h"
#include "dialogs/TableSyncDialog.h"
#include "model/DatasetDefaultOptions.h"
#include "views/DatasetMultiView.h"

#include <ctb/ctb_export.h>
#include <ctb/model/CtDatasetMgr.h>
#include <ctb/model/DatasetEventSource.h>
#include <ctb/utility_chrono.h>
#include <ctb/utility_http.h>

#include "wx_helpers.h"

#include <wx/artprov.h>
#include <wx/bitmap.h>
#include <wx/filedlg.h>
#include <wx/frame.h>
#include <wx/gdicmn.h>
#include <wx/icon.h>
#include <wx/image.h>
#include <wx/menu.h>
#include <wx/notifmsg.h>
#include <wx/persist/toplevel.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/statusbr.h>
#include <wx/stockitem.h>
#include <wx/toolbar.h>
#include <wx/wupdlock.h>
#include <wx/xrc/xmlres.h>

#include <memory>


namespace ctb::app
{
   namespace
   {
      auto eventIdToTableId(int event_id) -> TableId
      {
         switch (event_id)
         {
            case CMD_COLLECTION_MY_CELLAR       : return TableId::List;
            case CMD_COLLECTION_PENDING_WINE    : return TableId::Pending;
            case CMD_COLLECTION_BOTTLE_INVENTORY: return TableId::Inventory;
            case CMD_COLLECTION_READY_TO_DRINK  : return TableId::Availability;
            case CMD_COLLECTION_CONSUMED        : return TableId::Consumed;
            case CMD_COLLECTION_PRIVATE_NOTES   : return TableId::PrivateNotes;
            case CMD_COLLECTION_PURCHASED_WINE  : return TableId::Purchase;
            case CMD_COLLECTION_TAGGED_WINES    : return TableId::Tag;
            case CMD_COLLECTION_TASTING_NOTES   : return TableId::Notes;
            default                             : throw Error(Error::Category::ArgumentError, "Table corresponding to ID {} not found.", event_id);
         }
      }


      auto loadDataset(TableId table_id) -> DatasetPtr
      {
         auto dataset = wxGetApp().getDatasetManager().loadDataset(table_id);
         DatasetDefaultOptions::applyDefaultOptions(dataset);
         return dataset;
      }


      /// @brief Load a dataset and apply options
      auto loadDataset(const CtDatasetOptions& options) -> DatasetPtr
      {
         // load dataset and then apply options.
         auto dataset = loadDataset(options.table_id);
         options.applyToDataset(dataset);
         return dataset;
      }

   }   // namespace


   [[nodiscard]] auto MainFrame::create() -> MainFrame*
   {
      try
      {
         // give base class a chance set up controls etc
         std::unique_ptr<MainFrame> wnd{ new MainFrame{} };

         const auto default_size = wnd->FromDIP(wxSize{ 800, 600 });
         if (!wnd->Create(nullptr, wxID_ANY, constants::APP_NAME_LONG, wxDefaultPosition, default_size))
         {
            throw Error{ Error::Category::UiError, constants::ERROR_WINDOW_CREATION_FAILED };
         }
         wnd->initControls();
         return wnd.release();   // top-level window manages its own lifetime, we return non-owning pointer
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
         throw;
      }
   }


   void MainFrame::notifySuccess(std::string_view title, std::string_view message)
   {
      wxNotificationMessage notification{ wxFromSV(title), wxFromSV(message), this, wxICON_INFORMATION };
      notification.Show(wxNotificationMessage::Timeout_Auto);
   }


   auto MainFrame::getWinePopupMenu() const -> wxMenuPtr
   {
      if (!m_event_source->hasDataset()) return {};


      // build our popup menu based first on the universal commands then the property/dataset-specific ones.
      auto popup_menu = std::make_unique<wxMenu>();
      popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_WINE_DETAILS, constants::CMD_ONLINE_VIEW_ON_CT_LBL,
                                         constants::CMD_ONLINE_VIEW_ON_CT_TIP, wxITEM_NORMAL });

      popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_SEARCH_VINTAGES, constants::CMD_ONLINE_SEARCH_VINTAGES_LBL,
                                         constants::CMD_ONLINE_SEARCH_VINTAGES_TIP, wxITEM_NORMAL });

      popup_menu->AppendSeparator();
      popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_DRINK_WINDOW, constants::CMD_ONLINE_DRINK_WINDOW_LBL,
                                         constants::CMD_ONLINE_DRINK_WINDOW_TIP, wxITEM_NORMAL });

      popup_menu->AppendSeparator();
      popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_ADD_TASTING_NOTE, constants::CMD_ONLINE_ADD_TASTING_NOTE_LBL,
                                         constants::CMD_ONLINE_ADD_TASTING_NOTE_LBL, wxITEM_NORMAL });

      auto dataset = m_event_source->getDataset();
      if (dataset->getTableId() != TableId::Pending)   // could be confusing whether accepting pending or adding new order
      {
         popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_ADD_TO_CELLAR, constants::CMD_ONLINE_ADD_TO_CELLAR_LBL,
                                            constants::CMD_ONLINE_ADD_TO_CELLAR_TIP, wxITEM_NORMAL });
      }

      if (dataset->getTableId() == TableId::Inventory
          or dataset->hasProperty(CtProp::QtyOnHand))   // can only drink if have available inventory
      {
         popup_menu->AppendSeparator();
         popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_DRINK_REMOVE, constants::CMD_ONLINE_DRINK_REMOVE_LBL,
                                            constants::CMD_ONLINE_DRINK_REMOVE_LBL, wxITEM_NORMAL });
      }

      // only show these in Pending view for now, might want to reconsider for other views that have pending qtry
      if (dataset->getTableId() == TableId::Pending)
      {
         popup_menu->AppendSeparator();
         popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_ACCEPT_PENDING, constants::CMD_ONLINE_ACCEPT_PENDING_LBL,
                                            constants::CMD_ONLINE_ACCEPT_PENDING_TIP, wxITEM_NORMAL });
         popup_menu->Append(new wxMenuItem{ popup_menu.get(), CmdId::CMD_ONLINE_EDIT_ORDER, constants::CMD_ONLINE_EDIT_ORDER_LBL,
                                            constants::CMD_ONLINE_EDIT_ORDER_LBL, wxITEM_NORMAL });
      }

      return popup_menu;
   }


   MainFrame::MainFrame() : m_event_source{ DatasetEventSource::create() }, m_dataset_events{ m_event_source }
   {}


   void MainFrame::initControls()
   {
      SetTitle(constants::APP_NAME_LONG);
      SetIcon(wxIcon{ constants::RES_NAME_ICON_PRODUCT });

      // We don't actually create the child view until a dataset is opened.
      createMenuBar();
      createToolBar();
      m_status_bar = CreateStatusBar(2);

      // Dataset event
      m_dataset_events.setDefaultHandler(
         [this](const DatasetEvent& event)
         {
            onDatasetEvent(event);
         });

      // File menu handlers
      Bind(wxEVT_MENU, &MainFrame::onMenuFilePreferences, this, CmdId::CMD_FILE_PREFERENCES);
      Bind(wxEVT_MENU, &MainFrame::onMenuFileOpen, this, CmdId::CMD_FILE_OPEN);
      Bind(wxEVT_MENU, &MainFrame::onMenuFileSave, this, CmdId::CMD_FILE_SAVE);
      Bind(wxEVT_MENU, &MainFrame::onMenuFileSyncData, this, CmdId::CMD_FILE_DOWNLOAD_DATA);
      Bind(wxEVT_MENU, &MainFrame::onMenuFileSyncData, this, CmdId::CMD_FILE_DOWNLOAD_DATA);
      Bind(wxEVT_MENU, &MainFrame::onMenuFileQuit, this, wxID_EXIT);

      // Edit menu handlers
      Bind(wxEVT_MENU, &MainFrame::onMenuEditFind, this, wxID_FIND);
      Bind(wxEVT_MENU, &MainFrame::onMenuEditRefresh, this, CMD_EDIT_REFRESH_DATA);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuEditRefreshUpdateUI, this, CMD_EDIT_REFRESH_DATA);
      Bind(wxEVT_MENU, &MainFrame::onMenuEditClearFilters, this, CMD_EDIT_CLEAR_FILTERS);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuEditClearFiltersUpdateUI, this, CMD_EDIT_CLEAR_FILTERS);
      Bind(wxEVT_MENU, &MainFrame::onMenuEditExportData, this, CMD_EDIT_EXPORT_CELLAR);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuEditExportDataUpdateUI, this, CMD_EDIT_EXPORT_CELLAR);

      // Collection menu handlers
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_MY_CELLAR);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_PENDING_WINE);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_BOTTLE_INVENTORY);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_READY_TO_DRINK);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_CONSUMED);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_PRIVATE_NOTES);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_PURCHASED_WINE);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_TAGGED_WINES);
      Bind(wxEVT_MENU, &MainFrame::onMenuCollection, this, CmdId::CMD_COLLECTION_TASTING_NOTES);

      // Online menu events
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineWineDetails, this, CMD_ONLINE_WINE_DETAILS);
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineSearchVintages, this, CMD_ONLINE_SEARCH_VINTAGES);
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineDrinkWindow, this, CMD_ONLINE_DRINK_WINDOW);
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineAddToCellar, this, CMD_ONLINE_ADD_TO_CELLAR);
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineAddTastingNote, this, CMD_ONLINE_ADD_TASTING_NOTE);
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineAcceptDelivery, this, CMD_ONLINE_ACCEPT_PENDING);
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineEditOrder, this, CMD_ONLINE_EDIT_ORDER);
      Bind(wxEVT_MENU, &MainFrame::onMenuOnlineDrinkRemove, this, CMD_ONLINE_DRINK_REMOVE);

      // UI update handlers for online menu commands
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineWineSelectionUI, this, CMD_ONLINE_WINE_DETAILS);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineWineSelectionUI, this, CMD_ONLINE_SEARCH_VINTAGES);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineWineSelectionUI, this, CMD_ONLINE_DRINK_WINDOW);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineWineSelectionUI, this, CMD_ONLINE_ADD_TASTING_NOTE);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineAddToCellarUI, this, CMD_ONLINE_ADD_TO_CELLAR);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineAcceptDeliveryUI, this, CMD_ONLINE_EDIT_ORDER);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineAcceptDeliveryUI, this, CMD_ONLINE_ACCEPT_PENDING);
      Bind(wxEVT_UPDATE_UI, &MainFrame::onMenuOnlineDrinkRemoveUI, this, CMD_ONLINE_DRINK_REMOVE);

      // Toolbar event handlers
      m_search_ctrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, &MainFrame::onToolbarSearchCancelBtn, this);
      m_search_ctrl->Bind(wxEVT_SEARCHCTRL_SEARCH_BTN, &MainFrame::onToolbarSearchBtn, this);
      m_search_ctrl->Bind(wxEVT_TEXT_ENTER, &MainFrame::onToolbarSearchTextEnter, this);
      m_search_ctrl->Bind(wxEVT_KEY_DOWN, &MainFrame::onToolbarSearchKeyDown, this);

      Bind(wxEVT_CLOSE_WINDOW, &MainFrame::onCloseWindow, this);

      if (!wxPersistentRegisterAndRestore(this, constants::RES_NAME_MAINFRAME))
      {
         Center(wxBOTH);
      }
   }


   void MainFrame::createMenuBar()
   {
      using namespace constants;

      m_menu_bar = new wxMenuBar();

      // File menu
      auto* menu_file = new wxMenu();

      auto* menu_load_options =
         new wxMenuItem{ menu_file, CmdId::CMD_FILE_OPEN, constants::CMD_FILE_OPEN_LBL, constants::CMD_FILE_OPEN_TIP, wxITEM_NORMAL };
      menu_file->Append(menu_load_options);

      auto* menu_save_options =
         new wxMenuItem{ menu_file, CmdId::CMD_FILE_SAVE, constants::CMD_FILE_SAVE_LBL, constants::CMD_FILE_SAVE_TIP, wxITEM_NORMAL };
      menu_file->Append(menu_save_options);
      menu_file->AppendSeparator();

      auto* menu_sync_data = new wxMenuItem{ menu_file, CmdId::CMD_FILE_DOWNLOAD_DATA, constants::CMD_FILE_DOWNLOAD_DATA_LBL,
                                             constants::CMD_FILE_DOWNLOAD_DATA_TIP, wxITEM_NORMAL };
      menu_file->Append(menu_sync_data);
      menu_file->AppendSeparator();

      auto* menu_file_preferences = new wxMenuItem{
         menu_file,
         CmdId::CMD_FILE_PREFERENCES,
         constants::CMD_FILE_PREFERENCES_LBL,
         constants::CMD_FILE_PREFERENCES_TIP,
         wxITEM_NORMAL
      };
      menu_file->Append(menu_file_preferences);
      menu_file->AppendSeparator();

      auto* menu_file_quit = new wxMenuItem(menu_file, wxID_EXIT);
      menu_file->Append(menu_file_quit);
      m_menu_bar->Append(menu_file, wxGetStockLabel(wxID_FILE));


      // Edit Menu
      auto* menu_edit      = new wxMenu();
      auto* menu_edit_find = new wxMenuItem{ menu_edit, wxID_FIND };
      menu_edit_find->SetBitmap(wxArtProvider::GetBitmapBundle(wxART_FIND, wxART_MENU));
      menu_edit->Append(menu_edit_find);
      menu_edit->AppendSeparator();

      auto* menu_edit_refresh = new wxMenuItem{ menu_edit, CMD_EDIT_REFRESH_DATA, CMD_EDIT_REFRESH_DATA_LBL, CMD_EDIT_REFRESH_DATA_TIP };
      menu_edit->Append(menu_edit_refresh);
      menu_edit->AppendSeparator();

      auto* menu_edit_clear = new wxMenuItem{ menu_edit, CMD_EDIT_CLEAR_FILTERS, CMD_EDIT_CLEAR_FILTERS_LBL, CMD_EDIT_CLEAR_FILTERS_TIP };
      menu_edit->Append(menu_edit_clear);
      m_menu_bar->Append(menu_edit, wxGetStockLabel(wxID_EDIT));

      // Edit|Export submenu
      menu_edit->AppendSeparator();
      menu_edit->Append(CMD_EDIT_EXPORT_CELLAR, constants::CMD_EDIT_EXPORT_DATA);

      // Collection Menu
      auto* menu_data = new wxMenu();
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_MY_CELLAR, constants::CMD_COLLECTION_MY_CELLAR_LBL,
                                        constants::CMD_COLLECTION_MY_CELLAR_TIP, wxITEM_NORMAL });
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_BOTTLE_INVENTORY, constants::CMD_COLLECTION_BOTTLE_INVENTORY_LBL,
                                        constants::CMD_COLLECTION_BOTTLE_INVENTORY_TIP, wxITEM_NORMAL });
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_READY_TO_DRINK, constants::CMD_COLLECTION_READY_TO_DRINK_LBL,
                                        constants::CMD_COLLECTION_READY_TO_DRINK_TIP, wxITEM_NORMAL });
      menu_data->AppendSeparator();
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_PENDING_WINE, constants::CMD_COLLECTION_PENDING_WINE_LBL,
                                        constants::CMD_COLLECTION_PENDING_WINE_TIP, wxITEM_NORMAL });
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_TAGGED_WINES, constants::CMD_COLLECTION_TAGGED_WINES_LBL,
                                        constants::CMD_COLLECTION_TAGGED_WINES_TIP, wxITEM_NORMAL });
      menu_data->AppendSeparator();
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_TASTING_NOTES, constants::CMD_COLLECTION_TASTING_NOTES_LBL,
                                        constants::CMD_COLLECTION_TASTING_NOTES_TIP, wxITEM_NORMAL });
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_PRIVATE_NOTES, constants::CMD_COLLECTION_PRIVATE_NOTES_LBL,
                                        constants::CMD_COLLECTION_PRIVATE_NOTES_TIP, wxITEM_NORMAL });
      menu_data->AppendSeparator();
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_PURCHASED_WINE, constants::CMD_COLLECTION_PURCHASED_WINE_LBL,
                                        constants::CMD_COLLECTION_PURCHASED_WINE_TIP, wxITEM_NORMAL });
      menu_data->Append(new wxMenuItem{ menu_data, CmdId::CMD_COLLECTION_CONSUMED, constants::CMD_COLLECTION_CONSUMED_LBL,
                                        constants::CMD_COLLECTION_CONSUMED_TIP, wxITEM_NORMAL });
      m_menu_bar->Append(menu_data, constants::LBL_MENU_COLLECTION);

      // Wine Menu
      auto* menu_wine = new wxMenu();
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_WINE_DETAILS, constants::CMD_ONLINE_WINE_DETAILS_LBL,
                                        constants::CMD_ONLINE_WINE_DETAILS_TIP, wxITEM_NORMAL });
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_SEARCH_VINTAGES, constants::CMD_ONLINE_SEARCH_VINTAGES_LBL,
                                        constants::CMD_ONLINE_SEARCH_VINTAGES_TIP, wxITEM_NORMAL });
      menu_wine->AppendSeparator();
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_DRINK_WINDOW, constants::CMD_ONLINE_DRINK_WINDOW_LBL,
                                        constants::CMD_ONLINE_DRINK_WINDOW_TIP, wxITEM_NORMAL });
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_ADD_TO_CELLAR, constants::CMD_ONLINE_ADD_TO_CELLAR_LBL,
                                        constants::CMD_ONLINE_ADD_TO_CELLAR_TIP, wxITEM_NORMAL });
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_ADD_TASTING_NOTE, constants::CMD_ONLINE_ADD_TASTING_NOTE_LBL,
                                        constants::CMD_ONLINE_ADD_TASTING_NOTE_LBL, wxITEM_NORMAL });

      menu_wine->AppendSeparator();
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_ACCEPT_PENDING, constants::CMD_ONLINE_ACCEPT_PENDING_LBL,
                                        constants::CMD_ONLINE_ACCEPT_PENDING_TIP, wxITEM_NORMAL });
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_EDIT_ORDER, constants::CMD_ONLINE_EDIT_ORDER_LBL,
                                        constants::CMD_ONLINE_EDIT_ORDER_LBL, wxITEM_NORMAL });
      menu_wine->AppendSeparator();
      menu_wine->Append(new wxMenuItem{ menu_wine, CmdId::CMD_ONLINE_DRINK_REMOVE, constants::CMD_ONLINE_DRINK_REMOVE_LBL,
                                        constants::CMD_ONLINE_DRINK_REMOVE_LBL, wxITEM_NORMAL });

      m_menu_bar->Append(menu_wine, constants::LBL_MENU_WINE);
      SetMenuBar(m_menu_bar);
   }


   void MainFrame::createToolBar()
   {
      const auto toolbar_size = wxSize{ 24, 24 };

      m_tool_bar = CreateToolBar();

      auto bmp = wxBitmapBundle::FromSVGResource("TOOLBAR_OPEN", toolbar_size);
      assert(bmp.IsOk());
      m_tool_bar->AddTool(CmdId::CMD_FILE_OPEN, wxEmptyString, bmp, constants::CMD_FILE_OPEN_TIP);

      bmp = wxBitmapBundle::FromSVGResource("TOOLBAR_SAVE", toolbar_size);
      assert(bmp.IsOk());
      m_tool_bar->AddTool(CmdId::CMD_FILE_SAVE, wxEmptyString, bmp, constants::CMD_FILE_SAVE_TIP);

      bmp = wxBitmapBundle::FromSVGResource("TOOLBAR_REFRESH", toolbar_size);
      assert(bmp.IsOk());
      m_tool_bar->AddTool(CmdId::CMD_EDIT_REFRESH_DATA, wxEmptyString, bmp, constants::CMD_EDIT_REFRESH_DATA_TIP);

      bmp = wxBitmapBundle::FromSVGResource("TOOLBAR_DOWNLOAD", toolbar_size);
      assert(bmp.IsOk());
      m_tool_bar->AddTool(CmdId::CMD_FILE_DOWNLOAD_DATA, wxEmptyString, bmp, constants::CMD_FILE_DOWNLOAD_DATA_TIP);

      bmp = wxBitmapBundle::FromSVGResource("TOOLBAR_CLEAR_FILTERS", toolbar_size);
      assert(bmp.IsOk());
      m_tool_bar->AddTool(CmdId::CMD_EDIT_CLEAR_FILTERS, wxEmptyString, bmp, constants::CMD_EDIT_CLEAR_FILTERS_TIP);
      m_tool_bar->AddSeparator();

      m_search_ctrl = new wxSearchCtrl(m_tool_bar, wxID_ANY, wxEmptyString);
      m_search_ctrl->ShowSearchButton(true);
      m_search_ctrl->ShowCancelButton(true);
      m_tool_bar->AddControl(m_search_ctrl);

      m_tool_bar->Realize();
      m_search_ctrl->SetFocus();
   }


   void MainFrame::onMenuFilePreferences([[maybe_unused]] wxCommandEvent& event)
   {
      try
      {
         PreferencesDialog dlg{ this };
         dlg.ShowModal();
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }

   }


   void MainFrame::onMenuFileSave(wxCommandEvent&)
   {
      try
      {
         auto dataset = getDataset();

         wxFileDialog save_dialog{ this,
                                   constants::FILE_OPEN_COLLECTION_FILTER,
                                   wxGetApp().settings().getDataFolder(AppFolder::Favorites),
                                   dataset->getCollectionName(),
                                   constants::FILE_COLLECTION_CTBC_FILTER,
                                   wxFD_SAVE | wxFD_OVERWRITE_PROMPT };

         if (save_dialog.ShowModal() == wxID_OK)
         {
            wxBusyCursor busy{};

            fs::path file_path = save_dialog.GetPath().utf8_string();
            dataset->setCollectionName(file_path.stem().generic_string());
            auto options = CtDatasetOptions::retrieveOptions(dataset);
            CtDatasetOptions::saveOptions(options, file_path, true);
            SetTitle(ctb::format("{} - {}", dataset->getCollectionName(), constants::APP_NAME_LONG));
            m_event_source->signal(DatasetEvent::Id::DatasetRenamed);
         }
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuFileOpen(wxCommandEvent&)
   {
      try
      {
         wxFileDialog open_dialog{
            this,          constants::FILE_OPEN_COLLECTION_FILTER, wxGetApp().settings().getDataFolder(AppFolder::Favorites),
            wxEmptyString, constants::FILE_COLLECTION_CTBC_FILTER, wxFD_OPEN | wxFD_FILE_MUST_EXIST
         };

         if (open_dialog.ShowModal() == wxID_CANCEL) return;

         wxBusyCursor busy{};
         auto         path    = open_dialog.GetPath().utf8_string();
         auto         options = CtDatasetOptions::loadOptionsFile(path);
         auto         dataset = loadDataset(options);
         setDataset(dataset);
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   namespace
   {
      auto getCollectionsForTable(TableId table_id, fs::path collection_folder) -> std::vector<CtDatasetOptions>
      {
         return enumFilesOfType(constants::STR_DATASET_COLLECTION_EXTENSION, collection_folder)
              | vws::transform(&CtDatasetOptions::loadOptionsFile)
              | vws::filter(
                   [&table_id](const auto& options)
                   {
                      return options.table_id == table_id;
                   })
              | rng::to<std::vector>();
      };

      void runAutoExportsForTable(TableId table_id)
      {
         const auto export_collections_folder = wxGetApp().settings().getDataFolder(AppFolder::AutoExport);
         const auto export_collections        = getCollectionsForTable(table_id, export_collections_folder);

         DatasetPtr ds{}; // don't load until we're sure we need it.

         for (const auto& collection : export_collections)
         {
            try
            {
               if (!ds)
               {
                  ds = wxGetApp().getDatasetManager().loadDataset(table_id);
               }
               collection.applyToDataset(ds);
               auto export_options = getExportOptionsForDataset(ds);
               exportDatasetToFile(export_options.target_path, ds, export_options.props_to_export | rng::to<std::vector>());
            }
            catch (...)
            {
               log::error("Error processing auto-export for collection '{}'. {}",
                          collection.collection_name,
                          packageError().formattedMessage());
            }
         }
      }
   }   // namespace

   void MainFrame::onMenuFileSyncData([[maybe_unused]] wxCommandEvent& event)
   {
      try
      {
         TableSyncDialog dlg(this);
         if (dlg.ShowModal() != wxID_OK) return;

         CtCredentialManager cred_mgr{};
         const auto*         cred_name   = constants::CELLARTRACKER_DOT_COM;
         auto                prompt_msg  = ctb::format(constants::FMT_CREDENTIALDLG_PROMPT_MSG, cred_name);
         auto                cred_result = cred_mgr.loadCredential(cred_name, prompt_msg, true);

         if (!cred_result)
         {
            if (cred_result.error().category == Error::Category::OperationCanceled) return;
            throw Error{ cred_result.error() };
         }

         auto tables = dlg.selectedTables();
         rng::for_each(tables,
                       [this](auto table_id)
                       {
                          setStatusText(constants::FMT_STATUS_TABLE_DOWNLOADING, getTableDescription(table_id));
                       });

         wxGetApp().getDatasetManager().downloadTablesAsync(
            tables,
            *cred_result,
            [this](TableResult result)
            {

               // Run export on background thread
               if (wxGetApp().settings().isAutoExportEnabled() and result.has_value()) runAutoExportsForTable(result->table_id);

               // Update ui on main thread
               CallAfter(
                  [this, result = std::move(result)]
                  {
                     if (result)
                     {
                        auto ds = getDataset(false);
                        if (ds and ds->getTableId() == result->table_id)
                        {
                           wxPostEvent(this, wxCommandEvent{ wxEVT_MENU, CMD_EDIT_REFRESH_DATA });
                        }
                        setStatusText(constants::FMT_STATUS_TABLE_DOWNLOADED, getTableDescription(result->table_id));
                     }
                     else
                     {
                        SetStatusText(result.error().formattedMessage());
                     }
                  });
            });
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuFileQuit([[maybe_unused]] wxCommandEvent& event)
   {
      Close(true);
   }


   void MainFrame::onMenuEditRefreshUpdateUI([[maybe_unused]] wxUpdateUIEvent& event)
   {
      try
      {
         event.Enable(m_event_source->hasDataset());
      }
      catch (...)
      {
         log::exception(packageError());
      }
   }


   void MainFrame::onMenuEditClearFilters([[maybe_unused]] wxCommandEvent& event)
   {
      wxBusyCursor busy{};
      try
      {
         auto&& dataset = getDataset();
         dataset->multivalFilters().clear();
         dataset->propFilters().clear();
         m_dataset_events.signal_source(DatasetEvent::Id::DatasetFiltered, false);
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuEditClearFiltersUpdateUI([[maybe_unused]] wxUpdateUIEvent& event)
   {
      bool enable = false;
      if (auto dataset = getDataset(false); (dataset != nullptr) && (!dataset->multivalFilters().empty() or !dataset->propFilters().empty()))
      
         {
            enable = true;
         }
      
      event.Enable(enable);
   }

   void MainFrame::onMenuEditExportData([[maybe_unused]] wxCommandEvent& event)
   {
      using enum CtProp;
      try
      {
         auto                ds = getDataset(true);
         ExportDatasetDialog dlg(this, getDataset(true));

         if (dlg.ShowModal() == wxID_CANCEL) return;

         auto& options     = dlg.exportOptions();
         auto  target_path = options.target_path;
         auto  props       = options.props_to_export | rng::to<std::vector>();
         exportDatasetToFile(target_path, getDataset(), props);
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }

   void MainFrame::onMenuEditExportDataUpdateUI([[maybe_unused]] wxUpdateUIEvent& event)
   {
      bool enable = false;
      auto ds     = getDataset(false);

      if (ds)
      {
         switch (ds->getTableId())
         {
            case TableId::Availability: [[fallthrough]];
            case TableId::Consumed    : [[fallthrough]];
            case TableId::Inventory   : [[fallthrough]];
            case TableId::List        : [[fallthrough]];
            case TableId::Pending     : [[fallthrough]];
            case TableId::Notes       : enable = true; break;
            default                   : break;
         };
      }
      event.Enable(enable);
   }


   void MainFrame::onMenuEditRefresh([[maybe_unused]] wxCommandEvent& event)
   {
      try
      {
         wxBusyCursor busy{};
         auto         options = CtDatasetOptions::retrieveOptions(m_event_source->getDataset());
         setDataset(loadDataset(options));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuEditFind([[maybe_unused]] wxCommandEvent& event)
   {
      try
      {
         m_search_ctrl->SetFocus();
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuCollection([[maybe_unused]] wxCommandEvent& event)
   {
      wxBusyCursor         busy{};
      wxWindowUpdateLocker lock{ this };
      try
      {
         // apply any previously-saved default settings before attaching to source
         auto dataset = loadDataset(eventIdToTableId(event.GetId()));
         DatasetDefaultOptions::applyDefaultOptions(dataset);
         setDataset(dataset);
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineWineDetails(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset = getDataset();
         auto wine_id = dataset->getRowProperty(*m_selected_row, CtProp::iWineId).asUInt64().value_or(0);
         wxLaunchDefaultBrowser(getWineDetailsUrl(wine_id));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineSearchVintages(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset = getDataset();
         auto wine    = dataset->getRowProperty(*m_selected_row, CtProp::WineName).asString();
         wxLaunchDefaultBrowser(getWineVintagesUrl(wine));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineDrinkWindow(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset = getDataset();
         auto wine_id = dataset->getRowProperty(*m_selected_row, CtProp::iWineId).asUInt64().value_or(0);
         wxLaunchDefaultBrowser(getDrinkWindowUrl(wine_id));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineAddToCellar(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset = getDataset();
         auto wine_id = dataset->getRowProperty(*m_selected_row, CtProp::iWineId).asUInt64().value_or(0);
         wxLaunchDefaultBrowser(getAddToCellarUrl(wine_id));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineAddTastingNote(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset = getDataset();
         auto wine_id = dataset->getRowProperty(*m_selected_row, CtProp::iWineId).asUInt64().value_or(0);
         wxLaunchDefaultBrowser(getAddTastingNoteUrl(wine_id));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineAcceptDelivery(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset     = getDataset();
         auto wine_id     = dataset->getRowProperty(*m_selected_row, CtProp::iWineId).asUInt64().value_or(0);
         auto purchase_id = dataset->getRowProperty(*m_selected_row, CtProp::PendingPurchaseId).asUInt64().value_or(0);
         wxLaunchDefaultBrowser(getAcceptPendingUrl(wine_id, purchase_id, getCalendarDate()));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineEditOrder(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset     = getDataset();
         auto wine_id     = dataset->getRowProperty(*m_selected_row, CtProp::iWineId).asUInt64().value_or(0);
         auto purchase_id = dataset->getRowProperty(*m_selected_row, CtProp::PendingPurchaseId).asUInt64().value_or(0);
         wxLaunchDefaultBrowser(getEditPendingUrl(wine_id, purchase_id));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineDrinkRemove(wxCommandEvent&)
   {
      if (!m_selected_row) return;
      try
      {
         auto dataset = getDataset();
         auto wine_id = dataset->getRowProperty(*m_selected_row, CtProp::iWineId).asUInt64().value_or(0);
         wxLaunchDefaultBrowser(getDrinkRemoveUrl(wine_id));
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onMenuOnlineWineSelectionUI(wxUpdateUIEvent& event)
   {
      // Enable only when a wine row is selected
      event.Enable(m_selected_row.has_value());
   }


   void MainFrame::onMenuOnlineAddToCellarUI(wxUpdateUIEvent& event)
   {
      auto dataset = getDataset(false);
      bool enable  = m_selected_row and dataset.get() and (dataset->getTableId() != TableId::Pending);
      event.Enable(enable);
   }


   void MainFrame::onMenuOnlineAcceptDeliveryUI(wxUpdateUIEvent& event)
   {
      auto dataset = getDataset(false);
      bool enable  = m_selected_row and dataset.get() and (dataset->getTableId() == TableId::Pending);
      event.Enable(enable);
   }


   void MainFrame::onMenuOnlineDrinkRemoveUI(wxUpdateUIEvent& event)
   {
      try
      {
         auto dataset = getDataset();
         bool enable  = dataset.get()
                   and m_selected_row
                   and (dataset->getTableId() == TableId::Inventory
                        or dataset->getRowProperty(*m_selected_row, CtProp::QtyOnHand).asInt32().value_or(0) > 0);
         event.Enable(enable);
      }
      catch (...)
      {
         log::exception(packageError());
      }
   }


   void MainFrame::onToolbarSearchBtn([[maybe_unused]] wxCommandEvent& event)
   {
      try
      {
         doSearchFilter();
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onToolbarSearchCancelBtn([[maybe_unused]] wxCommandEvent& event)
   {
      try
      {
         clearSearchFilter();
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onToolbarSearchKeyDown(wxKeyEvent& event)
   {
      try
      {
         switch (event.GetKeyCode())
         {
            case WXK_TAB: m_view->SetFocus(); break;

            case WXK_ESCAPE: clearSearchFilter(); break;

            default: event.Skip();
         }
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }


   void MainFrame::onToolbarSearchTextEnter([[maybe_unused]] wxCommandEvent& event)
   {
      try
      {
         doSearchFilter();
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
   }

   void MainFrame::onCloseWindow(wxCloseEvent& event)
   {
      wxGetApp().fireShutdown();
      event.Skip();
   }


   void MainFrame::clearSearchFilter()
   {
      if (!m_event_source->hasDataset()) return;
      try
      {
         m_search_ctrl->ChangeValue("");
         m_event_source->getDataset()->clearSubStringFilter();
         m_event_source->signal(DatasetEvent::Id::DatasetFiltered);
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError(), true);
      }
      updateStatusBarCounts();
   }


   void MainFrame::doSearchFilter()
   {
      if (!m_event_source->hasDataset()) return;
      try
      {
         auto dataset = m_event_source->getDataset();
         if (dataset->filterBySubstring(m_search_ctrl->GetValue().wx_str()))
         {
            m_event_source->signal(DatasetEvent::Id::DatasetSubStringFilter);
         }
         else
         {
            wxGetApp().displayInfoMessage(constants::INFO_MSG_NO_MATCHING_ROWS);
            m_search_ctrl->SetFocus();
            m_search_ctrl->SelectAll();
         }
      }
      catch (...)
      {
         wxGetApp().displayErrorMessage(packageError());
      }
      updateStatusBarCounts();
   }


   auto MainFrame::getDataset(bool throw_on_null) const -> DatasetPtr
   {
      auto dataset = m_event_source->getDataset();
      if (nullptr == dataset.get() and throw_on_null) throw Error{ Error::Category::ArgumentError, constants::ERROR_STR_NULLPTR_ARG };
      return dataset;
   }


   void MainFrame::setDataset(const DatasetPtr& dataset)
   {
      wxWindowUpdateLocker lock{ this };

      // clean up existing view and dataset. setting dataset to nullptr will fire the DatasetRemoved event so UI elements can
      // perform cleanup if necessary.
      m_event_source->setDataset(nullptr);
      if (m_view)
      {
         m_view->Destroy();
         m_view = nullptr;
      }

      if (dataset)
      {
         // our views are dynamic based on the dataset, so we need to make sure that m_event_source has the new
         // dataset before creating the view, which means we'll set the dataset but defer the Initialized event
         // until after we create thew view so that sub-views and controls have a chance to receive it.
         m_event_source->setDataset(dataset, false);
         m_view = DatasetMultiView::create(this, m_event_source);
         m_event_source->signal(DatasetEvent::Id::DatasetInitialize);

         // Force a complete redraw of everything
         auto collection_name = dataset->getCollectionName();
         auto dataset_name    = getTableDescription(dataset->getTableId());
         if (collection_name != dataset_name)
         {
            SetTitle(ctb::format("{} ({}) - {}", dataset->getCollectionName(), constants::APP_NAME_LONG, dataset_name));
         }
         else
         {
            SetTitle(ctb::format("{} - {}", dataset->getCollectionName(), constants::APP_NAME_LONG));
         }
         Layout();
         SendSizeEvent();
         Update();
      }
   }


   void MainFrame::updateStatusBarCounts()
   {
      std::string summary{};
      std::string row_pos{};
      if (m_event_source->hasDataset())
      {
         auto ds = m_event_source->getDataset();
         summary = ds->getDataSummary();
         row_pos = format("Current Row : {}/{}", ds->rowPosition() + 1, ds->rowCount());
      }
      SetStatusText(summary, 0);
      SetStatusText(row_pos, 1);
   }


   void MainFrame::onDatasetEvent([[maybe_unused]] const DatasetEvent& event)
   {
      m_selected_row = event.affected_row;
      updateStatusBarCounts();
   }

}   // namespace ctb::app

