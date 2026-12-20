/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  Radar Plugin
 * Author:   David Register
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

#include "EmulatorControl.h"

PLUGIN_BEGIN_NAMESPACE

EmulatorControl::EmulatorControl() {
  m_pi = 0;
  m_ri = 0;
  m_name = wxT("Emulator");
}

EmulatorControl::~EmulatorControl() {}

bool EmulatorControl::Init(radar_pi *pi, RadarInfo *ri, NetworkAddress &ifadr, NetworkAddress &radaradr) {
  // Initialise simulated controls when connecting to a radar.
  if (m_ri != ri) {
    ri->m_gain.Update(50, RCS_MANUAL);
    ri->m_sea.Update(0, RCS_OFF);
    ri->m_rain.Update(0, RCS_OFF);
  }

  m_pi = pi;
  m_ri = ri;
  m_name = ri->m_name;

  return true;
}

void EmulatorControl::RadarTxOff() { m_ri->m_state.Update(RADAR_STANDBY); }

void EmulatorControl::RadarTxOn() {
  if (m_ri) {
    m_ri->m_state.Update(RADAR_TRANSMIT);
  }
}

bool EmulatorControl::RadarStayAlive() { return true; }

bool EmulatorControl::SetRange(int meters) {
  m_ri->m_range.Update(meters);
  return true;
}

bool EmulatorControl::SetControlValue(ControlType controlType, RadarControlItem &item, RadarControlButton *button) {
  if (!m_ri) {
    return false;
  }

  const wxChar *controlName = nullptr;

  switch (controlType) {
    case CT_GAIN:
      controlName = wxT("Gain");
      break;

    case CT_SEA:
      controlName = wxT("Sea Clutter");
      break;

    case CT_RAIN:
      controlName = wxT("Rain Clutter");
      break;

    default:
      return false;
  }

  // The shared control system has already updated the control item.
  // Accept the simulated setting without changing the radar image.

  wxLogMessage(wxT("RADAR_PI: Emulator %s: %s value=%d state=%d (simulated)"), m_name.c_str(), controlName, item.GetValue(),
               static_cast<int>(item.GetState()));

  return true;
}

PLUGIN_END_NAMESPACE
