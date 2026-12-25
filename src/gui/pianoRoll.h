/**
 * Furnace Tracker - multi-system chiptune tracker
 * Copyright (C) 2021-2026 tildearrow and contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#ifndef _PIANO_ROLL_H
#define _PIANO_ROLL_H

#include "pianoRollEdit.h"
#include <set>

// piano roll interaction state types, kept out of the main GUI header

// one effect lane. code -1 is the volume
struct PrFxInfo {
  int code=-1, span=1; // span: codes used up by one long value (Cxxx)
  int lo=0, hi=255, center=-1, nibMax=15;
  bool xy=false, hardPan=false, hold=false;
  ImVec4 color;
  String name, desc, xName, yName;
};
struct PrFxView {
  int ordersLen, patLen, volMax, hiA, hiB;
  float rowW, pianoW, width, height;
};
enum PrFxDrag { PR_FX_NONE=0, PR_FX_DRAW, PR_FX_ERASE, PR_FX_PRESS, PR_FX_LINE, PR_FX_SELECT };
enum PrTool { PR_TOOL_DRAW=0, PR_TOOL_PAINT, PR_TOOL_DELETE, PR_TOOL_SLICE, PR_TOOL_SELECT, PR_TOOL_ZOOM, PR_TOOL_PLAY };
enum PrDrag { PR_NONE=0, PR_PLACE, PR_MOVE, PR_RESIZE, PR_PAINT, PR_ERASE, PR_SELECT, PR_ZOOM, PR_PAN, PR_KEYS, PR_TIME };
// snap steps other than a number of rows
#define PR_SNAP_BEAT -1
#define PR_SNAP_BAR -2
// where the note grid is on screen
struct PrGrid {
  int ordersLen, patLen, volMax;
  float ox, oy, x0, x1, y0, y1, rowW, noteH, pianoW;
  bool hovered;
};
struct PrPolyGroup { int from, to; };
// a pitch-contour point in song coords (row plus absolute semitones)
struct PrPitchPoint { float row, pitch; int note; bool brk; };

#endif
