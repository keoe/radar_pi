/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  Radar Plugin
 * Authors:  David Register
 *           Dave Cowell
 *           Kees Verruijt
 *           Douwe Fokkema
 *           Sean D'Epagnier
 ***************************************************************************
 *   Copyright (C) 2010 by David S. Register              bdbcat@yahoo.com *
 *   Copyright (C) 2012-2013 by Dave Cowell                                *
 *   Copyright (C) 2012-2016 by Kees Verruijt         canboat@verruijt.net *
 *   Copyright (C) 2013-2025 by Douwe Fokkema             df@percussion.nl *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             *
 ***************************************************************************
 */

#ifndef _RADAR_CANVAS_H_
#define _RADAR_CANVAS_H_

#include "TextureFont.h"
#include <vector>
#include <wx/cursor.h>
#include "radar_pi.h"

PLUGIN_BEGIN_NAMESPACE

const double ZOOM_FACTOR_CENTER
    = .9; // On how big a part of the PPI do we draw the radar picture
const double ZOOM_FACTOR_OFFSET
    = 1.05; // On how big a part of the PPI do we draw the radar picture

class RadarCanvas : public wxGLCanvas {
public:
    RadarCanvas(radar_pi* pi, RadarInfo* ri, wxWindow* parent, wxSize size);
    virtual ~RadarCanvas();

    void Render(wxPaintEvent& evt);
    void OnMove(wxMoveEvent& evt);
    void OnSize(wxSizeEvent& evt);
    void OnMouseClickDown(wxMouseEvent& event);
    void OnMouseClickUp(wxMouseEvent& event);
    void OnMouseMotion(wxMouseEvent& event);
    void OnMouseWheel(wxMouseEvent& event);
    void OnKeyEvent(wxKeyEvent& event);
    void AcquireTargetAtMousePosition();

private:
    void SetMouseVrmEblFromPixel(int x, int y, int center_x, int center_y, int w, int h);
    void FillCursorTexture();
    void RenderTexts(const wxSize& location);
    void RenderRangeRingsAndHeading(const wxSize& center, float radius);
    void RenderCursor(
        const wxSize& clientSize, float radius, double range, double bearing);
    void RenderCursor(
        const wxSize& clientSize, float radius, const GeoPosition& cursor);
    void RenderCursor(const wxSize& clientSize, float radius);
    void RenderChartCursor(const wxSize& clientSize, float radius);
    void Render_EBL_VRM(const wxSize& clientSize, float radius);
    struct ParallelIndexLabel {
      wxString text;
      int x;
      int y;
      unsigned char red;
      unsigned char green;
      unsigned char blue;
      int width;
      int height;
      bool active;
    };

    // Screen geometry used for Parallel Index hit testing.
    struct ParallelIndexHitArea {
      int index;
      double x1;
      double y1;
      double x2;
      double y2;
      wxRect label_rect;
      double bearing;
      double offset_nm;
    };

    std::vector<ParallelIndexHitArea> m_parallel_index_hit_areas;

    wxSize m_pi_hit_size;
    int m_pi_hit_range = 0;
    int m_pi_hit_orientation = -1;
    int m_pi_hit_reference = -1;
    double m_pi_hit_zoom = 0.0;
    double m_pi_hit_shift_x = 0.0;
    double m_pi_hit_shift_y = 0.0;

    int FindParallelIndexAtPixel(const wxPoint& position);

    // Parallel Index mouse interaction state.
    bool m_pi_mouse_gesture = false;
    bool m_pi_ignore_mouse_up = false;

    // State of an ongoing Parallel Index mouse drag.
    struct ParallelIndexMouseDrag {
      bool enabled = false;
      bool moved = false;
      bool bearing_mode = false;

      int index = -1;

      wxPoint start_position;
      wxSize client_size;

      int display_range = 0;
      int orientation = -1;
      int reference = -1;

      double zoom = 0.0;
      double shift_x = 0.0;
      double shift_y = 0.0;

      double start_bearing = 0.0;
      double last_bearing = 0.0;

      double start_offset = 0.0;
      double last_offset = 0.0;

      // Offset adjustment geometry.
      double normal_x = 0.0;
      double normal_y = 0.0;
      double nm_per_pixel = 0.0;

      // Bearing adjustment geometry.
      double center_x = 0.0;
      double center_y = 0.0;

      double start_x = 0.0;
      double start_y = 0.0;

      double previous_x = 0.0;
      double previous_y = 0.0;

      double minimum_radius = 0.0;
    };

    ParallelIndexMouseDrag m_pi_mouse_drag;

    // Preserve the original cursor during PI interaction.
    wxCursor m_pi_saved_cursor;

    wxStockCursor m_pi_cursor_kind = wxCURSOR_NONE;

    bool TryBeginParallelIndexMouseSelection(wxMouseEvent& event);
    void BeginParallelIndexMouseDrag(int index, const wxPoint& position,
                                     bool bearingMode);

    void UpdateParallelIndexMouseDrag(const wxPoint& position);

    void FinishParallelIndexMouseGesture(bool cancel,
                                         bool updateDisplay = true);

    bool IsParallelIndexMouseDragValid();

    void CancelInvalidParallelIndexMouseDrag();

    void SetParallelIndexMouseCursor(wxStockCursor cursorKind);

    void UpdateParallelIndexMouseCursor();

    void OnParallelIndexMouseLeave(wxMouseEvent& event);

    void OnParallelIndexFocusLost(wxFocusEvent& event);

    void OnParallelIndexWindowShow(wxShowEvent& event);

    bool IsRadarControlAtPixel(const wxPoint& position);

    void OnMouseCaptureLost(wxMouseCaptureLostEvent& event);
    void OnMouseDoubleClick(wxMouseEvent& event);

    void RenderParallelIndex(const wxSize& clientSize, float radius,
                             std::vector<ParallelIndexLabel>& labels);

    void RenderParallelIndexLabels(
        const std::vector<ParallelIndexLabel>& labels);
    wxSize RenderControlItem(const wxSize& loc, RadarControlItem& item,
        ControlType ct, const wxString& name);
    wxSize GetScaledSize(wxSize size);
    int GetScaledSize(int size);

    wxWindow* m_parent;
    radar_pi* m_pi;
    RadarInfo* m_ri;

    wxGLContext* m_context; // Our GL context
    wxGLContext* m_zero_context;

    TextureFont m_FontNormal;
    TextureFont m_FontBig;
    TextureFont m_FontMenu;
    TextureFont m_FontMenuBold;
    wxSize m_menu_size;
    wxSize m_zoom_size;
    wxPoint m_mouse_down;
    unsigned int m_cursor_texture;

    wxLongLong m_last_mousewheel_zoom_in;
    wxLongLong m_last_mousewheel_zoom_out;

    DECLARE_EVENT_TABLE();
};

PLUGIN_END_NAMESPACE

#endif
