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

#include "RadarCanvas.h"

#include "RadarInfo.h"
#include "TextureFont.h"
#include "drawutil.h"
#include <cmath>
#include "ControlsDialog.h"
#include <wx/utils.h>

PLUGIN_BEGIN_NAMESPACE

BEGIN_EVENT_TABLE(RadarCanvas, wxGLCanvas)
EVT_MOVE(RadarCanvas::OnMove)
EVT_SIZE(RadarCanvas::OnSize)
EVT_PAINT(RadarCanvas::Render)
EVT_MOUSEWHEEL(RadarCanvas::OnMouseWheel)
EVT_LEFT_DOWN(RadarCanvas::OnMouseClickDown)
EVT_MOTION(RadarCanvas::OnMouseMotion)
EVT_LEFT_UP(RadarCanvas::OnMouseClickUp)
EVT_LEFT_DCLICK(RadarCanvas::OnMouseDoubleClick)
EVT_MOUSE_CAPTURE_LOST(RadarCanvas::OnMouseCaptureLost)
EVT_LEAVE_WINDOW(RadarCanvas::OnParallelIndexMouseLeave)
EVT_KILL_FOCUS(RadarCanvas::OnParallelIndexFocusLost)
EVT_SHOW(RadarCanvas::OnParallelIndexWindowShow)
EVT_KEY_DOWN(RadarCanvas::OnKeyEvent)
EVT_KEY_UP(RadarCanvas::OnKeyEvent)
EVT_CHAR(RadarCanvas::OnKeyEvent)
END_EVENT_TABLE()

static int attribs[] = {WX_GL_RGBA, WX_GL_DOUBLEBUFFER, WX_GL_DEPTH_SIZE, 16, WX_GL_STENCIL_SIZE, 8, 0};

RadarCanvas::RadarCanvas(radar_pi *pi, RadarInfo *ri, wxWindow *parent, wxSize size)
    : wxGLCanvas(parent, wxID_ANY, attribs, wxDefaultPosition, size, wxFULL_REPAINT_ON_RESIZE | wxBG_STYLE_CUSTOM, _T("")) {
  m_parent = parent;
  m_pi = pi;
  m_ri = ri;
  m_context = new wxGLContext(this);
  m_zero_context = new wxGLContext(this);
  m_cursor_texture = 0;
  m_last_mousewheel_zoom_in = 0;
  m_last_mousewheel_zoom_out = 0;

  LOG_VERBOSE(wxT("%s create OpenGL canvas"), m_ri->m_name.c_str());
  Refresh(false);
}

RadarCanvas::~RadarCanvas() {
  // Cancel PI interaction before destroying the canvas.
  if (m_pi_mouse_gesture) {
    FinishParallelIndexMouseGesture(true, false);
  }
  LOG_VERBOSE(wxT("%s destroy OpenGL canvas"), m_ri->m_name.c_str());
  delete m_context;
  delete m_zero_context;
  if (m_cursor_texture) {
    glDeleteTextures(1, &m_cursor_texture);
    m_cursor_texture = 0;
  }
}

void RadarCanvas::OnSize(wxSizeEvent &evt) {
  // Cancel PI interaction before changing the canvas geometry.
  if (m_pi_mouse_gesture) {
    FinishParallelIndexMouseGesture(true);
  }
  wxSize parentSize = m_parent->GetSize();
  LOG_DIALOG(wxT("%s resize OpenGL canvas to %d, %d"), m_ri->m_name.c_str(), parentSize.x, parentSize.y);
  Refresh(false);
  if (GetSize() != parentSize) {
    SetSize(parentSize);
  }
}

void RadarCanvas::OnMove(wxMoveEvent &evt) {
  wxPoint pos = m_parent->GetPosition();
  LOG_DIALOG(wxT("%s move OpenGL canvas to %d, %d"), m_ri->m_name.c_str(), pos.x, pos.y);
}

wxSize RadarCanvas::GetScaledSize(wxSize size) {
#if defined(__WXGTK3__) || defined(__WXMAC__)
  return size * GetContentScaleFactor();
#else
  return size;
#endif
}

int RadarCanvas::GetScaledSize(int size) {
#if defined(__WXGTK3__) || defined(__WXMAC__)
  return size * GetContentScaleFactor();
#else
  return size;
#endif
}

void RadarCanvas::RenderTexts(const wxSize &loc) {
  int x, y;
  int menu_x;
  wxString s;
  RadarState state = (RadarState)m_ri->m_state.GetValue();
  double brightness = m_ri->GetBrightness();

#define MENU_ROUNDING 4
#define MENU_BORDER 8
#define MENU_EXTRA_WIDTH 32

  // Draw Menu in the top right

  s = _("Menu");
  if (m_pi->m_settings.dock_radar[m_ri->m_radar]) {
    s = _("Menu ") + m_ri->m_name;
  }
  m_FontMenu.GetTextExtent(s, &x, &y);
  menu_x = x;

  // Calculate the size of the rounded rect, this is also where you can 'click'...
  m_menu_size.x = x + 2 * (MENU_BORDER + MENU_EXTRA_WIDTH);
  m_menu_size.y = y + 2 * (MENU_BORDER);

  if (state != RADAR_OFF) {
    glColor4ub(40 * brightness, 40 * brightness, 100 * brightness, 128);

    DrawRoundRect(loc.GetWidth() - m_menu_size.x, 0, m_menu_size.x, m_menu_size.y, 4);

    glColor4ub(100 * brightness, 255 * brightness, 255 * brightness, 255);
    // The Menu text is slightly inside the rect
    m_FontMenu.RenderString(s, loc.GetWidth() - m_menu_size.x + MENU_BORDER + MENU_EXTRA_WIDTH, MENU_BORDER);

    // Draw - + in mid bottom

    s = wxT("  -   + ");
    m_FontMenuBold.GetTextExtent(s, &x, &y);

    // Calculate the size of the rounded rect, this is also where you can 'click'...
    m_zoom_size.x = x + 2 * (MENU_BORDER);
    m_zoom_size.y = y + 2 * (MENU_BORDER);

    glColor4ub(80 * brightness, 80 * brightness, 80 * brightness, 128);

    DrawRoundRect(loc.GetWidth() / 2 - m_zoom_size.x / 2, loc.GetHeight() - m_zoom_size.y + MENU_ROUNDING, m_zoom_size.x,
                  m_zoom_size.y, MENU_ROUNDING);

    glColor4ub(200 * brightness, 200 * brightness, 200 * brightness, 255);
    // The -+ text is slightly inside the rect
    m_FontMenuBold.RenderString(s, loc.GetWidth() / 2 - m_zoom_size.x / 2 + MENU_BORDER,
                                loc.GetHeight() - m_zoom_size.y + MENU_BORDER);
  }

  glColor4ub(200 * brightness, 255 * brightness, 200 * brightness, 255);
  s = m_ri->GetCanvasTextTopLeft();
  m_FontBig.RenderString(s, 0, 0);

  s = m_ri->GetCanvasTextBottomLeft();
  if (s.length()) {
    m_FontBig.GetTextExtent(s, &x, &y);
    m_FontBig.RenderString(s, 0, loc.GetHeight() - y);
  }

  s = m_ri->GetCanvasTextCenter();
  if (s.length()) {
    m_FontBig.GetTextExtent(s, &x, &y);
    m_FontBig.RenderString(s, (loc.GetWidth() - x) / 2, (loc.GetHeight() - y) / 2);
  }

  if (state != RADAR_OFF) {
    wxSize i;
    i.x = loc.GetWidth() - 5 - menu_x / 2;
    i.y = loc.GetHeight() - 5;

    i = RenderControlItem(i, m_ri->m_rain, CT_RAIN, _("Rain"));
    i.y -= 5;
    i = RenderControlItem(i, m_ri->m_sea, CT_SEA, _("Sea"));
    i.y -= 5;
    i = RenderControlItem(i, m_ri->m_gain, CT_GAIN, _("Gain"));
  }
}

/*
 * Receives bottom mid part of canvas to draw, returns back top mid
 */
wxSize RadarCanvas::RenderControlItem(const wxSize &loc, RadarControlItem &item, ControlType ct, const wxString &name) {
  if (!m_ri->m_control_dialog || m_ri->m_control_dialog->m_ctrl[ct].type == CT_NONE) {
    return loc;
  }

  ControlInfo ci = m_ri->m_control_dialog->m_ctrl[ct];
  int tx, ty;
  int state = item.GetState();
  int value = item.GetValue();
  wxString label;
  double brightness = m_ri->GetBrightness();

  switch (item.GetState()) {
    case RCS_OFF:
      glColor4ub(100 * brightness, 100 * brightness, 100 * brightness, 255);  // Grey
      label << _("Off");
      value = -1;
      break;

    case RCS_MANUAL:
      glColor4ub(255 * brightness, 100 * brightness, 100 * brightness, 255);  // Reddish
      label.Printf(wxT("%d"), value);
      break;

    default:
      glColor4ub(200 * brightness, 255 * brightness, 200 * brightness, 255);  // Greenish
      if (ci.autoNames && state > RCS_MANUAL && state <= RCS_MANUAL + ci.autoValues) {
        label
            << ci.autoNames[state - RCS_AUTO_1];  // A little shorter than in the control, but here we have colour to indicate Auto.
      } else {
        label << _("Auto");
      }
      if (!m_ri->m_showManualValueInAuto) {
        value = -1;
      }
      break;
  }

  m_FontNormal.GetTextExtent(label, &tx, &ty);
  wxSize where = loc;
  where.y -= ty;
  m_FontNormal.RenderString(label, loc.GetWidth() - tx / 2, where.y);

  m_FontNormal.GetTextExtent(name, &tx, &ty);
  where.y -= ty;
  m_FontNormal.RenderString(name, loc.GetWidth() - tx / 2, where.y);

  // Draw a semi circle, 270 degrees when 100%
  if (value > 0) {
    glLineWidth(2.0);
    DrawArc(where.x, where.y + ty, ty + 3, (float)deg2rad(-225), (float)deg2rad(value * 270. / ci.maxValue), value / 2);
  }
  return where;
}

void RadarCanvas::RenderRangeRingsAndHeading(const wxSize &clientSize, float r) {
  // Max range ringe
  // Size of rendered string in pixels
  glPushMatrix();
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  double heading = 180.;
  if (m_pi->GetHeadingSource() != HEADING_NONE) {
    switch (m_ri->GetOrientation()) {
      case ORIENTATION_HEAD_UP:
        heading += 0.;
        m_ri->m_predictor = 0.;  // predictor in the direction of the line on the radar window
        break;
      case ORIENTATION_STABILIZED_UP:
        heading += m_ri->m_course;
        m_ri->m_predictor = m_pi->GetHeadingTrue() - m_ri->m_course;
        break;
      case ORIENTATION_NORTH_UP:
        m_ri->m_predictor = m_pi->GetHeadingTrue();
        break;
      case ORIENTATION_COG_UP:
        heading += m_pi->GetCOG();
        m_ri->m_predictor = m_pi->GetHeadingTrue() - heading - 180.;
        break;
    }
  } else {
    m_ri->m_predictor = 0.;
  }

  glTranslated(m_ri->m_off_center.x + m_ri->m_drag.x, m_ri->m_off_center.y + m_ri->m_drag.y, 0.);
  glColor3ub(0, 126, 29);  // same color as HDS
  glLineWidth(1.0);

  int meters = m_ri->m_range.GetValue();
  int rings = 1;

  if (meters > 0) {
    // Instead of computing various modulo we just check which ranges
    // result in a non-empty range string.
    // We try 3/4th, 2/3rd, 1/2, falling back to 1 ring = no subrings

    for (rings = 4; rings > 1; rings--) {
      wxString s = m_ri->GetDisplayRangeStr(meters * (rings - 1) / rings, false);
      if (s.length() > 0) {
        break;
      }
    }
  }

  float x = sinf((float)(0.25 * PI)) * r / (double)rings;
  float y = cosf((float)(0.25 * PI)) * r / (double)rings;
  float x1 = 0;
  float y1 = 0;
  if (m_ri->m_off_center.y > 10) {
    y = -y;    // position text opposite the direction of off-center
    y1 = -16;  // additional offset to position text outside the ring
  }
  if (m_ri->m_off_center.x > 10) {
    x = -x;
    x1 = -16;  // additional offset to position text outside the ring
  }
  // Position of the range texts
  float center_x = clientSize.GetWidth() / 2.0;
  float center_y = clientSize.GetHeight() / 2.0;
  int px;
  int py;

  for (int i = 1; i <= rings; i++) {
    DrawArc(center_x, center_y, r * i / (double)rings, 0.0, 2.0 * (float)PI, 360);
    if (meters != 0) {
      wxString s = m_ri->GetDisplayRangeStr(meters * i / rings, false);
      if (s.length() > 0) {
        m_FontNormal.RenderString(s, center_x + x1 + x * i, center_y + y1 + y * i);
      }
    }
  }

  // if (m_pi->GetHeadingSource() != HEADING_NONE) {

  x = sinf((float)deg2rad(m_ri->m_predictor));
  y = -cosf((float)deg2rad(m_ri->m_predictor));
  glLineWidth(1.0);

  glBegin(GL_LINES);
  glVertex2f(center_x, center_y);
  glVertex2f(center_x + x * r * 2, center_y + y * r * 2);

  for (int i = 0; i < 360; i += 10) {
    x = -sinf(deg2rad(i - heading)) * (r * 1.00);
    y = cosf(deg2rad(i - heading)) * (r * 1.00);

    // draw a little 'tick' outward from the outermost range circle (which is already drawn)
    glVertex2f(center_x + x, center_y + y);
    glVertex2f(center_x + x * 1.02, center_y + y * 1.02);
  }
  glEnd();
  for (int i = 0; i < 360; i += 30) {
    x = -sinf(deg2rad(i - heading)) * (r * 1.00 - 1);
    y = cosf(deg2rad(i - heading)) * (r * 1.00 - 1);

    wxString s;
    if (i % 90 == 0 && (m_pi->GetHeadingSource() != HEADING_NONE)) {
      static char nesw[4] = {'N', 'E', 'S', 'W'};
      s = wxString::Format(wxT("%c"), nesw[i / 90]);
    } else {
      s = wxString::Format(wxT("%u"), i);
    }

    m_FontNormal.GetTextExtent(s, &px, &py);
    if (x > 0) {
      x -= px;
    }
    if (y > 0) {
      y -= py;
    }
    m_FontNormal.RenderString(s, center_x + x, center_y + y);
  }
  //}

  glPopAttrib();
  glPopMatrix();
}

void RadarCanvas::FillCursorTexture() {
#define CURSOR_WIDTH 16
#define CURSOR_HEIGHT 16

  // clang-format off
  const static char *cursor[CURSOR_HEIGHT] = {
    "................",
    "......*****.....",
    "......*---*.....",
    "......*---*.....",
    "......*---*.....",
    "..*****---*****.",
    "..*-----------*.",
    "..*-----------*.",
    "..*-----------*.",
    "..*****---*****.",
    "......*---*.....",
    "......*---*.....",
    "......*---*.....",
    "......*****.....",
    "................",
    "................",
  };
  // clang-format on

  GLubyte cursorTexture[CURSOR_HEIGHT][CURSOR_WIDTH][4];
  GLubyte *loc;
  int s, t;

  /* Setup RGB image for the texture. */
  loc = (GLubyte *)cursorTexture;
  for (t = 0; t < CURSOR_HEIGHT; t++) {
    for (s = 0; s < CURSOR_WIDTH; s++) {
      switch (cursor[t][s]) {
        case '*': /* White */
          loc[0] = 0xff;
          loc[1] = 0xff;
          loc[2] = 0xff;
          loc[3] = 0xff;
          break;
        case '-': /* black */
          loc[0] = 0x00;
          loc[1] = 0x00;
          loc[2] = 0x00;
          loc[3] = 0xff;
          break;
        default: /* transparent */
          loc[0] = 0x00;
          loc[1] = 0x00;
          loc[2] = 0x00;
          loc[3] = 0x00;
      }
      loc += 4;
    }
  }

  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, cursorTexture);
}

void RadarCanvas::RenderCursor(const wxSize &clientSize, float radius) {
  glColor3f(1.0f, 1.0f, 1.0f);

  if (!isnan(m_ri->m_mouse_vrm)) {
    RenderCursor(clientSize, radius, m_ri->m_mouse_vrm * 1852., m_ri->m_mouse_ebl[m_ri->GetOrientation()]);
  } else {
    RenderCursor(clientSize, radius, m_ri->m_mouse_pos);
  }
}

void RadarCanvas::RenderChartCursor(const wxSize &clientSize, float radius) {
  glColor3f(0.0f, 1.0f, 1.0f);

  RenderCursor(clientSize, radius, m_pi->m_cursor_pos);
}

void RadarCanvas::RenderCursor(const wxSize &clientSize, float radius, const GeoPosition &cursor) {
  float distance;
  float bearing;
  GeoPosition pos;

  if (isnan(cursor.lat) || isnan(cursor.lon) || !m_ri->GetRadarPosition(&pos)) {
    return;
  }
  // Can't compute this upfront, ownship may move...
  distance = local_distance(pos, cursor) * 1852.;
  bearing = local_bearing(pos, cursor);
  if (m_ri->GetOrientation() != ORIENTATION_NORTH_UP) {
    bearing -= m_pi->GetHeadingTrue();
  }
  RenderCursor(clientSize, radius, distance, bearing);
}

void RadarCanvas::RenderCursor(const wxSize &clientSize, float radius, double distance, double bearing) {
  int display_range = m_ri->GetDisplayRange();
  double range = distance * radius / display_range;

#define CURSOR_SCALE 1

  double center_x = clientSize.GetWidth() / 2.0;
  double center_y = clientSize.GetHeight() / 2.0;
  double angle = deg2rad(bearing);
  double x = center_x + sin(angle) * range - CURSOR_WIDTH * CURSOR_SCALE / 2;
  double y = center_y - cos(angle) * range - CURSOR_WIDTH * CURSOR_SCALE / 2;

  if (!m_cursor_texture) {
    glGenTextures(1, &m_cursor_texture);
    glBindTexture(GL_TEXTURE_2D, m_cursor_texture);
    FillCursorTexture();
    LOG_DIALOG(wxT("generated cursor texture # %u"), m_cursor_texture);
  }

  // Drawing in existing color
  glBindTexture(GL_TEXTURE_2D, m_cursor_texture);
  glBegin(GL_QUADS);
  glTexCoord2i(0, 0);
  glVertex2i(x, y);
  glTexCoord2i(1, 0);
  glVertex2i(x + CURSOR_SCALE * CURSOR_WIDTH, y);
  glTexCoord2i(1, 1);
  glVertex2i(x + CURSOR_SCALE * CURSOR_WIDTH, y + CURSOR_SCALE * CURSOR_HEIGHT);
  glTexCoord2i(0, 1);
  glVertex2i(x, y + CURSOR_SCALE * CURSOR_HEIGHT);
  glEnd();
}

void RadarCanvas::Render_EBL_VRM(const wxSize &clientSize, float radius) {
  static const uint8_t rgb[BEARING_LINES][3] = {{22, 129, 154}, {45, 255, 254}};

  float center_x = clientSize.GetWidth() / 2.0;
  float center_y = clientSize.GetHeight() / 2.0;
  int display_range = m_ri->GetDisplayRange();
  int orientation = m_ri->GetOrientation();

  glPushMatrix();
  glTranslated(m_ri->m_off_center.x + m_ri->m_drag.x, m_ri->m_off_center.y + m_ri->m_drag.y, 0.);

  for (int b = 0; b < BEARING_LINES; b++) {
    float x, y;
    glColor3ubv(rgb[b]);
    glLineWidth(1.0);
    if (!isnan(m_ri->m_vrm[b])) {
      float scale = m_ri->m_vrm[b] * 1852.0 * radius / display_range;
      if (!isnan(m_ri->m_ebl[orientation][b])) {
        float angle = (float)deg2rad(m_ri->m_ebl[orientation][b]);
        x = center_x + sinf(angle) * radius * 2.;
        y = center_y - cosf(angle) * radius * 2.;
        glBegin(GL_LINES);
        glVertex2f(center_x, center_y);
        glVertex2f(x, y);
        glEnd();
      }
      DrawArc(center_x, center_y, scale, 0.f, 2.f * (float)PI, 360);
    }
  }
  glPopMatrix();
}

void RadarCanvas::RenderParallelIndex(const wxSize &clientSize, float radius, std::vector<ParallelIndexLabel> &labels) {
  labels.clear();
  if (!m_ri) {
    return;
  }

  if (m_ri->m_state.GetValue() != RADAR_TRANSMIT) {
    return;
  }

  const int display_range = m_ri->GetDisplayRange();

  if (display_range <= 0 || !std::isfinite(radius) || radius <= 0.0f) {
    return;
  }

  // Store the display geometry used for hit testing.
  m_pi_hit_size = clientSize;
  m_pi_hit_range = display_range;
  m_pi_hit_orientation = m_ri->GetOrientation();
  m_pi_hit_reference = static_cast<int>(m_ri->m_parallel_index_reference);

  m_pi_hit_zoom = m_ri->m_panel_zoom;

  m_pi_hit_shift_x = m_ri->m_off_center.x + m_ri->m_drag.x;

  m_pi_hit_shift_y = m_ri->m_off_center.y + m_ri->m_drag.y;

  // Calculate the radar centre before applying Off Center.
  const double center_x = clientSize.GetWidth() / 2.0;
  const double center_y = clientSize.GetHeight() / 2.0;

  // Determine the currently selected PI line.
  const int active_index = m_ri->GetActiveParallelIndex();

  // Render each parallel index line independently.
  for (int index = 0; index < RadarInfo::PI_LINE_COUNT; index++) {
    const auto &line = m_ri->m_parallel_index_lines[index];

    // Skip hidden lines.
    if (!line.visible) {
      continue;
    }

    // Calculate the bearing for the current radar orientation.
    double bearing_degrees = 0.0;

    if (!m_ri->GetParallelIndexDisplayBearing(index, bearing_degrees)) {
      continue;
    }

    // Convert the signed offset from nautical miles to pixels.
    const double offset_pixels = line.offset_nm * 1852.0 * radius / display_range;

    // Skip lines outside the displayed radar range.
    if (!std::isfinite(offset_pixels) || std::abs(offset_pixels) >= radius) {
      continue;
    }

    // Convert the line bearing to radians.
    const double angle = deg2rad(bearing_degrees);

    // Unit vector along the PI line.
    const double direction_x = std::sin(angle);
    const double direction_y = -std::cos(angle);

    // Unit vector perpendicular to the right of the PI line.
    const double normal_x = std::cos(angle);
    const double normal_y = std::sin(angle);

    // Calculate the midpoint of the PI line.
    const double midpoint_x = center_x + offset_pixels * normal_x;

    const double midpoint_y = center_y + offset_pixels * normal_y;

    // Calculate half the length of the visible line.
    const double half_length = std::sqrt(static_cast<double>(radius) * radius - offset_pixels * offset_pixels);

    // Determine the colour used for both the PI line and its label.
    const bool all_white = m_ri->GetParallelIndexAllWhite();

    const unsigned char red = all_white ? 255 : line.red;
    const unsigned char green = all_white ? 255 : line.green;
    const unsigned char blue = all_white ? 255 : line.blue;

    // An empty rectangle indicates that no label was rendered.
    wxRect hit_label;

    // The initial endpoints describe the entire PI line.
    double start_distance = -half_length;
    double end_distance = half_length;

    // Measure the label using the existing radar font.
    const wxString label = wxString::Format(wxT("%d"), index + 1);

    int label_width = 0;
    int label_height = 0;

    m_FontNormal.GetTextExtent(label, &label_width, &label_height);

    // Calculate the space required around the label.
    const double margin = GetScaledSize(4);
    const double minimum_line_length = GetScaledSize(6);

    const double half_label_width = label_width / 2.0;
    const double half_label_height = label_height / 2.0;

    const double label_clearance = std::sqrt(half_label_width * half_label_width + half_label_height * half_label_height) + margin;

    // Include the Off Center transformation when calculating
    // the label position in screen coordinates.
    const double shift_x = m_ri->m_off_center.x + m_ri->m_drag.x;

    const double shift_y = m_ri->m_off_center.y + m_ri->m_drag.y;

    const double screen_midpoint_x = midpoint_x + shift_x;
    const double screen_midpoint_y = midpoint_y + shift_y;

    // Keep the entire label inside the radar circle.
    const double safe_radius = radius - label_clearance;

    // Only create a label when there is sufficient space.
    if (label_width > 0 && label_height > 0 && safe_radius > std::abs(offset_pixels) && std::isfinite(screen_midpoint_x) &&
        std::isfinite(screen_midpoint_y)) {
      const double safe_half_length = std::sqrt(safe_radius * safe_radius - offset_pixels * offset_pixels);

      double label_min_distance = -safe_half_length;
      double label_max_distance = safe_half_length;

      // Clip the possible label positions to one screen axis.
      auto clipLabelAxis = [&](double midpoint, double direction, double lower_limit, double upper_limit) -> bool {
        if (lower_limit > upper_limit) {
          return false;
        }

        // The line may be parallel to this screen boundary.
        if (std::abs(direction) < 1e-9) {
          return midpoint >= lower_limit && midpoint <= upper_limit;
        }

        const double position1 = (lower_limit - midpoint) / direction;

        const double position2 = (upper_limit - midpoint) / direction;

        label_min_distance = std::fmax(label_min_distance, std::fmin(position1, position2));

        label_max_distance = std::fmin(label_max_distance, std::fmax(position1, position2));

        return label_min_distance <= label_max_distance;
      };

      // Keep the entire label inside the visible radar window.
      const bool fits_horizontally = clipLabelAxis(screen_midpoint_x, direction_x, half_label_width + margin,
                                                   clientSize.GetWidth() - half_label_width - margin);

      const bool fits_vertically = fits_horizontally && clipLabelAxis(screen_midpoint_y, direction_y, half_label_height + margin,
                                                                      clientSize.GetHeight() - half_label_height - margin);

      if (fits_vertically && label_max_distance - label_min_distance > label_clearance + minimum_line_length) {
        // Screen Y increases downwards.
        // For a horizontal line, select the right endpoint.
        const bool use_end = direction_y > 1e-9 || (std::abs(direction_y) <= 1e-9 && direction_x > 0.0);

        const double label_distance = use_end ? label_max_distance : label_min_distance;

        // Calculate the top-left corner of the horizontal label.
        const int label_x = static_cast<int>(std::lround(screen_midpoint_x + label_distance * direction_x - half_label_width));

        const int label_y = static_cast<int>(std::lround(screen_midpoint_y + label_distance * direction_y - half_label_height));

        // Store the label for rendering in the text layer.
        labels.push_back({label, label_x, label_y, red, green, blue, label_width, label_height, index == active_index});

        // Save the label rectangle for mouse hit testing.
        hit_label = wxRect(label_x, label_y, label_width, label_height);

        // Leave a small gap between the line and its label.
        if (use_end) {
          end_distance = label_distance - label_clearance;
        } else {
          start_distance = label_distance + label_clearance;
        }
      }
    }

    // Calculate the displayed endpoints of the PI line.
    const double x1 = midpoint_x + start_distance * direction_x;
    const double y1 = midpoint_y + start_distance * direction_y;

    const double x2 = midpoint_x + end_distance * direction_x;
    const double y2 = midpoint_y + end_distance * direction_y;

    // Save the rendered line in screen coordinates.
    // The stored endpoints include the Off Center transformation.
    m_parallel_index_hit_areas.push_back(
        {index, x1 + shift_x, y1 + shift_y, x2 + shift_x, y2 + shift_y, hit_label, line.bearing, line.offset_nm});

    // Preserve the existing OpenGL state.
    glPushAttrib(GL_CURRENT_BIT | GL_LINE_BIT | GL_ENABLE_BIT);

    glPushMatrix();

    // Apply the same Off Center transformation as EBL/VRM.
    glTranslated(m_ri->m_off_center.x + m_ri->m_drag.x, m_ri->m_off_center.y + m_ri->m_drag.y, 0.0);

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LINE_STIPPLE);

    // Apply the same colour as the corresponding PI label.
    glColor3ub(red, green, blue);

    glLineWidth(1.0f);

    glBegin(GL_LINES);
    glVertex2d(x1, y1);
    glVertex2d(x2, y2);
    glEnd();

    // Restore the original OpenGL state.
    glPopMatrix();
    glPopAttrib();
  }
}

int RadarCanvas::FindParallelIndexAtPixel(const wxPoint &position) {
  // Only test a visible and operational radar canvas.
  if (!m_ri || !m_pi || !IsShown() || !m_pi->IsInitialized() || !m_pi->IsOpenGLEnabled()) {
    return -1;
  }

  if (m_ri->m_state.GetValue() != RADAR_TRANSMIT || m_parallel_index_hit_areas.empty()) {
    return -1;
  }

  const wxSize logical_size = GetClientSize();
  const wxSize client_size = GetScaledSize(logical_size);

  // Reject geometry from a previous display configuration.
  if (client_size != m_pi_hit_size || m_ri->GetDisplayRange() != m_pi_hit_range || m_ri->GetOrientation() != m_pi_hit_orientation ||
      static_cast<int>(m_ri->m_parallel_index_reference) != m_pi_hit_reference || m_ri->m_panel_zoom != m_pi_hit_zoom ||
      m_ri->m_off_center.x + m_ri->m_drag.x != m_pi_hit_shift_x || m_ri->m_off_center.y + m_ri->m_drag.y != m_pi_hit_shift_y) {
    return -1;
  }

  // Reject mouse positions outside the radar canvas.
  if (position.x < 0 || position.x >= logical_size.GetWidth() || position.y < 0 || position.y >= logical_size.GetHeight()) {
    return -1;
  }

  // Convert the mouse position to OpenGL screen coordinates.
  const double mouse_x = GetScaledSize(position.x);
  const double mouse_y = GetScaledSize(position.y);

  const double tolerance = GetScaledSize(6);
  const double tolerance_squared = tolerance * tolerance;

  int best_index = -1;
  double best_distance_squared = tolerance_squared + 1.0;

  const int active_index = m_ri->GetActiveParallelIndex();

  // Find the closest rendered PI line or label.
  for (const auto &hit : m_parallel_index_hit_areas) {
    const int index = hit.index;

    if (index < 0 || index >= RadarInfo::PI_LINE_COUNT) {
      continue;
    }

    const auto &line = m_ri->m_parallel_index_lines[index];

    // Reject hidden or modified lines.
    if (!line.visible || line.bearing != hit.bearing || line.offset_nm != hit.offset_nm) {
      continue;
    }

    // Reject lines whose bearing can no longer be displayed.
    double display_bearing = 0.0;

    if (!m_ri->GetParallelIndexDisplayBearing(index, display_bearing)) {
      continue;
    }

    double distance_squared = tolerance_squared + 1.0;

    // Calculate the distance to the visible line segment.
    const double dx = hit.x2 - hit.x1;
    const double dy = hit.y2 - hit.y1;

    if (std::isfinite(hit.x1) && std::isfinite(hit.y1) && std::isfinite(hit.x2) && std::isfinite(hit.y2)) {
      // Clip the line segment to the radar canvas.
      double t_min = 0.0;
      double t_max = 1.0;

      auto clipAxis = [&](double start, double direction, double lower, double upper) -> bool {
        if (std::abs(direction) < 1e-9) {
          return start >= lower && start <= upper;
        }

        const double t1 = (lower - start) / direction;
        const double t2 = (upper - start) / direction;

        t_min = std::fmax(t_min, std::fmin(t1, t2));
        t_max = std::fmin(t_max, std::fmax(t1, t2));

        return t_min <= t_max;
      };

      if (clipAxis(hit.x1, dx, 0.0, client_size.GetWidth()) && clipAxis(hit.y1, dy, 0.0, client_size.GetHeight())) {
        const double ax = hit.x1 + t_min * dx;
        const double ay = hit.y1 + t_min * dy;

        const double bx = hit.x1 + t_max * dx;
        const double by = hit.y1 + t_max * dy;

        const double vx = bx - ax;
        const double vy = by - ay;

        const double length_squared = vx * vx + vy * vy;

        if (length_squared > 1e-9) {
          // Find the closest point on the visible segment.
          const double projection = ((mouse_x - ax) * vx + (mouse_y - ay) * vy) / length_squared;

          const double t = std::fmax(0.0, std::fmin(1.0, projection));

          const double closest_x = ax + t * vx;
          const double closest_y = ay + t * vy;

          const double distance_x = mouse_x - closest_x;
          const double distance_y = mouse_y - closest_y;

          distance_squared = distance_x * distance_x + distance_y * distance_y;
        }
      }
    }

    // Also allow selection using the PI label.
    if (!hit.label_rect.IsEmpty()) {
      const double label_dx = std::fmax(0.0, std::fmax(hit.label_rect.GetLeft() - mouse_x, mouse_x - hit.label_rect.GetRight()));

      const double label_dy = std::fmax(0.0, std::fmax(hit.label_rect.GetTop() - mouse_y, mouse_y - hit.label_rect.GetBottom()));

      const double label_distance_squared = label_dx * label_dx + label_dy * label_dy;

      distance_squared = std::fmin(distance_squared, label_distance_squared);
    }

    if (distance_squared > tolerance_squared) {
      continue;
    }

    // Prefer the active PI line when distances are equal.
    const bool equal_distance = std::abs(distance_squared - best_distance_squared) < 1e-6;

    if (best_index < 0 || distance_squared < best_distance_squared - 1e-6 || (equal_distance && index == active_index)) {
      best_index = index;
      best_distance_squared = distance_squared;
    }
  }

  return best_index;
}

void RadarCanvas::RenderParallelIndexLabels(const std::vector<ParallelIndexLabel> &labels) {
  if (labels.empty()) {
    return;
  }

  // Preserve the OpenGL state used by the other radar layers.
  glPushAttrib(GL_CURRENT_BIT | GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_TEXTURE_BIT | GL_DEPTH_BUFFER_BIT | GL_LINE_BIT);

  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();

  // Label coordinates already include the Off Center translation.
  glLoadIdentity();

  // Render the labels above the radar returns.
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_LIGHTING);
  glDisable(GL_ALPHA_TEST);

  glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

  // Render all PI labels.
  for (const auto &label : labels) {
    glColor3ub(label.red, label.green, label.blue);

    m_FontNormal.RenderString(label.text, label.x, label.y);
  }

  // Render the active PI marker above the labels.
  for (const auto &label : labels) {
    if (!label.active) {
      continue;
    }

    // Use the existing label margin for the marker.
    const double padding = GetScaledSize(1);

    const double left = label.x - padding;
    const double top = label.y - padding;

    const double right = label.x + label.width + GetScaledSize(3);
    const double bottom = label.y + label.height + padding;

    // Draw an untextured rectangle using the PI colour.
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LINE_STIPPLE);

    glColor3ub(label.red, label.green, label.blue);
    glLineWidth(1.0f);

    glBegin(GL_LINE_LOOP);

    glVertex2d(left, top);
    glVertex2d(right, top);
    glVertex2d(right, bottom);
    glVertex2d(left, bottom);

    glEnd();
  }

  // Restore the original OpenGL state.
  glPopMatrix();
  glPopAttrib();
}

static void ResetGLViewPort(const wxSize &size) {
  glViewport(0, 0, size.GetWidth(), size.GetHeight());
  glMatrixMode(GL_PROJECTION);  // Next two operations on the project matrix stack
  glLoadIdentity();             // Reset projection matrix stack
  glOrtho(0, size.GetWidth(), size.GetHeight(), 0, -1, 1);
  glMatrixMode(GL_MODELVIEW);  // Reset matrick stack target back to GL_MODELVIEW
}

void RadarCanvas::Render(wxPaintEvent &evt) {
  // Cancel an invalid PI drag even when the mouse is stationary.
  CancelInvalidParallelIndexMouseDrag();
  // Invalidate the previous Parallel Index screen geometry.
  m_parallel_index_hit_areas.clear();

  if (!IsShown() || !m_pi->IsInitialized()) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }

  const wxSize clientSize = GetScaledSize(GetClientSize());
  wxPaintDC(this);  // only to be used in paint events. use wxClientDC to paint
                    // outside the paint event

  if (!m_pi->IsOpenGLEnabled()) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }
  LOG_VERBOSE(wxT("%s render OpenGL canvas %d by %d "), m_ri->m_name.c_str(), clientSize.GetWidth(), clientSize.GetHeight());
  double look_forward_dist = (double)wxMax(clientSize.GetWidth(), clientSize.GetHeight()) * ZOOM_FACTOR_OFFSET / 4.;

  if (m_ri->m_view_center.GetValue() == CENTER_VIEW) {
    m_ri->m_panel_zoom = ZOOM_FACTOR_CENTER;  // if off center with the button, fixed zoom
  }
  if (m_ri->m_view_center.GetValue() > CENTER_VIEW) {
    m_ri->m_panel_zoom = ZOOM_FACTOR_OFFSET;  // if off center with the button, fixed zoom
  }
  float radar_radius = (float)wxMax(clientSize.GetWidth(), clientSize.GetHeight()) * (float)m_ri->m_panel_zoom / 2.0;

  m_ri->m_radar_radius = radar_radius;

  SetCurrent(*m_context);

  glPushMatrix();
  glPushAttrib(GL_ALL_ATTRIB_BITS);

  wxFont font = GetOCPNGUIScaledFont_PlugIn(_T("StatusBar"));
  font.SetPointSize(GetScaledSize(font.GetPointSize()));
  m_FontNormal.Build(font);

  font = GetOCPNGUIScaledFont_PlugIn(_T("Dialog"));
  font.SetPointSize(GetScaledSize(font.GetPointSize() + 2));
  font.SetWeight(wxFONTWEIGHT_NORMAL);
  m_FontMenu.Build(font);
  font.SetWeight(wxFONTWEIGHT_BOLD);
  m_FontBig.Build(font);
  font.SetPointSize(font.GetPointSize() * 2);  // Zoom text is really big
  m_FontMenuBold.Build(font);

  wxColour bg = M_SETTINGS.ppi_background_colour;
  double brightness = m_ri->GetBrightness();
  glClearColor(bg.Red() / 256.0 * brightness, bg.Green() / 256.0 * brightness, bg.Blue() / 256.0 * brightness, bg.Alpha() / 256.0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);  // Clear the canvas
  glEnable(GL_TEXTURE_2D);                             // Enable textures
  glEnable(GL_COLOR_MATERIAL);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  switch (m_ri->m_view_center.GetValue()) {
    case 0:
      break;

    case 1:  // center view
      m_ri->m_off_center.x = 0;
      m_ri->m_off_center.y = 0;
      break;

    case 2:  // forward view
      m_ri->m_off_center.x = -look_forward_dist * sin(deg2rad(m_ri->m_predictor));
      m_ri->m_off_center.y = look_forward_dist * cos(deg2rad(m_ri->m_predictor));
      break;

    case 3:  // aft view
      m_ri->m_off_center.x = look_forward_dist * sin(deg2rad(m_ri->m_predictor));
      m_ri->m_off_center.y = -look_forward_dist * cos(deg2rad(m_ri->m_predictor));
      break;

    default:
      break;
  }

  // LAYER 1 - RANGE RINGS AND HEADINGS
  ResetGLViewPort(clientSize);
  RenderRangeRingsAndHeading(clientSize, radar_radius);

  PlugIn_ViewPort vp;
  GeoPosition pos;

  if (m_pi->GetHeadingSource() != HEADING_NONE && m_ri->GetRadarPosition(&pos) && m_ri->m_target_on_ppi.GetValue() > 0) {
    // LAYER 2 - AIS AND ARPA TARGETS

    ResetGLViewPort(clientSize);
    glPushMatrix();
    glPushAttrib(GL_ALL_ATTRIB_BITS);

    glTranslated(m_ri->m_off_center.x + m_ri->m_drag.x, m_ri->m_off_center.y + m_ri->m_drag.y, 0.);

    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);

    vp.m_projection_type = 4;  // Orthographic projection
    int display_range = m_ri->GetDisplayRange();

    switch (m_ri->GetOrientation()) {
      case ORIENTATION_HEAD_UP:
      case ORIENTATION_STABILIZED_UP:
        vp.rotation = deg2rad(-m_pi->GetHeadingTrue());
        break;
      case ORIENTATION_NORTH_UP:
        vp.rotation = 0.;
        break;
      case ORIENTATION_COG_UP:
        vp.rotation = deg2rad(-m_pi->GetCOG());
        break;
    }

    vp.view_scale_ppm = radar_radius / display_range;
    vp.skew = 0.;
    vp.pix_width = clientSize.GetWidth();
    vp.pix_height = clientSize.GetHeight();

    double delta_x = (m_ri->m_off_center.x + m_ri->m_drag.x);
    double delta_y = (m_ri->m_off_center.y + m_ri->m_drag.y);
    double distance = sqrt(delta_x * delta_x + delta_y * delta_y) / (vp.view_scale_ppm);
    double angle = PI / 2. - atan2(delta_y, -delta_x) - vp.rotation;
    // double full_range = m_ri->m_panel_zoom * wxMax(w, h) / 2.0;
    // distance = distance / (1852.0 * full_range / display_range);

    GeoPosition cpos = local_position(pos, distance, angle);
    vp.clat = cpos.lat;
    vp.clon = cpos.lon;

    wxString aisTextFont = _("AIS Target Name");
    wxFont *aisFont = GetOCPNScaledFont_PlugIn(aisTextFont, 12);
    wxColour aisFontColor = GetFontColour_PlugIn(aisTextFont);

    if (aisFont) {
      wxColour newFontColor = M_SETTINGS.ais_text_colour;
      PlugInSetFontColor(aisTextFont, newFontColor);
      newFontColor = GetFontColour_PlugIn(aisTextFont);
    }
    if (m_pi->m_late_init_done) {
      PlugInAISDrawGL(this, vp);
    }
    if (aisFont) {
      PlugInSetFontColor(aisTextFont, aisFontColor);
    }

    glPopAttrib();
    glPopMatrix();
  }

  // LAYER 3 - EBL, VRM & PARALLEL INDEX

  ResetGLViewPort(clientSize);
  Render_EBL_VRM(clientSize, radar_radius);

  std::vector<ParallelIndexLabel> parallel_index_labels;

  RenderParallelIndex(clientSize, radar_radius, parallel_index_labels);

  // LAYER 4 - RADAR RETURNS
  glViewport(0, 0, clientSize.GetWidth(), clientSize.GetHeight());
  glMatrixMode(GL_PROJECTION);  // Next two operations on the project matrix stack
  glLoadIdentity();             // Reset projection matrix stack
  if (clientSize.GetWidth() >= clientSize.GetHeight()) {
    glScaled(1.0, (float)-clientSize.GetWidth() / clientSize.GetHeight(), 1.0);
  } else {
    glScaled((float)clientSize.GetHeight() / clientSize.GetWidth(), -1.0, 1.0);
  }
  glMatrixMode(GL_MODELVIEW);  // Reset matrick stack target back to GL_MODELVIEW

  m_ri->RenderRadarImage1(wxPoint(0, 0), m_ri->m_panel_zoom / m_ri->m_range.GetValue(), 0.0, false);

  // LAYER 5 - TEXTS & CURSOR
  ResetGLViewPort(clientSize);
  RenderParallelIndexLabels(parallel_index_labels);
  RenderTexts(clientSize);
  glPushMatrix();

  glTranslated(m_ri->m_off_center.x + m_ri->m_drag.x, m_ri->m_off_center.y + m_ri->m_drag.y, 0.);
  RenderCursor(clientSize, radar_radius);
  RenderChartCursor(clientSize, radar_radius);  // dynamic cursor coupled to chart cursor
  glPopMatrix();

  glPopAttrib();
  glPopMatrix();

  // Do the swapbuffers first, before restoring the context. If we don't then various artifacts
  // occur on MacOS with the radar PPI window getting completely distorted.
  // Also it seems much more logical to call SwapBuffers() *before* going back to the OpenCPN
  // context.
  SwapBuffers();

  // Restore the OpenGL context, so that AIS rollover doesn't break.
  // Apparently this is executed in a timer on Windows and Linux in such
  // a way that it is using the radar's OpenGL context.
  //
  // This used to break on Mac, where timing is different and we are not
  // allowed to set the context from a class that is derived from a window
  // where the context is for a different window, but with wx 3.1.2 + OpenCPN
  // patches this seems to be fixed.
  wxGLContext *chart_context = m_pi->GetChartOpenGLContext();
  if (chart_context) {
    SetCurrent(*chart_context);
  } else {
    SetCurrent(*m_zero_context);  // Make sure OpenCPN -at least- doesn't overwrite our context info
  }
  // Recheck the drag after display geometry updates.
  CancelInvalidParallelIndexMouseDrag();

  // Update hover feedback using the newly rendered PI geometry.
  UpdateParallelIndexMouseCursor();
}

void RadarCanvas::OnMouseMotion(wxMouseEvent &event) {
  // Handle an ongoing PI mouse gesture.
  if (m_pi_mouse_gesture) {
    if (event.LeftIsDown()) {
      UpdateParallelIndexMouseDrag(event.GetPosition());
    } else {
      FinishParallelIndexMouseGesture(true);
    }

    UpdateParallelIndexMouseCursor();

    return;
  }

  // Ignore remaining mouse movement after cancellation.
  if (m_pi_ignore_mouse_up && event.LeftIsDown()) {
    return;
  }

  // Preserve ordinary radar image movement.
  int x, y;

  if (event.Dragging()) {
    event.GetPosition(&x, &y);
    m_ri->m_drag.x = (x - m_mouse_down.x);
    m_ri->m_drag.y = (y - m_mouse_down.y);
  }

  UpdateParallelIndexMouseCursor();

  event.Skip();
}

void RadarCanvas::OnMouseClickUp(wxMouseEvent &event) {
  // Complete a PI mouse gesture without placing a radar cursor.
  if (m_pi_mouse_gesture) {
    // Include the final mouse position in the adjustment.
    UpdateParallelIndexMouseDrag(event.GetPosition());

    // The update may have cancelled the gesture.
    if (m_pi_mouse_gesture) {
      FinishParallelIndexMouseGesture(false);
    }

    m_pi_ignore_mouse_up = false;

    UpdateParallelIndexMouseCursor();

    return;
  }

  // Ignore the remaining button-up after cancellation.
  if (m_pi_ignore_mouse_up) {
    m_pi_ignore_mouse_up = false;

    UpdateParallelIndexMouseCursor();

    return;
  }
  int x, y, w, h;
  event.GetPosition(&x, &y);
  if (abs(x - m_mouse_down.x) > 10 || abs(y - m_mouse_down.y) > 10) {
    m_ri->m_off_center.x += (x - m_mouse_down.x);
    m_ri->m_off_center.y += (y - m_mouse_down.y);
    m_ri->m_drag.x = 0;
    m_ri->m_drag.y = 0;
    m_ri->m_view_center.Update(0);
  } else {
    x = m_mouse_down.x;
    y = m_mouse_down.y;
    GetClientSize(&w, &h);

    int center_x = w / 2;
    int center_y = h / 2;

    // double offset = (double)wxMax(w, h) * m_ri->m_radar_radius / 2.;  // half of the radar_radius
    center_x += (m_ri->m_off_center.x + m_ri->m_drag.x);  // horizontal
    center_y += (m_ri->m_off_center.y + m_ri->m_drag.y);
    LOG_DIALOG(wxT("%s Mouse clicked at %d, %d"), m_ri->m_name.c_str(), x, y);
    if (x > 0 && x < w && y > 0 && y < h) {
      if (x >= w - m_menu_size.x && y < m_menu_size.y) {
        m_pi->ShowRadarControl(m_ri->m_radar, true);
      } else if ((x >= center_x - m_zoom_size.x / 2) && (x <= center_x + m_zoom_size.x / 2) &&
                 (y > h - m_zoom_size.y + MENU_ROUNDING)) {
        if (x < center_x) {
          m_ri->AdjustRange(+1);
        } else {
          m_ri->AdjustRange(-1);
        }

      } else {
        SetMouseVrmEblFromPixel(x, y, center_x, center_y, w, h);
      }
    }
  }
  event.Skip();
}

void RadarCanvas::SetMouseVrmEblFromPixel(int x, int y, int center_x, int center_y, int w, int h) {
  double delta_x = x - center_x;
  double delta_y = y - center_y;
  double distance = sqrt(delta_x * delta_x + delta_y * delta_y);
  int display_range = m_ri->GetDisplayRange();
  double angle = fmod(rad2deg(atan2(delta_y, delta_x)) + 720. + 90., 360.0);
  double full_range = m_ri->m_panel_zoom * wxMax(w, h) / 2.0;
  double range = distance / (1852.0 * full_range / display_range);

  LOG_VERBOSE(wxT("cursor in PPI at angle=%.1fdeg range=%.2fnm"), angle, range);

  m_ri->SetMouseVrmEbl(range, angle);
}

void RadarCanvas::AcquireTargetAtMousePosition() {
  // The radar associated with this PPI must be transmitting.
  if (!m_ri || m_ri->m_state.GetValue() != RADAR_TRANSMIT) {
    wxLogMessage(wxT("RADAR_PI: PPI Acquire Target ignored: radar not transmitting"));
    return;
  }

  // The mouse pointer must be over this radar canvas.
  wxPoint mouseScreenPosition;

  if (wxFindWindowAtPointer(mouseScreenPosition) != this) {
    wxLogMessage(wxT("RADAR_PI: PPI Acquire Target ignored: cursor not on active PPI"));
    return;
  }

  const wxPoint mousePosition = ScreenToClient(mouseScreenPosition);

  const int x = mousePosition.x;
  const int y = mousePosition.y;

  int w, h;
  GetClientSize(&w, &h);

  if (x <= 0 || x >= w || y <= 0 || y >= h) {
    wxLogMessage(wxT("RADAR_PI: PPI Acquire Target ignored: cursor outside canvas"));
    return;
  }

  if (m_ri->GetDisplayRange() <= 0 || !(m_ri->m_panel_zoom > 0.0)) {
    wxLogMessage(wxT("RADAR_PI: PPI Acquire Target ignored: invalid display range"));
    return;
  }

  int center_x = w / 2;
  int center_y = h / 2;

  center_x += m_ri->m_off_center.x + m_ri->m_drag.x;
  center_y += m_ri->m_off_center.y + m_ri->m_drag.y;

  // Ignore the radar menu button.
  if (x >= w - m_menu_size.x && y < m_menu_size.y) {
    return;
  }

  // Ignore the range adjustment buttons.
  if (x >= center_x - m_zoom_size.x / 2 && x <= center_x + m_zoom_size.x / 2 && y > h - m_zoom_size.y + MENU_ROUNDING) {
    return;
  }

  // Reuse the existing PPI coordinate conversion.
  SetMouseVrmEblFromPixel(x, y, center_x, center_y, w, h);

  // Reuse the common target acquisition method.
  m_pi->AcquireTargetAtPosition(m_ri->m_mouse_pos);
}

void RadarCanvas::OnKeyEvent(wxKeyEvent &event) {
  // Escape cancels an ongoing PI mouse gesture.
  if (m_pi_mouse_gesture) {
    if (event.GetEventType() == wxEVT_KEY_DOWN && event.GetKeyCode() == WXK_ESCAPE) {
      FinishParallelIndexMouseGesture(true);
    }

    // Prevent conflicting keyboard actions during a drag.
    return;
  }

  // Update the cursor when modifier keys are pressed or released.
  UpdateParallelIndexMouseCursor();

  // Preserve the existing keyboard shortcuts.
  if (!m_pi->KeyboardEventHook(event)) {
    event.Skip();
  }
}

bool RadarCanvas::IsRadarControlAtPixel(const wxPoint &position) {
  if (!m_ri) {
    return false;
  }

  int w, h;
  GetClientSize(&w, &h);

  if (position.x < 0 || position.x >= w || position.y < 0 || position.y >= h) {
    return false;
  }

  // Preserve the existing radar menu button.
  if (position.x >= w - m_menu_size.x && position.y < m_menu_size.y) {
    return true;
  }

  // Use the same centre as the existing mouse handling.
  int center_x = w / 2;

  center_x += m_ri->m_off_center.x + m_ri->m_drag.x;

  // Preserve the existing range adjustment buttons.
  if (position.x >= center_x - m_zoom_size.x / 2 && position.x <= center_x + m_zoom_size.x / 2 &&
      position.y > h - m_zoom_size.y + MENU_ROUNDING) {
    return true;
  }

  return false;
}

void RadarCanvas::BeginParallelIndexMouseDrag(int index, const wxPoint &position, bool bearingMode) {
  m_pi_mouse_drag = ParallelIndexMouseDrag{};

  if (!m_ri || index < 0 || index >= RadarInfo::PI_LINE_COUNT) {
    return;
  }

  const double radius = m_ri->m_radar_radius;

  if (m_pi_hit_range <= 0 || !std::isfinite(radius) || radius <= 0.0) {
    return;
  }

  // Use the geometry of the line that was actually rendered.
  for (const auto &hit : m_parallel_index_hit_areas) {
    if (hit.index != index) {
      continue;
    }

    const double dx = hit.x2 - hit.x1;
    const double dy = hit.y2 - hit.y1;

    const double length = std::hypot(dx, dy);

    if (!std::isfinite(length) || length <= 1e-9) {
      return;
    }

    const auto &line = m_ri->m_parallel_index_lines[index];

    auto &drag = m_pi_mouse_drag;

    drag.index = index;
    drag.bearing_mode = bearingMode;
    drag.start_position = position;

    // Save the display configuration at the start of the drag.
    drag.client_size = m_pi_hit_size;
    drag.display_range = m_pi_hit_range;
    drag.orientation = m_pi_hit_orientation;
    drag.reference = m_pi_hit_reference;

    drag.zoom = m_pi_hit_zoom;
    drag.shift_x = m_pi_hit_shift_x;
    drag.shift_y = m_pi_hit_shift_y;

    // Save the original PI values.
    drag.start_bearing = line.bearing;
    drag.last_bearing = line.bearing;

    drag.start_offset = line.offset_nm;
    drag.last_offset = line.offset_nm;

    // Right-hand perpendicular unit vector.
    drag.normal_x = -dy / length;
    drag.normal_y = dx / length;

    // Convert physical screen pixels to nautical miles.
    drag.nm_per_pixel = static_cast<double>(drag.display_range) / (1852.0 * radius);

    if (!std::isfinite(drag.nm_per_pixel) || drag.nm_per_pixel <= 0.0) {
      m_pi_mouse_drag = ParallelIndexMouseDrag{};
      return;
    }

    if (bearingMode) {
      // The rotation centre is the displayed own ship position.
      drag.center_x = drag.client_size.GetWidth() / 2.0 + drag.shift_x;

      drag.center_y = drag.client_size.GetHeight() / 2.0 + drag.shift_y;

      // Save the initial mouse vector relative to own ship.
      drag.start_x = GetScaledSize(position.x) - drag.center_x;

      drag.start_y = GetScaledSize(position.y) - drag.center_y;

      drag.previous_x = drag.start_x;
      drag.previous_y = drag.start_y;

      // Prevent unstable bearing adjustment near own ship.
      drag.minimum_radius = GetScaledSize(10);

      if (std::hypot(drag.start_x, drag.start_y) < drag.minimum_radius) {
        m_pi_mouse_drag = ParallelIndexMouseDrag{};
        return;
      }
    }

    drag.enabled = true;

    return;
  }
}

bool RadarCanvas::IsParallelIndexMouseDragValid() {
  const auto &drag = m_pi_mouse_drag;

  if (!drag.enabled || !m_ri || !m_pi || drag.index < 0 || drag.index >= RadarInfo::PI_LINE_COUNT) {
    return false;
  }

  // Verify that the original display configuration is valid.
  if (!IsShownOnScreen() || !m_pi->IsInitialized() || !m_pi->IsOpenGLEnabled() || m_ri->m_state.GetValue() != RADAR_TRANSMIT ||
      GetScaledSize(GetClientSize()) != drag.client_size || m_ri->GetDisplayRange() != drag.display_range ||
      m_ri->GetOrientation() != drag.orientation || static_cast<int>(m_ri->m_parallel_index_reference) != drag.reference ||
      m_ri->m_panel_zoom != drag.zoom || m_ri->m_off_center.x + m_ri->m_drag.x != drag.shift_x ||
      m_ri->m_off_center.y + m_ri->m_drag.y != drag.shift_y) {
    return false;
  }

  const auto &line = m_ri->m_parallel_index_lines[drag.index];

  // Detect hidden lines or external modifications.
  if (!line.visible || line.bearing != drag.last_bearing || line.offset_nm != drag.last_offset ||
      m_ri->GetActiveParallelIndex() != drag.index) {
    return false;
  }

  // Verify that the bearing can still be displayed.
  double display_bearing = 0.0;

  return m_ri->GetParallelIndexDisplayBearing(drag.index, display_bearing);
}

void RadarCanvas::CancelInvalidParallelIndexMouseDrag() {
  if (m_pi_mouse_gesture && m_pi_mouse_drag.enabled && !IsParallelIndexMouseDragValid()) {
    wxLogMessage(
        wxT("RADAR_PI: PI mouse drag cancelled: "
            "display or model changed"));

    FinishParallelIndexMouseGesture(true);
  }
}

void RadarCanvas::UpdateParallelIndexMouseDrag(const wxPoint &position) {
    auto &drag = m_pi_mouse_drag;

    if (!drag.enabled) {
      return;
    }

    if (!IsParallelIndexMouseDragValid()) {
      FinishParallelIndexMouseGesture(true);
      return;
    }

  // Calculate mouse movement in logical window coordinates.
  const double logical_dx = static_cast<double>(position.x) - drag.start_position.x;

  const double logical_dy = static_cast<double>(position.y) - drag.start_position.y;

  // Distinguish an ordinary click from a deliberate drag.
  if (!drag.moved) {
    if (std::hypot(logical_dx, logical_dy) < 3.0) {
      return;
    }

    drag.moved = true;
  }

  if (drag.bearing_mode) {
    // Calculate the current mouse vector relative to own ship.
    const double current_x = GetScaledSize(position.x) - drag.center_x;

    const double current_y = GetScaledSize(position.y) - drag.center_y;

    // Cancel rotation near own ship, where the angle is unstable.
    if (std::hypot(current_x, current_y) < drag.minimum_radius) {
      FinishParallelIndexMouseGesture(true);
      return;
    }

    // Also detect movement across the rotation centre between
    // two consecutive mouse events.
    const double segment_x = current_x - drag.previous_x;

    const double segment_y = current_y - drag.previous_y;

    const double segment_length_squared = segment_x * segment_x + segment_y * segment_y;

    if (segment_length_squared > 1e-9) {
      const double projection = -(drag.previous_x * segment_x + drag.previous_y * segment_y) / segment_length_squared;

      const double t = std::fmax(0.0, std::fmin(1.0, projection));

      const double closest_x = drag.previous_x + t * segment_x;

      const double closest_y = drag.previous_y + t * segment_y;

      if (std::hypot(closest_x, closest_y) < drag.minimum_radius) {
        FinishParallelIndexMouseGesture(true);
        return;
      }
    }

    drag.previous_x = current_x;
    drag.previous_y = current_y;

    // Calculate the signed angular change from the original
    // mouse vector. Positive rotation is clockwise on screen.
    const double cross = drag.start_x * current_y - drag.start_y * current_x;

    const double dot = drag.start_x * current_x + drag.start_y * current_y;

    const double angle_change = rad2deg(std::atan2(cross, dot));

    // Quantize the bearing adjustment to 0.1 degrees.
    const double rounded_change = std::round(angle_change * 10.0) / 10.0;

    double new_bearing = drag.start_bearing;

    if (rounded_change != 0.0) {
      new_bearing = std::round((drag.start_bearing + rounded_change) * 10.0) / 10.0;

      // Normalize the bearing to the interval [0, 360).
      new_bearing = std::fmod(new_bearing, 360.0);

      if (new_bearing < 0.0) {
        new_bearing += 360.0;
      }
    }

    if (!std::isfinite(new_bearing)) {
      FinishParallelIndexMouseGesture(true);
      return;
    }

    if (new_bearing == drag.last_bearing) {
      return;
    }

    // Adjust bearing only, preserving the signed PI offset.
    if (!m_ri->SetParallelIndexBearing(drag.index, new_bearing)) {
      FinishParallelIndexMouseGesture(true);
      return;
    }

    drag.last_bearing = m_ri->m_parallel_index_lines[drag.index].bearing;

  } else {
    // Convert the mouse movement to OpenGL screen coordinates.
    const double dx = static_cast<double>(GetScaledSize(position.x)) - GetScaledSize(drag.start_position.x);

    const double dy = static_cast<double>(GetScaledSize(position.y)) - GetScaledSize(drag.start_position.y);

    // Project the mouse movement onto the right-hand normal.
    const double perpendicular_pixels = dx * drag.normal_x + dy * drag.normal_y;

    const double offset_change = perpendicular_pixels * drag.nm_per_pixel;

    // Quantize the adjustment to 0.01 NM.
    const double rounded_change = std::round(offset_change * 100.0) / 100.0;

    double new_offset = drag.start_offset;

    if (rounded_change != 0.0) {
      new_offset = std::round((drag.start_offset + rounded_change) * 100.0) / 100.0;
    }

    if (!std::isfinite(new_offset)) {
      FinishParallelIndexMouseGesture(true);
      return;
    }

    if (new_offset == drag.last_offset) {
      return;
    }

    // Adjust offset only, preserving the PI bearing.
    if (!m_ri->SetParallelIndexOffset(drag.index, new_offset)) {
      FinishParallelIndexMouseGesture(true);
      return;
    }

    drag.last_offset = m_ri->m_parallel_index_lines[drag.index].offset_nm;
  }

  // Update an existing visible control panel.
  if (m_ri->m_control_dialog && m_ri->m_control_dialog->IsShown()) {
    m_ri->m_control_dialog->UpdateControlValues(false);
  }

  // Redraw the PI line and its label.
  Refresh(false);
}

void RadarCanvas::FinishParallelIndexMouseGesture(bool cancel, bool updateDisplay) {
  if (!m_pi_mouse_gesture) {
    return;
  }

  // Save the drag state before clearing the gesture.
  const auto drag = m_pi_mouse_drag;

  const bool release_capture = HasCapture();

  m_pi_mouse_gesture = false;
  m_pi_ignore_mouse_up = cancel;

  m_pi_mouse_drag = ParallelIndexMouseDrag{};

  if (release_capture) {
    ReleaseMouse();
  }

  if (drag.enabled && m_ri && drag.index >= 0 && drag.index < RadarInfo::PI_LINE_COUNT) {
    const auto &line = m_ri->m_parallel_index_lines[drag.index];

    const int radarNumber = static_cast<int>(m_ri->m_radar) + 1;

    if (drag.bearing_mode) {
      if (cancel) {
        // Restore only the bearing belonging to this drag.
        // Never restore a numeric bearing in another reference.
        if (line.bearing == drag.last_bearing && static_cast<int>(m_ri->m_parallel_index_reference) == drag.reference) {
          if (line.bearing != drag.start_bearing) {
            m_ri->SetParallelIndexBearing(drag.index, drag.start_bearing);
          }

          wxLogMessage(wxT("RADAR_PI: Radar %d PI%d bearing mouse "
                           "drag cancelled: bearing=%.1f"),
                       radarNumber, drag.index + 1, m_ri->m_parallel_index_lines[drag.index].bearing);

        } else {
          wxLogMessage(wxT("RADAR_PI: Radar %d PI%d bearing mouse "
                           "drag cancelled: external bearing or "
                           "reference retained"),
                       radarNumber, drag.index + 1);
        }

      } else if (line.bearing != drag.start_bearing) {
        wxLogMessage(wxT("RADAR_PI: Radar %d PI%d bearing mouse drag: "
                         "from=%.1f to=%.1f"),
                     radarNumber, drag.index + 1, drag.start_bearing, line.bearing);
      }

    } else {
      if (cancel) {
        // Only restore values belonging to this drag.
        // Preserve any offset modified by another action.
        if (line.offset_nm == drag.last_offset) {
          if (line.offset_nm != drag.start_offset) {
            m_ri->SetParallelIndexOffset(drag.index, drag.start_offset);
          }

          wxLogMessage(wxT("RADAR_PI: Radar %d PI%d offset mouse drag "
                           "cancelled: offset=%+.2f NM"),
                       radarNumber, drag.index + 1, m_ri->m_parallel_index_lines[drag.index].offset_nm);

        } else {
          wxLogMessage(wxT("RADAR_PI: Radar %d PI%d offset mouse drag "
                           "cancelled: external offset retained"),
                       radarNumber, drag.index + 1);
        }

      } else if (line.offset_nm != drag.start_offset) {
        wxLogMessage(wxT("RADAR_PI: Radar %d PI%d offset mouse drag: "
                         "from=%+.2f NM to=%+.2f NM"),
                     radarNumber, drag.index + 1, drag.start_offset, line.offset_nm);
      }
    }
  }

  if (updateDisplay && m_ri) {
    if (m_ri->m_control_dialog && m_ri->m_control_dialog->IsShown()) {
      m_ri->m_control_dialog->UpdateControlValues(false);
    }

    UpdateParallelIndexMouseCursor();

    Refresh(false);
  }
}

void RadarCanvas::SetParallelIndexMouseCursor(wxStockCursor cursorKind) {
  // Avoid repeatedly setting the same cursor.
  if (cursorKind == m_pi_cursor_kind) {
    return;
  }

  // Restore the original radar cursor.
  if (cursorKind == wxCURSOR_NONE) {
    SetCursor(m_pi_saved_cursor);

    m_pi_saved_cursor = wxNullCursor;
    m_pi_cursor_kind = wxCURSOR_NONE;

    return;
  }

  // Preserve the original cursor when entering PI interaction.
  if (m_pi_cursor_kind == wxCURSOR_NONE) {
    m_pi_saved_cursor = GetCursor();
  }

  SetCursor(wxCursor(cursorKind));

  m_pi_cursor_kind = cursorKind;
}

void RadarCanvas::UpdateParallelIndexMouseCursor() {
    // Suppress PI hover until the cancelled mouse button is released.
    // Keep the flag until the pending mouse-up or the next mouse-down.
    if (m_pi_ignore_mouse_up && wxGetMouseState().LeftIsDown()) {
      SetParallelIndexMouseCursor(wxCURSOR_NONE);
      return;
    }

  // Keep the selected interaction mode during an active gesture.
  if (m_pi_mouse_gesture) {
    if (!m_pi_mouse_drag.enabled) {
      SetParallelIndexMouseCursor(wxCURSOR_HAND);

    } else if (m_pi_mouse_drag.bearing_mode) {
      SetParallelIndexMouseCursor(wxCURSOR_CROSS);

    } else {
      SetParallelIndexMouseCursor(wxCURSOR_SIZING);
    }

    return;
  }

  // Only indicate PI interaction on an operational radar canvas.
  if (!m_ri || !m_pi || !IsShownOnScreen() || !m_pi->IsInitialized() || !m_pi->IsOpenGLEnabled() ||
      m_ri->m_state.GetValue() != RADAR_TRANSMIT) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }

  // Check whether the mouse pointer is over this radar canvas.
  wxPoint mouseScreenPosition;

  if (wxFindWindowAtPointer(mouseScreenPosition) != this) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }

  const wxMouseState mouseState = wxGetMouseState();

  // Preserve ordinary mouse dragging and other mouse actions.
  if (mouseState.LeftIsDown() || mouseState.MiddleIsDown() || mouseState.RightIsDown()) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }

  const int modifiers = mouseState.GetModifiers();

  // Only Ctrl and Ctrl+Shift enable PI interaction.
  if (modifiers != wxMOD_CONTROL && modifiers != (wxMOD_CONTROL | wxMOD_SHIFT)) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }

  const wxPoint position = ScreenToClient(mouseScreenPosition);

  // Give existing radar controls priority.
  if (IsRadarControlAtPixel(position)) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }

  // Only indicate interaction with a visible PI line or label.
  const int index = FindParallelIndexAtPixel(position);

  if (index < 0 || index >= RadarInfo::PI_LINE_COUNT) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
    return;
  }

  if (modifiers == wxMOD_CONTROL) {
    // Offset adjustment.
    SetParallelIndexMouseCursor(wxCURSOR_SIZING);

  } else {
    // Use the same rotation centre as the drag calculation.
    const double center_x = m_pi_hit_size.GetWidth() / 2.0 + m_pi_hit_shift_x;

    const double center_y = m_pi_hit_size.GetHeight() / 2.0 + m_pi_hit_shift_y;

    const double dx = GetScaledSize(position.x) - center_x;

    const double dy = GetScaledSize(position.y) - center_y;

    const double minimum_radius = GetScaledSize(10);

    if (std::hypot(dx, dy) < minimum_radius) {
      // Selection only, inside the rotation protection zone.
      SetParallelIndexMouseCursor(wxCURSOR_HAND);

    } else {
      // Bearing adjustment.
      SetParallelIndexMouseCursor(wxCURSOR_CROSS);
    }
  }
}

bool RadarCanvas::TryBeginParallelIndexMouseSelection(wxMouseEvent &event) {
  if (!m_ri || !m_pi) {
    return false;
  }

  const int modifiers = event.GetModifiers();

  // Only Ctrl and Ctrl+Shift initiate PI interaction.
  if (modifiers != wxMOD_CONTROL && modifiers != (wxMOD_CONTROL | wxMOD_SHIFT)) {
    return false;
  }

  const wxPoint position = event.GetPosition();

  // Give existing radar controls priority.
  if (IsRadarControlAtPixel(position)) {
    return false;
  }

  // Do not interfere with another mouse capture.
  if (wxWindow::GetCapture() != nullptr) {
    return false;
  }

  // Identify the PI line under the mouse pointer.
  const int index = FindParallelIndexAtPixel(position);

  if (index < 0 || index >= RadarInfo::PI_LINE_COUNT) {
    return false;
  }

  // Select the PI line using the existing data model.
  if (!m_ri->SetActiveParallelIndex(index)) {
    return false;
  }

  SetFocus();

  // Reserve the complete mouse gesture for PI interaction.
  m_pi_mouse_gesture = true;
  m_pi_ignore_mouse_up = false;

  // Ctrl adjusts offset.
  // Ctrl+Shift adjusts bearing.
  const bool bearingMode = modifiers == (wxMOD_CONTROL | wxMOD_SHIFT);

  BeginParallelIndexMouseDrag(index, position, bearingMode);

  CaptureMouse();
  UpdateParallelIndexMouseCursor();

  // Update an existing visible control panel.
  if (m_ri->m_control_dialog && m_ri->m_control_dialog->IsShown()) {
    m_ri->m_control_dialog->UpdateControlValues(false);
  }

  // Request a redraw of the active PI marker.
  Refresh(false);

  wxLogMessage(wxT("RADAR_PI: Radar %d PI mouse selection: "
                   "PI%d active"),
               static_cast<int>(m_ri->m_radar) + 1, index + 1);

  return true;
}

void RadarCanvas::OnMouseClickDown(wxMouseEvent &event) {
  SetFocus();

  // Ignore a new button-down during an active PI gesture.
  if (m_pi_mouse_gesture) {
    return;
  }

  // A new button-down starts a new mouse gesture.
  m_pi_ignore_mouse_up = false;

  event.GetPosition(&m_mouse_down.x, &m_mouse_down.y);

  // Handle PI selection before ordinary mouse handling.
  if (TryBeginParallelIndexMouseSelection(event)) {
    return;
  }

  // Preserve the existing mouse handling.
  UpdateParallelIndexMouseCursor();
  event.Skip();
}

void RadarCanvas::OnMouseDoubleClick(wxMouseEvent &event) {
  if (m_pi_mouse_gesture) {
    return;
  }

  m_pi_ignore_mouse_up = false;

  // Handle modified double-clicks in the same way as PI clicks.
  if (TryBeginParallelIndexMouseSelection(event)) {
    return;
  }

  // Preserve ordinary double-click handling.
  event.Skip();
}

void RadarCanvas::OnMouseCaptureLost(wxMouseCaptureLostEvent &event) {
  if (m_pi_mouse_gesture) {
    // Restore the original PI value after losing capture.
    FinishParallelIndexMouseGesture(true);

    wxLogMessage(wxT("RADAR_PI: PI mouse capture lost"));

    return;
  }

  event.Skip();
}

void RadarCanvas::OnParallelIndexMouseLeave(wxMouseEvent & event) {
  // Keep the interaction cursor while the mouse is captured.
  if (!m_pi_mouse_gesture) {
    SetParallelIndexMouseCursor(wxCURSOR_NONE);
  }

  event.Skip();
}

void RadarCanvas::OnParallelIndexFocusLost(wxFocusEvent & event) {
  // Do not retain an unfinished drag after losing focus.
  if (m_pi_mouse_gesture) {
    FinishParallelIndexMouseGesture(true);
  }

  SetParallelIndexMouseCursor(wxCURSOR_NONE);

  event.Skip();
}

void RadarCanvas::OnParallelIndexWindowShow(wxShowEvent & event) {
  // Cancel an unfinished drag when the radar canvas is hidden.
  if (!event.IsShown()) {
    if (m_pi_mouse_gesture) {
      FinishParallelIndexMouseGesture(true, false);
    }

    SetParallelIndexMouseCursor(wxCURSOR_NONE);
  }

  event.Skip();
}

#define ZOOM_TIME_RANGE 333  // 3 zooms per second
#define ZOOM_TIME_LOCAL 50   // 20 zooms per second
#define ZOOM_SENSITIVITY 0   // Increase to make less sensitive

void RadarCanvas::OnMouseWheel(wxMouseEvent &event) {
  // Preserve the display scale during PI interaction.
  if (m_pi_mouse_gesture) {
    return;
  }
  // int delta = event.GetWheelDelta();
  int rotation = event.GetWheelRotation();

  wxLongLong now = wxGetUTCTimeMillis();

  //  LOG_INFO(wxT("%s Mouse range wheel %d / %d"), m_ri->m_name.c_str(), rotation, delta);

  if (rotation) {
    if (m_pi->m_settings.reverse_zoom) {
      rotation = -rotation;
    }
    double zoom_time = m_ri->m_view_center.GetValue() ? ZOOM_TIME_RANGE : ZOOM_TIME_LOCAL;
    if (rotation > ZOOM_SENSITIVITY && m_last_mousewheel_zoom_in < now - zoom_time) {
      LOG_VERBOSE(wxT("%s Mouse zoom in"), m_ri->m_name.c_str());
      if (m_ri->m_view_center.GetValue()) {
        m_ri->AdjustRange(+1);
      } else {
        m_ri->m_panel_zoom *= 1.1;
        m_ri->m_off_center.x *= 1.1;
        m_ri->m_off_center.y *= 1.1;
      }
      m_last_mousewheel_zoom_in = now;
    } else if (rotation < -1 * ZOOM_SENSITIVITY && m_last_mousewheel_zoom_out < now - zoom_time) {
      LOG_INFO(wxT("%s Mouse zoom out"), m_ri->m_name.c_str());
      if (m_ri->m_view_center.GetValue()) {
        m_ri->AdjustRange(-1);
      } else {
        m_ri->m_panel_zoom /= 1.1;
        m_ri->m_off_center.x /= 1.1;
        m_ri->m_off_center.y /= 1.1;
      }
      m_last_mousewheel_zoom_out = now;
    }
  }
  event.Skip();
}

PLUGIN_END_NAMESPACE
