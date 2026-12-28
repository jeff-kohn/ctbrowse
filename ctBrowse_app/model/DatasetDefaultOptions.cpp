#include "DatasetDefaultOptions.h"
#include "AppSettings.h"


namespace ctb::app::DatasetDefaultOptions
{

   namespace
   {
      auto getDefaultOptionsPath(TableId table_id)
      {
         // At the moment this is the only dependency preventing this class from being moved to the lib in
         // the future if we decide that's desirable.
         return ctb::format("{}/{}.{}", wxGetApp().settings().getDataFolder(AppFolder::Defaults), getTableDescription(table_id), "ctbc");
      }
   }   // namespace


   auto retrieveDefaultOptions(TableId table_id) -> std::optional<CtDatasetOptions>
   {
      try
      {
         auto default_path = getDefaultOptionsPath(table_id);
         if (fs::exists(default_path))
         {
            return CtDatasetOptions::loadOptionsFile(default_path);
         }
      }
      catch (...)
      {
         log::info("Saved default for Dataset '{}' could not be loaded ({}).", getTableDescription(table_id),
                   packageError().formattedMessage());
      }
      return {};
   }


   void applyDefaultOptions(DatasetPtr& dataset)
   {
      auto result = retrieveDefaultOptions(dataset->getTableId());
      if (result)
      {
         result->applyToDataset(dataset);
      }
   }


}   // namespace ctb::app::DatasetDefaultOptions
