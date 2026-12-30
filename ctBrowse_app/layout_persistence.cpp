/*********************************************************************
 * @file       layout_persistence.cpp
 *
 * @brief      Implementation for the DPI-aware persistent window adapters
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/

#include "layout_persistence.h"
#include "App.h"

#include <wx/dataview.h>
#include <wx/display.h>
#include <wx/persist.h>
#include <wx/persist/window.h>
#include <wx/splitter.h>
#include <wx/toplevel.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>


namespace ctb::app::layout
{
   namespace
   {
      // Keys used by wxTLWGeometry (wx/private/tlwgeom.h), which isn't a public header so we can't use its macros.
      constexpr auto TLW_KEY_X         = "x";
      constexpr auto TLW_KEY_Y         = "y";
      constexpr auto TLW_KEY_W         = "w";
      constexpr auto TLW_KEY_H         = "h";
      constexpr auto TLW_KEY_MAXIMIZED = "Maximized";

      // Persistence "kinds", only informational since we don't use the wxPersistenceManager's config-based storage.
      constexpr auto PERSIST_KIND_TLW      = "Window";
      constexpr auto PERSIST_KIND_SPLITTER = "Splitter";
      constexpr auto PERSIST_KIND_DATAVIEW = "DataView";


      /// @brief In-memory GeometryStore so we can intercept the values that wxWidgets' native geometry code saves/restores,
      ///        and convert them to/from our DIP-based WindowGeometry.
      class GeometryMap final : public wxTopLevelWindow::GeometryStore
      {
      public:
         auto SaveValue(const wxString& name, int value) -> bool override
         {
            m_values.insert_or_assign(name.utf8_string(), value);
            return true;
         }

         auto RestoreValue(const wxString& name, int* value) const -> bool override
         {
            auto val = get(name.utf8_string());
            if (!val or value == nullptr) return false;

            *value = *val;
            return true;
         }

         [[nodiscard]] auto get(std::string_view name) const -> std::optional<int>
         {
            if (auto it = m_values.find(name); it != m_values.end())
            {
               return it->second;
            }
            return std::nullopt;
         }

         void set(std::string_view name, int value)
         {
            m_values.insert_or_assign(std::string{ name }, value);
         }

      private:
         std::map<std::string, int, std::less<>> m_values{};
      };


      /// @brief Offset to convert from workspace coordinates (used by Get/SetWindowPlacement) to screen coordinates.
      ///
      /// Workspace coordinates are relative to the primary monitor's work area, so this is only non-zero if the taskbar is
      /// docked to the top or left of the primary monitor.
      auto workspaceOffset() -> wxPoint
      {
         const wxDisplay primary{};
         return primary.GetClientArea().GetTopLeft() - primary.GetGeometry().GetTopLeft();
      }


      /// @brief get the index of the display with the largest intersection with the rect, or the primary display if none.
      auto displayIndexForRect(const wxRect& screen_rect) -> unsigned int
      {
         const auto idx = wxDisplay::GetFromRect(screen_rect);
         return idx == wxNOT_FOUND ? 0U :static_cast<unsigned int>(idx);
      }


      auto displayScaleFactor(const wxDisplay& display) -> double
      {
         const auto scale = display.GetScaleFactor();
         return scale > 0.0 ? scale : 1.0;   // GetScaleFactor() returns 0 for a display that's been disconnected.
      }


      auto scaleValue(int value, double factor) -> int
      {
         return static_cast<int>(std::lround(value * factor));
      }


      /// @brief Persistent adapter for top-level windows that saves size in DIPs.
      ///
      /// We still use wxTLW::SaveGeometry/RestoreToGeometry() so we get all of wxWidgets' platform-specific handling
      /// (WINDOWPLACEMENT, Aero Snap, show state for hidden windows, etc). We just convert the values in between.
      class PersistentWindowGeometry final : public wxPersistentWindow<wxTopLevelWindow>
      {
      public:
         PersistentWindowGeometry(wxTopLevelWindow* tlw, AppSettings& settings) : wxPersistentWindow{ tlw }, m_settings{ &settings }
         {}

         auto GetKind() const -> wxString override
         {
            return PERSIST_KIND_TLW;
         }

         void Save() const override
         {
            try
            {
               GeometryMap store{};
               if (!Get()->SaveGeometry(store)) return;

               const auto x = store.get(TLW_KEY_X);
               const auto y = store.get(TLW_KEY_Y);
               const auto w = store.get(TLW_KEY_W);
               const auto h = store.get(TLW_KEY_H);
               if (!x or !y or !w or !h) return;

               // Use the scale factor of the monitor containing the normal rect. For a maximized window that's not
               // necessarily the window's current DPI.
               const auto      offset = workspaceOffset();
               const wxDisplay display{ displayIndexForRect({ *x + offset.x, *y + offset.y, *w, *h }) };
               const auto      scale = displayScaleFactor(display);

               m_settings->saveWindowGeometry(GetName().utf8_string(),
                                              WindowGeometry{ .x         = *x,
                                                              .y         = *y,
                                                              .width     = scaleValue(*w, 1.0 / scale),
                                                              .height    = scaleValue(*h, 1.0 / scale),
                                                              .maximized = store.get(TLW_KEY_MAXIMIZED).value_or(0) != 0 });
            }
            catch (...)
            {
               log::exception(packageError());
            }
         }

         auto Restore() -> bool override
         {
            try
            {
               auto geometry = m_settings->getWindowGeometry(GetName().utf8_string());
               if (!geometry or geometry->width <= 0 or geometry->height <= 0) return false;

               // Find the target monitor using screen coordinates. The size is still in DIPs at this point so the rect is
               // approximate, but it's good enough for picking a monitor.
               const auto offset = workspaceOffset();
               wxRect     rect{ geometry->x + offset.x, geometry->y + offset.y, geometry->width, geometry->height };

               const wxDisplay display{ displayIndexForRect(rect) };
               const auto      scale = displayScaleFactor(display);
               rect.width            = scaleValue(geometry->width, scale);
               rect.height           = scaleValue(geometry->height, scale);

               // Clamp to the monitor's work area so the window is fully visible. This also handles a saved position on a
               // monitor that's no longer connected, since in that case we've fallen back to the primary display.
               const auto work_area = display.GetClientArea();
               rect.width           = std::min(rect.width, work_area.width);
               rect.height          = std::min(rect.height, work_area.height);
               rect.x               = std::clamp(rect.x, work_area.x, work_area.x + work_area.width - rect.width);
               rect.y               = std::clamp(rect.y, work_area.y, work_area.y + work_area.height - rect.height);

               // Convert back to workspace coordinates for wx's geometry code. Iconized state is deliberately not restored,
               // starting the app minimized is never what anyone wants.
               GeometryMap store{};
               store.set(TLW_KEY_X, rect.x - offset.x);
               store.set(TLW_KEY_Y, rect.y - offset.y);
               store.set(TLW_KEY_W, rect.width);
               store.set(TLW_KEY_H, rect.height);
               store.set(TLW_KEY_MAXIMIZED, geometry->maximized ? 1 : 0);

               return Get()->RestoreToGeometry(store);
            }
            catch (...)
            {
               log::exception(packageError());
               return false;
            }
         }

      private:
         AppSettings* m_settings{};
      };


      /// @brief Persistent adapter for splitter windows that saves sash positions in DIPs.
      class PersistentSplitterLayout final : public wxPersistentWindow<wxSplitterWindow>
      {
      public:
         PersistentSplitterLayout(wxSplitterWindow* splitter, AppSettings& settings)
            : wxPersistentWindow{ splitter },
              m_settings{ &settings }
         {}

         auto GetKind() const -> wxString override
         {
            return PERSIST_KIND_SPLITTER;
         }

         void Save() const override
         {
            try
            {
               const auto* splitter   = Get();
               const auto  last_split = splitter->GetLastSplitPosition();

               m_settings->saveSplitterLayout(
                  GetName().utf8_string(),
                  SplitterLayout{ .sash_position = splitter->IsSplit() ? splitter->ToDIP(splitter->GetSashPosition()) : -1,
                                  .last_split_x  = splitter->ToDIP(last_split.x),
                                  .last_split_y  = splitter->ToDIP(last_split.y) });
            }
            catch (...)
            {
               log::exception(packageError());
            }
         }

         auto Restore() -> bool override
         {
            try
            {
               auto layout = m_settings->getSplitterLayout(GetName().utf8_string());
               if (!layout) return false;

               // Unlike the stock wx implementation we don't Unsplit() if the saved position is -1. Our splitters are always
               // split, and a bad saved value shouldn't permanently hide a pane.
               auto* splitter = Get();
               if (layout->sash_position >= 0)
               {
                  splitter->SetSashPosition(splitter->FromDIP(layout->sash_position));
               }
               splitter->SetLastSplitPosition({ splitter->FromDIP(layout->last_split_x), splitter->FromDIP(layout->last_split_y) });
               return true;
            }
            catch (...)
            {
               log::exception(packageError());
               return false;
            }
         }

      private:
         AppSettings* m_settings{};
      };


      /// @brief Persistent adapter for data view controls that saves column widths in DIPs.
      ///
      /// Based on the stock wxPersistentDataViewCtrl, minus sort persistence.
      class PersistentDataViewLayout final : public wxPersistentWindow<wxDataViewCtrl>
      {
      public:
         PersistentDataViewLayout(wxDataViewCtrl* dataview, AppSettings& settings)
            : wxPersistentWindow{ dataview },
              m_settings{ &settings }
         {}

         auto GetKind() const -> wxString override
         {
            return PERSIST_KIND_DATAVIEW;
         }

         void Save() const override
         {
            try
            {
               const auto*    dataview = Get();
               DataViewLayout layout{};

               for (auto col : vws::iota(0U, dataview->GetColumnCount()))
               {
                  const auto* column = dataview->GetColumn(col);

                  // Save only the specified width rather than the current one. They're usually the same, but the last
                  // column can be wider than specified since it gets expanded to fill the control.
                  DataViewColumnLayout col_layout{ .position = dataview->GetColumnPosition(column), .hidden = column->IsHidden() };
                  if (const auto width = column->WXGetSpecifiedWidth(); width > 0)
                  {
                     col_layout.width = dataview->ToDIP(width);
                  }
                  layout.columns.insert_or_assign(column->GetTitle().utf8_string(), col_layout);
               }
               m_settings->saveDataViewLayout(GetName().utf8_string(), layout);
            }
            catch (...)
            {
               log::exception(packageError());
            }
         }

         auto Restore() -> bool override
         {
            try
            {
               auto layout = m_settings->getDataViewLayout(GetName().utf8_string());
               if (!layout) return false;

               auto* dataview  = Get();
               auto  col_count = dataview->GetColumnCount();
               auto  order     = std::vector<wxDataViewColumn*>(col_count, nullptr);

               for (auto col : vws::iota(0U, col_count))
               {
                  auto* column = dataview->GetColumn(col);

                  auto it = layout->columns.find(column->GetTitle().utf8_string());
                  if (it == layout->columns.end()) continue;   // column wasn't in saved layout, leave it alone.

                  const auto& col_layout = it->second;
                  column->SetHidden(col_layout.hidden);
                  if (col_layout.width and *col_layout.width > 0)
                  {
                     column->SetWidth(dataview->FromDIP(*col_layout.width));
                  }
                  if (col_layout.position >= 0 and std::cmp_less(col_layout.position, col_count))
                  {
                     order[static_cast<size_t>(col_layout.position)] = column;
                  }
               }

               // Move columns to their saved display positions. DeleteColumn() only detaches the column, it doesn't
               // destroy it, so it can be re-inserted.
               for (auto&& [pos, column] : vws::enumerate(order))
               {
                  if (column and std::cmp_not_equal(pos, dataview->GetColumnPosition(column)))
                  {
                     dataview->DeleteColumn(column);
                     dataview->InsertColumn(static_cast<unsigned int>(pos), column);
                  }
               }
               return true;
            }
            catch (...)
            {
               log::exception(packageError());
               return false;
            }
         }

      private:
         AppSettings* m_settings{};
      };

   }   // namespace


   auto registerAndRestoreGeometry(wxTopLevelWindow* tlw, std::string_view window_name) -> bool
   {
      assert(tlw && "tlw parameter cannot be nullptr");
      if (!tlw) return false;

      tlw->SetName(wxFromSV(window_name));

      // the persistence manager takes ownership of the adapter
      auto* adapter = new PersistentWindowGeometry{ tlw, wxGetApp().settings() };   // NOLINT [cppcoreguidelines-owning-memory]
      return wxPersistenceManager::Get().RegisterAndRestore(tlw, adapter);
   }


   auto registerAndRestoreSplitter(wxSplitterWindow* splitter, std::string_view window_name) -> bool
   {
      assert(splitter && "splitter parameter cannot be nullptr");
      if (!splitter) return false;

      splitter->SetName(wxFromSV(window_name));

      // the persistence manager takes ownership of the adapter
      auto* adapter = new PersistentSplitterLayout{ splitter, wxGetApp().settings() };   // NOLINT [cppcoreguidelines-owning-memory]
      return wxPersistenceManager::Get().RegisterAndRestore(splitter, adapter);
   }


   auto registerAndRestoreDataView(wxDataViewCtrl* dataview, std::string_view window_name) -> bool
   {
      assert(dataview && "dataview parameter cannot be nullptr");
      if (!dataview) return false;

      dataview->SetName(wxFromSV(window_name));

      // the persistence manager takes ownership of the adapter
      auto* adapter = new PersistentDataViewLayout{ dataview, wxGetApp().settings() };   // NOLINT [cppcoreguidelines-owning-memory]
      return wxPersistenceManager::Get().RegisterAndRestore(dataview, adapter);
   }

}   // namespace ctb::app
