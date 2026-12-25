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

#ifndef _PIANO_ROLL_EDIT_H
#define _PIANO_ROLL_EDIT_H

// note editing on raw pattern rows, no GUI state in here

#include "../engine/defines.h"
#include <array>
#include <vector>

typedef short PrRow[DIV_MAX_COLS];

// a note lifted out of a pattern with every row it covers, so its volume and
// effect changes travel with it
struct PrNote {
  int row, end, chan;
  short term; // what ended it: note off/release, or -1 (next note, end of pattern)
  std::vector<std::array<short,DIV_MAX_COLS>> rows;
  short note() const { return rows[0][DIV_PAT_NOTE]; }
};

inline bool prIsNote(short v) {
  return v>=0 && v<180;
}

inline bool prIsSpecial(short v) {
  return v==DIV_NOTE_OFF || v==DIV_NOTE_REL || v==DIV_MACRO_REL;
}

// speed, tempo and jump effects belong to the song position, not to a note
inline bool prIsSongFx(short fx) {
  switch (fx) {
    case 0x09: case 0x0b: case 0x0d: case 0x0f:
    case 0xc0: case 0xc1: case 0xc2: case 0xc3:
    case 0xf0: case 0xff:
      return true;
  }
  return false;
}

inline int prNoteEnd(const PrRow* d, int row, int len) {
  for (int r=row+1; r<len; r++) {
    if (d[r][DIV_PAT_NOTE]!=-1) return r;
  }
  return len;
}

// row of the note sounding at this row, or -1
inline int prNoteAt(const PrRow* d, int row) {
  for (int r=row; r>=0; r--) {
    short v=d[r][DIV_PAT_NOTE];
    if (v==-1) continue;
    return prIsNote(v)?r:-1;
  }
  return -1;
}

PrNote prLiftNote(const PrRow* d, int len, int row, int chan);
// clears the note's rows. a note before it stops where this one started
void prRemoveNote(PrRow* d, int len, const PrNote& n);
void prPutNote(PrRow* d, int len, const PrNote& n, int row, int note);
// ends the note put at row. call after every note of the group is placed
void prPutEnd(PrRow* d, int len, const PrNote& n, int row);
// stops at the next note. returns the row it ends at
int prSetLength(PrRow* d, int len, int row, int dur);
// a plain note of the given length, cutting whatever sounds there
void prPlaceNote(PrRow* d, int len, int row, int dur, int note, int ins, int vol);
// starts the sounding note again at row
void prSplitNote(PrRow* d, int len, int row);

#endif
