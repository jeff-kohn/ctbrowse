#pragma once

#include <ctb/model/DatasetMgrAsyncCallbacks.h>
#include <ctb/tables/table_data.h>

#include <fmt/ranges.h>
#include <string>
#include <set>


namespace ctb::app
{
   namespace detail
   {
      auto getSucceededTableNames(const MultiTableResult& results)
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
                      return std::string{ getTableDescription(table_result.first) };
                   })
              | rng::to<std::set>();
      }

      auto getFailedTableNames(const MultiTableResult& results)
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
                      return std::string{ getTableDescription(table_result.first) };
                   })
              | rng::to<std::set>();
      }
   }   // namespace detail


   inline void multiTableDownloadCallback(MultiTableResult results)
   {
      auto succeeded_tables = detail::getSucceededTableNames(results);
      auto failed_tables    = detail::getFailedTableNames(results);

      if (!succeeded_tables.empty())
      {
         wxGetApp().CallAfter(
            [succeeded_tables]
            {
               wxGetApp().createNotification(
                  constants::APP_NAME_LONG,
                  ctb::format(constants::FMT_TABLE_DOWNLOAD_SUCCESSFUL_TOAST, fmt::join(succeeded_tables, "\n")));
            });
      }
      if (!failed_tables.empty())
      {
         wxGetApp().CallAfter(
            [failed_tables]
            {
               wxGetApp().createNotification(constants::APP_NAME_LONG,
                                             ctb::format(constants::FMT_TABLE_DOWNLOAD_FAILED_TOAST, fmt::join(failed_tables, "\n")));
            });
      }
   }




}   // namespace ctb::app
