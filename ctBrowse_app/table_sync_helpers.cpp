/*********************************************************************
* @file       table_sync_helpers.cpp
*
* @brief      Implementation for helpers used when syncing tables from CellarTracker
*
* @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
*********************************************************************/

#include "table_sync_helpers.h"
#include "App.h"
#include "CtDatasetExportOptions.h"
#include "MainFrame.h"

#include <ctb/constants.h>
#include <ctb/ctb_export.h>
#include <ctb/model/CtDatasetMgr.h>
#include <ctb/model/CtDatasetOptions.h>
#include <ctb/tables/table_data.h>
#include <ctb/utility.h>

#include <fmt/ranges.h>
#include <set>
#include <string>
#include <vector>


namespace ctb::app
{
   namespace
   {
      auto getSucceededTableIds(const MultiTableResult& results)
      {
         return results
              | vws::filter(
                   [](const auto& table_result)
                   {
                      return table_result.second.has_value();
                   })
              | vws::transform(
                   [](const auto& table_result)
                   {
                      return table_result.first;
                   })
              | rng::to<std::set>();
      }

      auto getFailedTableIds(const MultiTableResult& results)
      {
         return results
              | vws::filter(
                   [](const auto& table_result)
                   {
                      return !table_result.second.has_value();
                   })
              | vws::transform(
                   [](const auto& table_result)
                   {
                      return table_result.first;
                   })
              | rng::to<std::set>();
      }

      template<rng::input_range RngT> requires std::same_as<std::remove_cvref_t<rng::range_value_t<RngT>>, TableId>
      auto getTableNames(RngT&& table_ids) -> std::set<std::string>
      {
         return std::forward<RngT>(table_ids)
              | vws::transform(
                   [](auto id)
                   {
                      return std::string{ getTableDescription(id) };
                   })
              | rng::to<std::set>();
      }

      auto getCollectionsForTable(TableId table_id, const fs::path& collection_folder) -> std::vector<CtDatasetOptions>
      {
         return enumFilesOfType(constants::STR_DATASET_COLLECTION_EXTENSION, collection_folder)
              | vws::transform(&CtDatasetOptions::loadOptionsFile)
              | vws::filter(
                   [&table_id](const auto& options)
                   {
                      return options.table_id == table_id;
                   })
              | rng::to<std::vector>();
      }

      void runAutoExportsForTable(TableId table_id)
      {
         const auto export_collections_folder = wxGetApp().settings().getDataFolder(AppFolder::AutoExport);
         const auto export_collections        = getCollectionsForTable(table_id, export_collections_folder);

         DatasetPtr ds{};   // don't load until we're sure we need it.

         for (const auto& collection : export_collections)
         {
            try
            {
               if (!ds)
               {
                  ds = wxGetApp().getDatasetManager().loadDataset(table_id);
               }
               collection.applyToDataset(ds);
               auto export_options = wxGetApp().settings().getExportOptionsForDataset(ds);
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


   void multiTableDownloadCallback(MultiTableResult results)
   {
      auto auto_export_enabled = wxGetApp().settings().isAutoExportEnabled();

      // log all the table results, while we're at it see if there are any auto-export jobs that should run.
      // we do this before CallAfter() so it's on the background thread.
      for (const auto& [id, result] : results)
      {
         if (result)
         {
            log::info("Successfully downloaded table {} ({} bytes)", getTableDescription(result->table_id), result->file_size);

            if (auto_export_enabled) runAutoExportsForTable(result->table_id);
         }
         else
         {
            log::warn("Download of table {} failed. {}", getTableDescription(id), result.error().formattedMessage());
         }
      }

      auto succeeded_tables = getSucceededTableIds(results);
      auto failed_tables    = getFailedTableIds(results);

      if (!succeeded_tables.empty())
      {
         wxGetApp().CallAfter(
            [succeeded_tables]
            {
               wxGetApp().createNotification(
                  constants::APP_NAME_LONG,
                  ctb::format(constants::FMT_TABLE_DOWNLOAD_SUCCESSFUL_TOAST, fmt::join(getTableNames(succeeded_tables), "\n\t")));

               // check if the currently displayed collection in the UI should be refreshed.
               auto* wnd = wxGetApp().getMainWindow();
               if (wnd)
               {
                  auto current_collection = wnd->currentCollection();

                  bool update_needed = rng::any_of(succeeded_tables,
                                                   [current_collection](auto id)
                                                   {
                                                      return id == current_collection;
                                                   });
                  if (update_needed)
                  {
                     wxPostEvent(wnd, wxCommandEvent{ wxEVT_MENU, CMD_EDIT_REFRESH_DATA });
                  }
               }
            });
      }

      if (!failed_tables.empty())
      {
         const bool auth_failed = rng::any_of(results | vws::values,
                                              [](const TableResult& result)
                                              {
                                                 return !result and result.error().category == Error::Category::AuthenticationError;
                                              });

         wxGetApp().CallAfter(
            [failed_tables, auth_failed]
            {
               // If we got an authentication error the saved credential isn't valid, so delete it to ensure the user
               // gets prompted next time instead of repeatedly failing with the bad credential.
               if (auth_failed)
               {
                  if (wxGetApp().settings().deleteCtCredential())
                     log::info("Deleted saved CT credential due to authentication failure.");
                  else
                     log::warn("Attempt to delete invalid saved CT credential failed.");
               }

               wxGetApp().createNotification(
                  constants::APP_NAME_LONG,
                  ctb::format(constants::FMT_TABLE_DOWNLOAD_FAILED_TOAST, fmt::join(getTableNames(failed_tables), "\n\t")));
            });
      }

      // status bar summary message.
      wxGetApp().CallAfter(
         []
         {
            auto* wnd = wxGetApp().getMainWindow();
            if (wnd)
            {
               wnd->SetStatusText(constants::DATA_SYNC_COMPLETE);
            }
         });
   }

}   // namespace ctb::app
