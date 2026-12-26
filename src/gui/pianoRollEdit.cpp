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
#include <string.h>

PrTrack::PrTrack(DivChannelData* c, const unsigned char* o, int orders, int rows):
  chan(c), ord(o), patLen(rows), len(orders*rows) {
  memset(uses,0,sizeof(uses));
  for (int i=0; i<orders; i++) uses[o[i]]++;
}

const short* PrTrack::get(int r) const {
  return chan->getPattern(ord[r/patLen],false)->newData[r%patLen];
}

void PrTrack::set(int r, int col, short v) const {
  if (get(r)[col]!=v) chan->getPattern(ord[r/patLen],true)->newData[r%patLen][col]=v;
}

int prNoteEnd(const PrTrack& t, int row) {
  for (int r=row+1; r<t.len; r++) {
    if (r%t.patLen==0 && t.chan->data[t.ord[r/t.patLen]]==NULL) {
      r+=t.patLen-1;
      continue;
    }
    if (t.get(r)[DIV_PAT_NOTE]!=-1) return r;
  }
  return t.len;
}

int prNoteAt(const PrTrack& t, int row) {
  for (int r=row; r>=0; r--) {
    if (t.chan->data[t.ord[r/t.patLen]]==NULL) {
      r-=r%t.patLen;
      continue;
    }
    short v=t.get(r)[DIV_PAT_NOTE];
    if (v==-1) continue;
    return prIsNote(v)?r:-1;
  }
  return -1;
}

static void prClearRow(const PrTrack& t, int r) {
  t.set(r,DIV_PAT_NOTE,-1);
  t.set(r,DIV_PAT_INS,-1);
  t.set(r,DIV_PAT_VOL,-1);
  for (int i=0; i<DIV_MAX_EFFECTS; i++) {
    if (prIsSongFx(t.get(r)[DIV_PAT_FX(i)])) continue;
    t.set(r,DIV_PAT_FX(i),-1);
    t.set(r,DIV_PAT_FXVAL(i),-1);
  }
}

// a note that used to end inside its pattern now ends in a later one. end it
// after the other places this pattern plays as well, or it would hang there
static void prEndRepeats(const PrTrack& t, int row) {
  int end=prNoteEnd(t,row), at=row/t.patLen;
  if (end>=t.len || end/t.patLen==at || !prIsSpecial(t.get(end)[DIV_PAT_NOTE])) return;
  for (int o=0; o<t.len/t.patLen; o++) {
    if (o==at || t.ord[o]!=t.ord[at]) continue;
    int s=o*t.patLen+row%t.patLen, e=s+end-row;
    if (e<t.len && prNoteEnd(t,s)>e && t.uses[t.ord[e/t.patLen]]==1) t.set(e,DIV_PAT_NOTE,DIV_NOTE_OFF);
  }
}

PrNote prLiftNote(const PrTrack& t, int row, int chan) {
  PrNote n;
  n.row=row;
  n.end=prNoteEnd(t,row);
  n.chan=chan;
  n.term=(n.end<t.len && prIsSpecial(t.get(n.end)[DIV_PAT_NOTE]))?t.get(n.end)[DIV_PAT_NOTE]:-1;
  for (int r=row; r<n.end; r++) {
    std::array<short,DIV_MAX_COLS> c;
    c.fill(-1);
    if (!t.locked(r,row)) {
      const short* d=t.get(r);
      for (int i=0; i<DIV_MAX_COLS; i++) c[i]=d[i];
    }
    for (int i=0; i<DIV_MAX_EFFECTS; i++) {
      if (prIsSongFx(c[DIV_PAT_FX(i)])) c[DIV_PAT_FX(i)]=c[DIV_PAT_FXVAL(i)]=-1;
    }
    n.rows.push_back(c);
  }
  return n;
}

int prSpanEnd(const PrTrack& t, const PrNote& n) {
  int edge=(n.row/t.patLen+1)*t.patLen;
  return (n.term==-1 && n.end>edge)?edge:n.end;
}

void prRemoveNote(const PrTrack& t, const PrNote& n) {
  for (int r=n.row; r<n.end && r<t.len; r++) {
    if (!t.locked(r,n.row)) prClearRow(t,r);
  }
  if (n.end<t.len && prIsSpecial(t.get(n.end)[DIV_PAT_NOTE]) && !t.locked(n.end,n.row)) t.set(n.end,DIV_PAT_NOTE,-1);
  if (prNoteAt(t,n.row)>=0) t.set(n.row,DIV_PAT_NOTE,DIV_NOTE_OFF);
}

void prPutNote(const PrTrack& t, const PrNote& n, int row, int note) {
  for (size_t k=0; k<n.rows.size(); k++) {
    int r=row+(int)k;
    if (r<0) continue;
    if (r>=t.len) break;
    // it only lasted until the next note, so it does not run over one now
    if (k>0 && n.term==-1 && prIsNote(t.get(r)[DIV_PAT_NOTE])) break;
    const std::array<short,DIV_MAX_COLS>& src=n.rows[k];
    bool locked=t.locked(r,row);
    if (!locked) prClearRow(t,r);
    t.set(r,DIV_PAT_NOTE,(k==0)?(short)note:-1);
    if (!locked || src[DIV_PAT_INS]!=-1) t.set(r,DIV_PAT_INS,src[DIV_PAT_INS]);
    if (!locked || src[DIV_PAT_VOL]!=-1) t.set(r,DIV_PAT_VOL,src[DIV_PAT_VOL]);
    for (int i=0; i<DIV_MAX_EFFECTS; i++) {
      if (src[DIV_PAT_FX(i)]==-1 && src[DIV_PAT_FXVAL(i)]==-1) continue;
      // a song effect in the way keeps its column
      if (prIsSongFx(t.get(r)[DIV_PAT_FX(i)])) continue;
      t.set(r,DIV_PAT_FX(i),src[DIV_PAT_FX(i)]);
      t.set(r,DIV_PAT_FXVAL(i),src[DIV_PAT_FXVAL(i)]);
    }
  }
}

void prPutEnd(const PrTrack& t, const PrNote& n, int row) {
  int end=row+(int)n.rows.size();
  if (row<0 || end>=t.len || prNoteEnd(t,row)<=end) return;
  t.set(end,DIV_PAT_NOTE,(n.term==-1)?DIV_NOTE_OFF:n.term);
  if ((n.end-1)/t.patLen==n.row/t.patLen) prEndRepeats(t,row);
}

int prSetLength(const PrTrack& t, int row, int dur) {
  int old=prNoteEnd(t,row);
  if (old<t.len && t.get(old)[DIV_PAT_NOTE]==DIV_NOTE_OFF && !t.locked(old,row)) t.set(old,DIV_PAT_NOTE,-1);
  int end=row+1;
  while (end<t.len && end<row+dur && !prIsNote(t.get(end)[DIV_PAT_NOTE])) {
    if (prIsSpecial(t.get(end)[DIV_PAT_NOTE])) t.set(end,DIV_PAT_NOTE,-1);
    end++;
  }
  if (end<t.len && t.get(end)[DIV_PAT_NOTE]==-1) t.set(end,DIV_PAT_NOTE,DIV_NOTE_OFF);
  if ((old-1)/t.patLen==row/t.patLen) prEndRepeats(t,row);
  return end;
}

void prPlaceNote(const PrTrack& t, int row, int dur, int note, int ins, int vol) {
  int under=prNoteAt(t,row);
  int underEnd=(under>=0)?prNoteEnd(t,under):-1;
  t.set(row,DIV_PAT_NOTE,(short)note);
  if (t.get(row)[DIV_PAT_INS]==-1 && ins>=0) t.set(row,DIV_PAT_INS,(short)ins);
  if (t.get(row)[DIV_PAT_VOL]==-1) t.set(row,DIV_PAT_VOL,(short)vol);
  int end=prSetLength(t,row,dur);
  // the end of the note that was cut would be left over
  if (underEnd>end && underEnd<t.len && t.get(underEnd)[DIV_PAT_NOTE]==DIV_NOTE_OFF && !t.locked(underEnd,row)) t.set(underEnd,DIV_PAT_NOTE,-1);
  prEndRepeats(t,row);
}

void prSplitNote(const PrTrack& t, int row) {
  if (row<1 || row>=t.len || t.get(row)[DIV_PAT_NOTE]!=-1) return;
  int at=prNoteAt(t,row);
  if (at<0) return;
  t.set(row,DIV_PAT_NOTE,t.get(at)[DIV_PAT_NOTE]);
  if (t.get(row)[DIV_PAT_INS]==-1) t.set(row,DIV_PAT_INS,t.get(at)[DIV_PAT_INS]);
}
