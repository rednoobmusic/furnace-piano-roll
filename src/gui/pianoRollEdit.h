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

// note editing on a channel's rows, no GUI state in here

#include "../engine/defines.h"
#include "../engine/song.h"
#include <array>
#include <vector>

// one channel over the whole song. rows count on from the first order, so a
// note can run from one pattern into the next
struct PrTrack {
  DivChannelData* chan;
  const unsigned char* ord;
  int patLen, len;
  int uses[DIV_MAX_PATTERNS]; // orders playing each pattern

  const short* get(int r) const;
  // patterns are only created once something goes in them
  void set(int r, int col, short v) const;
  // what a note covers past the pattern it starts in is left alone there if
  // that pattern plays elsewhere too, notes aside
  bool locked(int r, int start) const {
    return r/patLen!=start/patLen && uses[ord[r/patLen]]>1;
  }
  PrTrack(DivChannelData* c, const unsigned char* o, int orders, int rows);
};

// a note lifted out of a channel with every row it covers, so its volume and
// effect changes travel with it
struct PrNote {
  int row, end, chan;
  short term; // what ended it: note off/release, or -1 (next note, end of song)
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

int prNoteEnd(const PrTrack& t, int row);
// row of the note sounding at this row, or -1
int prNoteAt(const PrTrack& t, int row);
PrNote prLiftNote(const PrTrack& t, int row, int chan);
// where a note stops for tools that need a sensible length: one that just rings
// on into the next patterns counts up to the end of its own
int prSpanEnd(const PrTrack& t, const PrNote& n);
// clears the note's rows. a note before it stops where this one started
void prRemoveNote(const PrTrack& t, const PrNote& n);
void prPutNote(const PrTrack& t, const PrNote& n, int row, int note);
// ends the note put at row. call after every note of the group is placed
void prPutEnd(const PrTrack& t, const PrNote& n, int row);
// stops at the next note. returns the row it ends at
int prSetLength(const PrTrack& t, int row, int dur);
// a plain note of the given length, cutting whatever sounds there
void prPlaceNote(const PrTrack& t, int row, int dur, int note, int ins, int vol);
// starts the sounding note again at row
void prSplitNote(const PrTrack& t, int row);

#endif
