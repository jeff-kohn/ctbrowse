/*********************************************************************
* @file       table_sync_helpers.h
*
* @brief      Declarations for helpers used when syncing tables from CellarTracker
*
* @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
*********************************************************************/
#pragma once

#include <ctb/model/DatasetMgrAsyncCallbacks.h>


namespace ctb::app
{
   /// @brief completion callback for multi-table downloads.
   ///
   /// Runs auto-exports for successfully downloaded tables (if enabled), then posts success/failure toast
   /// notifications to the UI thread. If any table failed authentication, the saved CT credential is deleted.
   void multiTableDownloadCallback(MultiTableResult results);

}   // namespace ctb::app
