/*********************************************************************
* @file       CtDatasetExport.h
*
* @brief      Declaration for the class ExportOptions
*
* @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
*********************************************************************/
#pragma once

#include <ctb/ctb.h>
#include <ctb/interfaces/IDataset.h>
#include <ctb/tables/CtSchema.h>
#include <ctb/tables/table_data.h>

#include <string>
#include <filesystem>

namespace ctb::app
{

   struct CtDatasetExportOptions
   {
      static constexpr std::string_view DEFAULT_EXTENSION      = "txt";
      static constexpr std::string_view DEFAULT_EXTENSION_NAME = "Tab Separated Values";

      // which table the export options are for.
      TableId table_id{ TableId::List };

      // this is the identifier for the saved export config, and is also used as the default export filename.
      std::string collection_name{ getTableDescription(table_id) };

      // just a safe global default that prevents an empty column list
      std::set<CtProp> props_to_export{ CtProp::WineAndVintage };

      // default is just a file name, no path.
      fs::path target_path{ ctb::format("{}.{}", collection_name, DEFAULT_EXTENSION) };
   };

}   // namespace ctb::app
