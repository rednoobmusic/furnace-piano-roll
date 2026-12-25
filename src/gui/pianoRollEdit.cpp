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

#include "pianoRollEdit.h"

static void prClearRow(short* row) {
  row[DIV_PAT_NOTE]=-1;
  row[DIV_PAT_INS]=-1;
  row[DIV_PAT_VOL]=-1;
  for (int i=0; i<DIV_MAX_EFFECTS; i++) {
    if (prIsSongFx(row[DIV_PAT_FX(i)])) continue;
    row[DIV_PAT_FX(i)]=-1;
    row[DIV_PAT_FXVAL(i)]=-1;
  }
}

PrNote prLiftNote(const PrRow* d, int len, int row, int chan) {
  PrNote n;
  n.row=row;
  n.end=prNoteEnd(d,row,len);
  n.chan=chan;
  n.term=(n.end<len && prIsSpecial(d[n.end][DIV_PAT_NOTE]))?d[n.end][DIV_PAT_NOTE]:-1;
  for (int r=row; r<n.end; r++) {
    std::array<short,DIV_MAX_COLS> c;
    for (int i=0; i<DIV_MAX_COLS; i++) c[i]=d[r][i];
    for (int i=0; i<DIV_MAX_EFFECTS; i++) {
      if (prIsSongFx(c[DIV_PAT_FX(i)])) c[DIV_PAT_FX(i)]=c[DIV_PAT_FXVAL(i)]=-1;
    }
    n.rows.push_back(c);
  }
  return n;
}

void prRemoveNote(PrRow* d, int len, const PrNote& n) {
  for (int r=n.row; r<n.end && r<len; r++) prClearRow(d[r]);
  if (n.end<len && prIsSpecial(d[n.end][DIV_PAT_NOTE])) d[n.end][DIV_PAT_NOTE]=-1;
  if (prNoteAt(d,n.row)>=0) d[n.row][DIV_PAT_NOTE]=DIV_NOTE_OFF;
}

void prPutNote(PrRow* d, int len, const PrNote& n, int row, int note) {
  for (size_t k=0; k<n.rows.size(); k++) {
    int r=row+(int)k;
    if (r<0) continue;
    if (r>=len) break;
    const std::array<short,DIV_MAX_COLS>& src=n.rows[k];
    prClearRow(d[r]);
    d[r][DIV_PAT_NOTE]=(k==0)?(short)note:-1;
    d[r][DIV_PAT_INS]=src[DIV_PAT_INS];
    d[r][DIV_PAT_VOL]=src[DIV_PAT_VOL];
    for (int i=0; i<DIV_MAX_EFFECTS; i++) {
      if (src[DIV_PAT_FX(i)]==-1 && src[DIV_PAT_FXVAL(i)]==-1) continue;
      // a song effect in the way keeps its column
      if (prIsSongFx(d[r][DIV_PAT_FX(i)])) continue;
      d[r][DIV_PAT_FX(i)]=src[DIV_PAT_FX(i)];
      d[r][DIV_PAT_FXVAL(i)]=src[DIV_PAT_FXVAL(i)];
    }
  }
}

void prPutEnd(PrRow* d, int len, const PrNote& n, int row) {
  int end=row+(int)n.rows.size();
  if (end<=0 || end>=len) return;
  if (d[end][DIV_PAT_NOTE]!=-1) return;
  d[end][DIV_PAT_NOTE]=(n.term==-1)?DIV_NOTE_OFF:n.term;
}

int prSetLength(PrRow* d, int len, int row, int dur) {
  int old=prNoteEnd(d,row,len);
  if (old<len && d[old][DIV_PAT_NOTE]==DIV_NOTE_OFF) d[old][DIV_PAT_NOTE]=-1;
  int end=row+1;
  while (end<len && end<row+dur && !prIsNote(d[end][DIV_PAT_NOTE])) {
    if (prIsSpecial(d[end][DIV_PAT_NOTE])) d[end][DIV_PAT_NOTE]=-1;
    end++;
  }
  if (end<len && d[end][DIV_PAT_NOTE]==-1) d[end][DIV_PAT_NOTE]=DIV_NOTE_OFF;
  return end;
}

void prPlaceNote(PrRow* d, int len, int row, int dur, int note, int ins, int vol) {
  int under=prNoteAt(d,row);
  int underEnd=(under>=0)?prNoteEnd(d,under,len):-1;
  d[row][DIV_PAT_NOTE]=(short)note;
  if (d[row][DIV_PAT_INS]==-1 && ins>=0) d[row][DIV_PAT_INS]=(short)ins;
  if (d[row][DIV_PAT_VOL]==-1) d[row][DIV_PAT_VOL]=(short)vol;
  int end=prSetLength(d,len,row,dur);
  // the end of the note that was cut would be left over
  if (underEnd>end && underEnd<len && d[underEnd][DIV_PAT_NOTE]==DIV_NOTE_OFF) d[underEnd][DIV_PAT_NOTE]=-1;
}

void prSplitNote(PrRow* d, int len, int row) {
  if (row<1 || row>=len || d[row][DIV_PAT_NOTE]!=-1) return;
  int at=prNoteAt(d,row);
  if (at<0) return;
  d[row][DIV_PAT_NOTE]=d[at][DIV_PAT_NOTE];
  if (d[row][DIV_PAT_INS]==-1) d[row][DIV_PAT_INS]=d[at][DIV_PAT_INS];
}
