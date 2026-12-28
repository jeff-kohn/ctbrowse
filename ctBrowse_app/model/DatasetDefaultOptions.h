#pragma once

#include "App.h"

#include <ctb/model/CtDatasetOptions.h>


namespace ctb::app::DatasetDefaultOptions
{

   /// @brief Retrieve a CtDatasetOptions with default options for the specified TableId, if it exists
   /// @return the requested options object, or std::nullopt if no default was found.
   [[nodiscard]] auto retrieveDefaultOptions(TableId table_id) -> std::optional<CtDatasetOptions>;


   /// @brief Apply default options to a dataset
   void applyDefaultOptions(DatasetPtr& dataset);


}   // namespace ctb::app::DatasetDefaultOptions
