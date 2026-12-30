/*********************************************************************
 * @file       layout_persistence.h
 *
 * @brief      DPI-aware replacements for wxWidgets' stock persistent
 *             window adapters, which store their data in AppSettings.
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

class wxDataViewCtrl;
class wxSplitterWindow;
class wxTopLevelWindow;

namespace ctb::app::layout
{

   /// @brief Persisted geometry of a top-level window.
   ///
   /// width/height are stored in DIPs so a window keeps the same logical size when it's restored on a monitor with a different
   /// DPI. x/y are the physical (workspace) coordinates of the window's normal (non-maximized) rect, because a mixed-DPI desktop
   /// has no single DIP coordinate space. On restore they're only used to pick the target monitor, and the window gets clamped to
   /// that monitor's work area.
   struct WindowGeometry
   {
      int  x{};
      int  y{};
      int  width{};
      int  height{};
      bool maximized{};
   };


   /// @brief Persisted layout of a wxSplitterWindow. All values are in DIPs.
   struct SplitterLayout
   {
      int sash_position{ -1 };   // -1 if the splitter wasn't split when saved
      int last_split_x{};        // last position used for a vertical split
      int last_split_y{};        // last position used for a horizontal split
   };


   /// @brief Persisted layout of a single wxDataViewCtrl column.
   struct DataViewColumnLayout
   {
      std::optional<int> width{};          // DIPs, not set if the column had no specified width
      int                position{ -1 };   // display position, -1 if unknown
      bool               hidden{};
   };


   /// @brief Persisted layout of a wxDataViewCtrl. Columns are keyed by title.
   struct DataViewLayout
   {
      std::map<std::string, DataViewColumnLayout, std::less<>> columns{};
   };


   /// @brief Register a top-level window for geometry persistence and restore its saved geometry.
   ///
   /// This is a replacement for wxPersistentRegisterAndRestore(). The window size is saved in DIPs instead of physical pixels,
   /// and on restore the window is clamped to the work area of the monitor it lands on (or the primary monitor if its saved
   /// position isn't on any connected monitor). The geometry is saved to AppSettings automatically when the window is destroyed.
   ///
   /// @param tlw  the window to persist. Its name will be set to window_name.
   /// @param window_name  unique name used as the key for the saved geometry
   /// @return true if saved geometry was found and restored, false otherwise (e.g. first run) so caller can apply a default.
   auto registerAndRestoreGeometry(wxTopLevelWindow* tlw, std::string_view window_name) -> bool;


   /// @brief Register a splitter window for sash position persistence and restore its saved layout.
   ///
   /// This is a replacement for wxPersistentRegisterAndRestore(). Sash positions are saved in DIPs instead of physical pixels.
   /// The layout is saved to AppSettings automatically when the window is destroyed.
   ///
   /// @param splitter  the splitter to persist. It should already be split, and its name will be set to window_name.
   /// @param window_name  unique name used as the key for the saved layout
   /// @return true if a saved layout was found and restored, false otherwise.
   auto registerAndRestoreSplitter(wxSplitterWindow* splitter, std::string_view window_name) -> bool;


   /// @brief Register a data view control for column layout persistence and restore its saved layout.
   ///
   /// This is a replacement for wxPersistentRegisterAndRestore(). Column widths are saved in DIPs instead of physical pixels,
   /// along with hidden state and display position (columns are matched by title). Unlike the stock wx implementation the
   /// sort column is not persisted, since sorting is handled by the dataset rather than the control.
   ///
   /// The layout is saved to AppSettings automatically when the control is destroyed. If the control's columns are going to be
   /// replaced (e.g. a different table) call wxPersistenceManager::Get().SaveAndUnregister() first, then call this again after
   /// the new columns are added.
   ///
   /// @param dataview  the control to persist. Its columns should already be added, and its name will be set to window_name.
   /// @param window_name  unique name used as the key for the saved layout
   /// @return true if a saved layout was found and restored, false otherwise.
   auto registerAndRestoreDataView(wxDataViewCtrl* dataview, std::string_view window_name) -> bool;

}   // namespace ctb::app
