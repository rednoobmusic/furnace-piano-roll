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

#include "gui.h"
#include "guiConst.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "IconsFontAwesome4.h"
#include <fmt/printf.h>
#include <string.h>
#include <math.h>
#include <vector>

static const bool PR_BLACK_KEY[12]={false,true,false,true,false,false,true,false,true,false,true,false};

// interaction state and helper structs are FurnaceGUI members (gui.h)

void FurnaceGUI::prPolySerialize(DivSong* s) {
  String& n=s->notes;
  size_t p=n.find("\n<!-- jfpoly:");
  if (p!=String::npos) n=n.substr(0,p);
  if (prPolyGroups.empty()) return;
  n+="\n<!-- jfpoly:";
  for (int i=0;i<(int)prPolyGroups.size();i++) {
    if (i) n+=",";
    n+=fmt::sprintf("%d-%d",prPolyGroups[i].from,prPolyGroups[i].to);
  }
  n+=" -->";
}

static String prPolyExtractMarker(const String& notes) {
  size_t p=notes.find("\n<!-- jfpoly:");
  if (p==String::npos) return "";
  size_t e2=notes.find("-->",p);
  if (e2==String::npos) return "";
  return notes.substr(p,e2+3-p);
}

void FurnaceGUI::prPolyDeserialize(DivSong* s) {
  prPolyGroups.clear();
  const String& n=s->notes;
  size_t p=n.find("\n<!-- jfpoly:");
  if (p==String::npos) return;
  size_t e2=n.find("-->",p);
  if (e2==String::npos) return;
  String data=n.substr(p+13,e2-(p+13));
  data.erase(data.find_last_not_of(" \t")+1);
  const char* c=data.c_str();
  while (*c) {
    int a=-1,b=-1;
    if (sscanf(c,"%d-%d",&a,&b)==2&&a>=0&&b>=a) {
      prPolyGroups.push_back({a,b});
    }
    while (*c&&*c!=',') c++;
    if (*c==',') c++;
  }
}

void FurnaceGUI::prPolyCommit(DivSong* s) {
  prPolySerialize(s);
  prPolyMarkerCache=prPolyExtractMarker(s->notes);
}

static ImU32 prColorMulAlpha(ImVec4 c,float a) {
  return IM_COL32((int)(c.x*255),(int)(c.y*255),(int)(c.z*255),(int)(c.w*a*255));
}

static ImU32 prColorBrighter(ImVec4 c,float f) {
  return IM_COL32((int)(ImMin(c.x*f,1.0f)*255),(int)(ImMin(c.y*f,1.0f)*255),(int)(ImMin(c.z*f,1.0f)*255),(int)(c.w*255));
}

static ImU32 prChanColor(int chan, int alpha) {
  float h=(float)((chan*137)%360)/360.0f;
  float r2,g2,b2;
  ImGui::ColorConvertHSVtoRGB(h,0.62f,0.84f,r2,g2,b2);
  return IM_COL32((int)(r2*255),(int)(g2*255),(int)(b2*255),alpha);
}

static ImVec4 prInsColor4(int ins) {
  float h=(float)(((ins+1)*97)%360)/360.0f;
  float r2,g2,b2;
  ImGui::ColorConvertHSVtoRGB(h,0.55f,0.88f,r2,g2,b2);
  return ImVec4(r2,g2,b2,1.0f);
}

static const int PR_SCALE_NOTES[10]={7,7,7,7,7,5,5,7,7,6};
static const int PR_SCALE_IV[10][7]={
  {0,2,4,5,7,9,11},     
  {0,2,3,5,7,8,10},     
  {0,2,3,5,7,9,10},     
  {0,1,3,5,7,8,10},     
  {0,2,4,6,7,9,11},     
  {0,2,4,7,9,0,0},      
  {0,3,5,7,10,0,0},     
  {0,2,3,5,7,8,11},     
  {0,2,4,5,7,8,11},     
  {0,2,4,6,8,10,0},     
};

bool FurnaceGUI::prScaleHasNote(int pitchClass) {
  if (prScaleType==0) return true;
  int rel=((pitchClass-prScaleRoot)+12)%12;
  int n=PR_SCALE_NOTES[prScaleType-1];
  for (int i=0;i<n;i++) if (PR_SCALE_IV[prScaleType-1][i]==rel) return true;
  return false;
}

int FurnaceGUI::prSnapScale(int note) {
  if (prScaleType==0) return note;
  const int* iv=PR_SCALE_IV[prScaleType-1];
  int n=PR_SCALE_NOTES[prScaleType-1];
  int best=note, bestDist=127;
  for (int delta=-11;delta<=11;delta++) {
    int cand=note+delta;
    if (cand<0||cand>=180) continue;
    int rel=((cand%12)-prScaleRoot+12)%12;
    for (int i=0;i<n;i++) {
      if (iv[i]==rel) {
        int d=abs(delta);
        if (d<bestDist) { bestDist=d; best=cand; }
        break;
      }
    }
  }
  return best;
}

void FurnaceGUI::prSimPitch(int ch, std::vector<PrPitchPoint>& out) {
  out.clear();
  if (!e->curSubSong) return;
  const int NOTES=180;
  int totalChans=e->getTotalChannelCount();
  if (ch<0||ch>=totalChans) return;
  int patLen=e->curSubSong->patLen;
  int ordersLen=e->curSubSong->ordersLen;
  if (patLen<1||ordersLen<1) return;

  int ec2=ImMax((int)e->curPat[ch].effectCols,1);
  bool linPitch=(e->song.compatFlags.linearPitch>0);
  float slideSpeedMul=linPitch?(float)ImMax((int)e->song.compatFlags.pitchSlideSpeed,1):1.0f;
  bool skipFirstTick=(bool)e->song.compatFlags.noSlidesOnFirstTick;
  const float unitsPerSemitone=linPitch?128.0f:64.0f;
  DivGroovePattern curSpeeds=e->curSubSong->speeds;
  if (curSpeeds.len<1) curSpeeds.len=1;
  int curSpeed=0;

  std::vector<int> chEC(totalChans);
  for (int c=0;c<totalChans;c++) chEC[c]=ImMax((int)e->curPat[c].effectCols,1);

  auto getPatForOrd=[&](int vi)->DivPattern* {
    int pidx=e->curSubSong->orders.ord[ch][vi];
    return e->curPat[ch].getPattern(pidx,false);
  };
  auto findPortaTarget=[&](int vi,int startRow)->int {
    for (int si=vi;si<ordersLen;si++) {
      DivPattern* sp=getPatForOrd(si);
      if (!sp) break;
      int r0=(si==vi)?startRow:0;
      for (int rr=r0;rr<patLen;rr++) {
        short nn=sp->newData[rr][DIV_PAT_NOTE];
        if (nn>=0&&nn<NOTES&&!prIsSpecial(nn)) return (int)nn;
        if (nn>=0&&prIsSpecial(nn)) return -1;
      }
    }
    return -1;
  };

  int dispIdx=e->song.dispatchOfChan[ch];
  DivDispatch* disp=(dispIdx>=0)?e->getDispatch(dispIdx):NULL;
  double chipClock=disp?(double)disp->chipClock:3579545.0;

  float accumPitch=0.0f;
  float activeSlideSpeed=0.0f;
  int activePortaTarget=-1;
  float activePortaSpeed=0.0f;
  int activeNote=-1;
  bool legatoOn=false;
  int legatoDelayCtr=-1, legatoDelayTarget=0;
  int vibDepth=0, vibRate=0, vibPos=0, vibShape=0;
  int vibFine=linPitch?15:4;
  bool contVib=(e->song.compatFlags.continuousVibrato!=0);
  float e5pitch=0.0f;
  int arpEff=0, arpStage=0, arpTicks=1;
  int arpLen=ImMax((int)e->curSubSong->arpLen,1);
  struct MacroSim { int pos=0, delay=0, val=0; bool has=false, began=true, had=false; };
  MacroSim arpM, pitchM;
  int simIns=-1;
  DivInstrument* curInsPtr=NULL;
  int pitchMacroAcc=0, arpMacroVal=0;
  bool arpMacroOn=false, pitchMacroOn=false, pitchMacroRel=false;

  const double VIB_TAU=6.283185307179586;
  auto vibOut=[&](int pos,int shape)->int {
    int s=(int)(127.0*sin((double)pos/64.0*VIB_TAU));
    switch (shape) {
      case 1:  return ImMax(0,s);
      case 2:  return ImMin(0,s);
      case 3:  { int v=pos&31; if (pos&16) v=32-(pos&31); if (pos&32) v=-v; return v<<3; }
      case 4:  return pos<<1;
      case 5:  return (-pos)<<1;
      case 6:  return (pos>=32)?-127:127;
      case 7:  return (rand()&255)-128;
      case 8:  return (pos>=32)?0:127;
      case 9:  return (pos>=32)?0:-127;
      case 10: return (int)(127.0*sin((double)(pos>>1)/64.0*VIB_TAU));
      case 11: return (int)(127.0*sin((double)(32|(pos>>1))/64.0*VIB_TAU));
      default: return s;
    }
  };
  auto vibOffsetNow=[&]()->float {
    if (vibDepth<=0) return 0.0f;
    int o=((vibDepth*vibOut(vibPos,vibShape)*vibFine)>>4)/15;
    return (float)o;
  };
  auto arpOffNow=[&]()->int {
    int o=0;
    if (arpEff!=0) {
      if (arpStage==1) o+=(arpEff>>4)&15;
      else if (arpStage==2) o+=arpEff&15;
    }
    if (arpMacroOn) o+=e->calcArp(activeNote,arpMacroVal)-activeNote;
    return o;
  };
  auto accOffNow=[&]()->float {
    return e5pitch+vibOffsetNow()+(float)pitchMacroAcc;
  };
  // absolute pitch (in semitones) for the current note + accumulated offset
  auto pitchOf=[&](int note,float acc)->float {
    float semiOff;
    if (linPitch) {
      semiOff=acc/unitsPerSemitone;
    } else {
      double baseP=e->calcBaseFreq(chipClock,1.0,note+60,true);
      double slidP=baseP-acc;
      semiOff=(slidP>0.0)?(float)(log2(baseP/slidP)*12.0):(float)(NOTES-1);
    }
    semiOff=ImClamp(semiOff,-(float)(NOTES-1),(float)(NOTES-1));
    return (float)note+semiOff;
  };
  auto modPitch=[&]()->float {
    return pitchOf(ImClamp(activeNote+arpOffNow(),0,NOTES-1),accumPitch+accOffNow());
  };
  auto pushPt=[&](float row,float pitch,int note,bool brk) {
    out.push_back({row,pitch,note,brk});
  };
  auto stepMacro=[&](DivInstrumentMacro& src,MacroSim& m) {
    m.had=false;
    if (src.len<1||!m.has) return;
    if (m.delay>0) { m.delay--; return; }
    m.delay=(m.began&&src.delay>0)?(int)src.delay:((int)src.speed>0?(int)src.speed-1:0);
    m.began=false;
    m.val=src.val[m.pos++];
    m.had=true;
    if (m.pos>src.rel) {
      if (src.loop<src.len&&src.loop<src.rel) m.pos=src.loop;
      else m.pos--;
    }
    if (m.pos>=src.len) {
      if (src.loop<src.len&&(src.loop>=src.rel||src.rel>=src.len)) m.pos=src.loop;
      else m.has=false;
    }
  };
  auto startMacros=[&]() {
    curInsPtr=(simIns>=0&&simIns<(int)e->song.ins.size())?e->song.ins[simIns]:NULL;
    arpM=MacroSim(); pitchM=MacroSim();
    arpMacroVal=0; pitchMacroAcc=0;
    arpMacroOn=false; pitchMacroOn=false; pitchMacroRel=false;
    if (!curInsPtr) return;
    DivInstrumentMacro& am=curInsPtr->std.arpMacro;
    for (int k=0;k<am.len;k++) if (am.val[k]!=0) { arpMacroOn=true; break; }
    DivInstrumentMacro& pm=curInsPtr->std.pitchMacro;
    for (int k=0;k<pm.len;k++) if (pm.val[k]!=0) { pitchMacroOn=true; break; }
    pitchMacroRel=(pm.mode!=0);
    arpM.has=(am.len>0); pitchM.has=(pm.len>0);
  };

  for (int vi=0;vi<ordersLen;vi++) {
    DivPattern* vp=getPatForOrd(vi);
    // fetch each channel's pattern once for the speed scan
    std::vector<DivPattern*> spd(totalChans);
    for (int c=0;c<totalChans;c++) {
      int pidx=e->curSubSong->orders.ord[c][vi];
      spd[c]=e->curPat[c].getPattern(pidx,false);
    }
    if (!vp) {
      for (int k=0;k<patLen;k++) { if (++curSpeed>=(int)curSpeeds.len) curSpeed=0; }
      continue;
    }
    float rowBaseOrd=(float)(vi*patLen);

    for (int r=0;r<patLen;r++) {
      // apply speed/groove changes (0Fxx/09xx/E0xx) from any channel
      for (int sc=0;sc<totalChans;sc++) {
        DivPattern* sPat=spd[sc];
        if (!sPat) continue;
        int sec=chEC[sc];
        for (int ei=0;ei<sec;ei++) {
          short fx=sPat->newData[r][DIV_PAT_FX(ei)];
          short fxv=sPat->newData[r][DIV_PAT_FXVAL(ei)];
          if (fx==0x09) {
            if (e->song.grooves.empty()) { if (fxv>0) curSpeeds.val[0]=(unsigned short)fxv; }
            else if (fxv>=0&&fxv<(short)e->song.grooves.size()) { curSpeeds=e->song.grooves[fxv]; curSpeed=0; }
          } else if (fx==0x0f) {
            if (curSpeeds.len==2&&e->song.grooves.empty()) { if (fxv>0) curSpeeds.val[1]=(unsigned short)fxv; }
            else { if (fxv>0) curSpeeds.val[0]=(unsigned short)fxv; }
          } else if (fx==0xe0) {
            if (fxv>=0) arpLen=ImMax((int)(unsigned char)fxv,1);
          }
        }
      }
      if (curSpeeds.len<1) curSpeeds.len=1;
      if (curSpeed>=(int)curSpeeds.len) curSpeed=0;
      int tpr=(int)curSpeeds.val[curSpeed];
      if (tpr<1) tpr=6;
      if (++curSpeed>=(int)curSpeeds.len) curSpeed=0;

      float rowBase=rowBaseOrd+(float)r;
      short nv=vp->newData[r][DIV_PAT_NOTE];
      bool hasNote=(nv>=0&&nv<NOTES&&!prIsSpecial(nv));
      bool noteOff=(nv>=0&&prIsSpecial(nv));
      short insv=vp->newData[r][DIV_PAT_INS];
      if (insv>=0) simIns=insv;

      bool rowHasPorta=false;
      for (int ei=0;ei<ec2;ei++) {
        short fx=vp->newData[r][DIV_PAT_FX(ei)];
        if (fx==0x03) { rowHasPorta=true; break; }
      }

      if (hasNote) {
        if (rowHasPorta&&activeNote>=0) {
          activePortaTarget=(int)nv;
        } else if (legatoOn&&activeNote>=0) {
          pushPt(rowBase,pitchOf(activeNote,accumPitch),activeNote,false);
          activeNote=(int)nv;
          accumPitch=0.0f;
          pushPt(rowBase,pitchOf(activeNote,0.0f),activeNote,false);
        } else {
          activeNote=(int)nv;
          accumPitch=0.0f;
          activeSlideSpeed=0.0f;
          activePortaTarget=-1;
          activePortaSpeed=0.0f;
          legatoDelayCtr=-1; legatoDelayTarget=0;
          if (!contVib) vibPos=0;
          arpStage=-1; arpTicks=1; // first arp tick lands on the played note
          startMacros();
          // start on the macro's first pitch, not the played note
          if (arpMacroOn&&curInsPtr->std.arpMacro.delay==0)
            arpMacroVal=curInsPtr->std.arpMacro.val[0];
          if (pitchMacroOn&&curInsPtr->std.pitchMacro.delay==0)
            pitchMacroAcc=curInsPtr->std.pitchMacro.val[0];
          pushPt(rowBase,modPitch(),activeNote,true);
        }
      }
      if (noteOff) {
        activeSlideSpeed=0.0f; activePortaTarget=-1; activePortaSpeed=0.0f;
        activeNote=-1; accumPitch=0.0f; legatoOn=false;
        legatoDelayCtr=-1; legatoDelayTarget=0;
        arpEff=0; arpStage=0;
        arpMacroOn=false; pitchMacroOn=false;
        continue;
      }
      if (activeNote<0) continue;

      for (int ei=0;ei<ec2;ei++) {
        short fx=vp->newData[r][DIV_PAT_FX(ei)];
        short fxv=vp->newData[r][DIV_PAT_FXVAL(ei)];
        if (fx<0) continue;
        if (fx==0x01) {
          int spd=(fxv<0?0:(int)(unsigned char)fxv);
          activeSlideSpeed=(spd==0)?0.0f:(float)spd*slideSpeedMul;
          activePortaTarget=-1;
        } else if (fx==0x02) {
          int spd=(fxv<0?0:(int)(unsigned char)fxv);
          activeSlideSpeed=(spd==0)?0.0f:-(float)spd*slideSpeedMul;
          activePortaTarget=-1;
        } else if (fx==0xe1) {
          int v=(fxv<0)?0:(int)(unsigned char)fxv;
          int semis=v&15;
          if (semis!=0) {
            activePortaTarget=ImClamp(activeNote+semis,0,NOTES-1);
            activePortaSpeed=(float)((v>>4)*4)*(linPitch?slideSpeedMul:1.0f);
            activeSlideSpeed=0.0f;
          }
        } else if (fx==0xe2) {
          int v=(fxv<0)?0:(int)(unsigned char)fxv;
          int semis=v&15;
          if (semis!=0) {
            activePortaTarget=ImClamp(activeNote-semis,0,NOTES-1);
            activePortaSpeed=(float)((v>>4)*4)*(linPitch?slideSpeedMul:1.0f);
            activeSlideSpeed=0.0f;
          }
        } else if (fx==0x03) {
          float spd=(float)ImMax((fxv<0?1:(int)(unsigned char)fxv),1)*(linPitch?slideSpeedMul:1.0f);
          activePortaSpeed=spd;
          activeSlideSpeed=0.0f;
          if (activePortaTarget<0)
            activePortaTarget=findPortaTarget(vi,r+1);
        } else if (fx==0xea) {
          legatoOn=(fxv>0);
        } else if (fx==0xe6) {
          if ((fxv&15)!=0) {
            legatoDelayCtr=(((fxv&0xf0)>>4)&7)+1;
            legatoDelayTarget=((fxv&0x80)?(-(fxv&15)):(fxv&15));
          } else { legatoDelayCtr=-1; legatoDelayTarget=0; }
        } else if (fx==0xe8) {
          if ((fxv&15)!=0) { legatoDelayCtr=((fxv&0xf0)>>4)+1; legatoDelayTarget=(fxv&15); }
          else { legatoDelayCtr=-1; legatoDelayTarget=0; }
        } else if (fx==0xe9) {
          if ((fxv&15)!=0) { legatoDelayCtr=((fxv&0xf0)>>4)+1; legatoDelayTarget=-(fxv&15); }
          else { legatoDelayCtr=-1; legatoDelayTarget=0; }
        } else if (fx==0x04) {
          int v=(fxv<0)?0:(int)(unsigned char)fxv;
          vibDepth=v&15; vibRate=v>>4;
        } else if (fx==0xe3) {
          vibShape=(fxv<0)?0:(int)(unsigned char)fxv;
        } else if (fx==0xe4) {
          if (fxv>=0) vibFine=(int)(unsigned char)fxv;
        } else if (fx==0x00) {
          arpEff=(fxv<0)?0:(int)(unsigned char)fxv;
        } else if (fx==0xe5) {
          if (fxv>=0) e5pitch=(float)((int)(unsigned char)fxv-0x80);
        }
      }

      bool hasSlide=(activeSlideSpeed!=0.0f||activePortaTarget>=0);
      bool hasDelayedLeg=(legatoDelayCtr>0);
      bool hasVib=(vibDepth>0);

      if (!hasSlide&&!hasDelayedLeg&&!hasVib&&arpEff==0&&e5pitch==0.0f&&!arpMacroOn&&!pitchMacroOn) continue;

      if (out.empty()||out.back().row<rowBase-0.05f)
        pushPt(rowBase,modPitch(),activeNote,out.empty());

      int tStart=skipFirstTick?1:0;

      for (int t=tStart;t<tpr;t++) {
        float frac=(float)(t+1)/(float)tpr;
        float rx=rowBase+frac;

        if (hasVib) { vibPos+=vibRate; while (vibPos>=64) vibPos-=64; }
        if (arpEff!=0) { if (--arpTicks<1) { arpTicks=arpLen; if (++arpStage>2) arpStage=0; } }
        if (arpMacroOn&&curInsPtr) {
          stepMacro(curInsPtr->std.arpMacro,arpM);
          if (arpM.had) arpMacroVal=arpM.val;
        }
        if (pitchMacroOn&&curInsPtr) {
          stepMacro(curInsPtr->std.pitchMacro,pitchM);
          if (pitchM.had) { if (pitchMacroRel) pitchMacroAcc+=pitchM.val; else pitchMacroAcc=pitchM.val; }
        }

        if (hasDelayedLeg&&legatoDelayCtr>0&&t+1==legatoDelayCtr) {
          pushPt(rx,modPitch(),activeNote,false);
          activeNote=ImClamp(activeNote+legatoDelayTarget,0,NOTES-1);
          accumPitch=0.0f;
          legatoDelayCtr=-1; legatoDelayTarget=0;
          hasDelayedLeg=false;
          pushPt(rx,modPitch(),activeNote,false);
          continue;
        }
        if (activePortaTarget>=0) {
          float targetUnits=linPitch
            ?(float)(activePortaTarget-activeNote)*unitsPerSemitone
            :(float)(e->calcBaseFreq(chipClock,1.0,activePortaTarget+60,true)-e->calcBaseFreq(chipClock,1.0,activeNote+60,true));
          if (accumPitch<targetUnits) accumPitch=ImMin(accumPitch+activePortaSpeed,targetUnits);
          else                        accumPitch=ImMax(accumPitch-activePortaSpeed,targetUnits);
          if (fabsf(accumPitch-targetUnits)<0.5f) {
            accumPitch=targetUnits;
            pushPt(rx,modPitch(),activeNote,false);
            activeNote=activePortaTarget;
            accumPitch=0.0f;
            activePortaTarget=-1;
            pushPt(rx,modPitch(),activeNote,false);
            continue;
          }
        } else {
          accumPitch+=activeSlideSpeed;
        }
        pushPt(rx,modPitch(),activeNote,false);
      }
    }
  }
}

// an edit can reach any pattern of the channels in the roll
void FurnaceGUI::prUndoBegin() {
  prUndoOrd=prEditOrd;
  prepareUndo(GUI_UNDO_PATTERN_EDIT,UndoRegion(0,prChan,0,e->curSubSong->ordersLen-1,prLastChan(),e->curSubSong->patLen-1));
}

void FurnaceGUI::prUndoEnd() {
  if (prUndoOrd<0) return;
  makeUndo(GUI_UNDO_PATTERN_EDIT,UndoRegion(0,prChan,0,e->curSubSong->ordersLen-1,prLastChan(),e->curSubSong->patLen-1));
  prUndoOrd=-1;
}

DivPattern* FurnaceGUI::prPat(int ch) {
  return e->curPat[ch].getPattern(e->curSubSong->orders.ord[ch][prEditOrd],true);
}

PrTrack FurnaceGUI::prTrack(int ch) {
  return PrTrack(&e->curPat[ch],e->curSubSong->orders.ord[ch],e->curSubSong->ordersLen,e->curSubSong->patLen);
}

int FurnaceGUI::prCursorRow() {
  return prEditOrd*e->curSubSong->patLen+ImClamp(cursor.y,0,e->curSubSong->patLen-1);
}

int FurnaceGUI::prLastChan() {
  return prPolyEnabled?prChanEnd:prChan;
}

// grid step in rows
int FurnaceGUI::prSnapRows() {
  if (ImGui::GetIO().KeyAlt) return 1;
  int s=prSnap;
  if (prSnap==PR_SNAP_BEAT) s=e->curSubSong->hilightA;
  if (prSnap==PR_SNAP_BAR) s=e->curSubSong->hilightB;
  return ImClamp(s,1,ImMax(e->curSubSong->patLen,1));
}

// the grid starts over in every pattern
int FurnaceGUI::prSnapDown(int row) {
  int at=row%e->curSubSong->patLen;
  return row-at%prSnapRows();
}

int FurnaceGUI::prSnapNext(int row) {
  int patLen=e->curSubSong->patLen;
  return ImMin(prSnapDown(row)+prSnapRows(),(row/patLen+1)*patLen);
}

int FurnaceGUI::prSnapNear(int row) {
  int a=prSnapDown(row), b=prSnapNext(row);
  return ((row-a)*2>=b-a)?b:a;
}

// start row of the note drawn at this spot, or -1
int FurnaceGUI::prFindNote(int row, int note, int& chan) {
  for (int ch=prChan;ch<=prLastChan();ch++) {
    PrTrack t=prTrack(ch);
    int r=prNoteAt(t,row);
    if (r>=0&&t.get(r)[DIV_PAT_NOTE]==note) { chan=ch; return r; }
  }
  return -1;
}

// channel for a new note: the first of a poly group that is silent there, or
// one where an older note is still ringing
int FurnaceGUI::prFreeChan(int row, int len) {
  int ringing=-1;
  for (int ch=prChan;ch<=prLastChan();ch++) {
    PrTrack t=prTrack(ch);
    bool used=false;
    for (int r=row;r<row+len&&r<t.len;r++) if (prIsNote(t.get(r)[DIV_PAT_NOTE])) used=true;
    if (used) continue;
    int at=prNoteAt(t,row);
    if (at<0) return ch;
    int end=prNoteEnd(t,at);
    if (ringing<0&&(end>=t.len||!prIsSpecial(t.get(end)[DIV_PAT_NOTE]))) ringing=ch;
  }
  return (ringing>=0)?ringing:prChan;
}

// notes starting in the current pattern
std::set<std::pair<int,int>> FurnaceGUI::prPatternNotes() {
  std::set<std::pair<int,int>> ret;
  int patLen=e->curSubSong->patLen, base=prEditOrd*patLen;
  for (int ch=prChan;ch<=prLastChan();ch++) {
    PrTrack t=prTrack(ch);
    for (int r=base;r<base+patLen;r++) if (prIsNote(t.get(r)[DIV_PAT_NOTE])) ret.insert({ch,r});
  }
  return ret;
}

// selected notes, or every note of the pattern if all is set and nothing is selected
std::vector<PrNote> FurnaceGUI::prSelNotes(bool all) {
  std::vector<PrNote> ret;
  for (const std::pair<int,int>& i:(all&&prSel.empty())?prPatternNotes():prSel) {
    if (i.first<prChan||i.first>prLastChan()) continue;
    PrTrack t=prTrack(i.first);
    if (i.second<t.len&&prIsNote(t.get(i.second)[DIV_PAT_NOTE])) ret.push_back(prLiftNote(t,i.second,i.first));
  }
  return ret;
}

// a pattern used twice has the same note at two places. keep one of them
std::vector<PrNote> FurnaceGUI::prUnique(const std::vector<PrNote>& notes) {
  std::vector<PrNote> ret;
  std::set<const short*> seen;
  for (const PrNote& n:notes) if (seen.insert(prTrack(n.chan).get(n.row)).second) ret.push_back(n);
  return ret;
}

// add the notes touching this area to the selection
void FurnaceGUI::prSelectArea(int r0, int r1, int n0, int n1) {
  prFxSelR0=prFxSelR1=-1;
  for (int ch=prChan;ch<=prLastChan();ch++) {
    PrTrack t=prTrack(ch);
    int from=prNoteAt(t,r0);
    for (int r=(from<0)?r0:from;r<=r1&&r<t.len;r++) {
      short nv=t.get(r)[DIV_PAT_NOTE];
      if (prIsNote(nv)&&nv>=n0&&nv<=n1) prSel.insert({ch,r});
    }
  }
}

// the pattern first, then the whole song
void FurnaceGUI::prSelectAll() {
  std::set<std::pair<int,int>> pat=prPatternNotes();
  prFxSelR0=prFxSelR1=-1;
  if (prSel==pat) prSelectArea(0,e->curSubSong->patLen*e->curSubSong->ordersLen-1,0,179);
  else prSel=pat;
}

void FurnaceGUI::prSelectNotes(const std::vector<PrNote>& notes, int dr) {
  prSel.clear();
  for (const PrNote& n:notes) prSel.insert({n.chan,n.row+dr});
}

// patterns as they were when the drag began. each step of a drag starts over from them
void FurnaceGUI::prSaveRows() {
  prSaved.clear();
  for (int ch=prChan;ch<=prLastChan();ch++) {
    for (int o=0;o<e->curSubSong->ordersLen;o++) {
      int id=e->curSubSong->orders.ord[ch][o];
      if (prSaved.count({ch,id})) continue;
      std::vector<std::array<short,DIV_MAX_COLS>>& rows=prSaved[{ch,id}];
      DivPattern* p=e->curPat[ch].data[id];
      if (p==NULL) continue;
      rows.resize(e->curSubSong->patLen);
      for (size_t r=0;r<rows.size();r++) memcpy(rows[r].data(),p->newData[r],sizeof(p->newData[r]));
    }
  }
}

void FurnaceGUI::prRestoreRows() {
  for (auto& i:prSaved) {
    DivPattern* p=e->curPat[i.first.first].data[i.first.second];
    if (p==NULL) continue;
    if (i.second.empty()) p->clear(); // the drag made this one
    for (size_t r=0;r<i.second.size();r++) memcpy(p->newData[r],i.second[r].data(),sizeof(p->newData[r]));
  }
}

// sound a note until prPreviewOff
void FurnaceGUI::prPreviewOn(int ch, int row, int note) {
  if (ch==prPreviewChan&&note==prPreviewNote) return;
  prPreviewOff();
  int ins=-1;
  if (row>=0) {
    PrTrack t=prTrack(ch);
    for (int r=row;r>=0&&ins<0;r--) ins=t.get(r)[DIV_PAT_INS];
  }
  if (ins<0) ins=ImMax((curIns>=0)?curIns:prevIns,0);
  e->noteOn(ch,ins,note);
  prPreviewChan=ch;
  prPreviewNote=note;
}

void FurnaceGUI::prPreviewOff() {
  if (prPreviewChan>=0) e->noteOff(prPreviewChan);
  prPreviewChan=prPreviewNote=-1;
}

void FurnaceGUI::prEraseNotes(const std::vector<PrNote>& notes) {
  for (int i=(int)notes.size()-1;i>=0;i--)
    prRemoveNote(prTrack(notes[i].chan),notes[i]);
  MARK_MODIFIED;
}

// keep a group inside the song as a whole
void FurnaceGUI::prClampMove(const std::vector<PrNote>& notes, int& dr, int& dn) {
  for (const PrNote& n:notes) {
    dr=ImClamp(dr,-n.row,e->curSubSong->patLen*e->curSubSong->ordersLen-1-n.row);
    dn=ImClamp(dn,-(int)n.note(),179-(int)n.note());
  }
}

void FurnaceGUI::prMoveNotes(const std::vector<PrNote>& notes, int dr, int dn, bool copy, bool scale) {
  if (!copy) prEraseNotes(notes);
  for (const PrNote& n:notes) {
    int note=n.note()+dn;
    prPutNote(prTrack(n.chan),n,n.row+dr,scale?prSnapScale(note):note);
  }
  for (const PrNote& n:notes) prPutEnd(prTrack(n.chan),n,n.row+dr);
  MARK_MODIFIED;
}

void FurnaceGUI::prCopySel() {
  std::vector<PrNote> notes=prSelNotes();
  if (notes.empty()) return;
  prClipboard=notes;
  prClipIsFx=false;
  prClipChan=prChan;
  int r0=notes[0].row;
  for (PrNote& n:notes) r0=ImMin(r0,n.row);
  for (PrNote& n:prClipboard) { n.row-=r0; n.end-=r0; }
}

void FurnaceGUI::prPaste(int row) {
  std::vector<PrNote> put;
  for (PrNote n:prClipboard) {
    n.chan+=prChan-prClipChan;
    if (n.chan<=prLastChan()&&n.row+row<e->curSubSong->patLen*e->curSubSong->ordersLen) put.push_back(n);
  }
  if (put.empty()) return;
  prUndoBegin();
  prMoveNotes(put,row,0,true,false);
  prUndoEnd();
  prSelectNotes(put,row);
}

void FurnaceGUI::prShift(int dr, int dn) {
  std::vector<PrNote> notes=prSelNotes(true);
  int wantR=dr, wantN=dn;
  prClampMove(notes,dr,dn);
  if (notes.empty()||dr!=wantR||dn!=wantN) return;
  prUndoBegin();
  prMoveNotes(notes,dr,dn,false,false);
  prUndoEnd();
  if (!prSel.empty()) prSelectNotes(notes,dr);
}

void FurnaceGUI::prDeleteSel() {
  std::vector<PrNote> notes=prSelNotes();
  if (notes.empty()) return;
  prUndoBegin();
  prEraseNotes(notes);
  prUndoEnd();
  prSel.clear();
}

// copy of the selection right after itself, in whole beats
void FurnaceGUI::prDuplicate() {
  std::vector<PrNote> notes=prSelNotes();
  if (notes.empty()) return;
  DivSubSong* sub=e->curSubSong;
  int patLen=sub->patLen, had=sub->ordersLen;
  int r0=notes[0].row, r1=0;
  for (PrNote& n:notes) { r0=ImMin(r0,n.row); r1=ImMax(r1,prSpanEnd(prTrack(n.chan),n)); }
  int beat=ImMax((int)sub->hilightA,1);
  int span=r1-r0;
  if (span>beat) span=(span+beat-1)/beat*beat;

  // make room at the end of the song
  while (r1+span>sub->ordersLen*patLen) {
    int was=sub->ordersLen;
    e->addOrder(was-1,false,true);
    if (sub->ordersLen==was) break;
    // patterns no order uses can still have something in them
    for (int ch=0;ch<e->getTotalChannelCount();ch++) {
      bool used[DIV_MAX_PATTERNS]={};
      for (int o=0;o<was;o++) used[sub->orders.ord[ch][o]]=true;
      for (int i=0;i<DIV_MAX_PATTERNS;i++) {
        if (used[i]||(e->curPat[ch].data[i]!=NULL&&!e->curPat[ch].data[i]->isEmpty())) continue;
        sub->orders.ord[ch][was]=i;
        break;
      }
    }
  }
  size_t steps=undoHist.size();
  UndoStep* last=undoHist.empty()?NULL:&undoHist.back();
  prCopySel();
  prPaste(r0+span);
  if (sub->ordersLen==had) return;
  prSelOrders=sub->ordersLen;
  recalcTimestamps=true;
  MARK_MODIFIED;

  // the new orders go away with the same undo
  if (undoHist.empty()||(undoHist.size()==steps&&&undoHist.back()==last)) return;
  UndoStep& us=undoHist.back();
  int si=(int)e->getCurrentSubSong();
  auto keep=[&](const void* at, unsigned char was, unsigned char now) {
    if (was!=now) us.other.push_back(UndoOtherData(GUI_UNDO_TARGET_SUBSONG,si,(const unsigned char*)at-(const unsigned char*)sub,was,now));
  };
  const unsigned char* a=(const unsigned char*)&had;
  const unsigned char* b=(const unsigned char*)&sub->ordersLen;
  for (size_t i=0;i<sizeof(int);i++) keep(b+i,a[i],b[i]);
}

// give the channel its own copy of a pattern that plays elsewhere too
void FurnaceGUI::prMakeUnique() {
  int ord=prEditOrd;
  prepareUndo(GUI_UNDO_CHANGE_ORDER);
  e->lockEngine([this,ord]() {
    for (int ch=prChan;ch<=prLastChan();ch++) {
      unsigned char* ords=e->curSubSong->orders.ord[ch];
      PrTrack t=prTrack(ch);
      if (t.uses[ords[ord]]<2) continue;
      for (int i=0;i<DIV_MAX_PATTERNS;i++) {
        if (t.uses[i]||e->curPat[ch].data[i]!=NULL) continue;
        e->curPat[ch].getPattern(ords[ord],false)->copyOn(e->curPat[ch].getPattern(i,true));
        ords[ord]=i;
        break;
      }
    }
  });
  makeUndo(GUI_UNDO_CHANGE_ORDER);
}

void FurnaceGUI::prQuantize() {
  std::vector<PrNote> notes=prUnique(prSelNotes(true));
  int patLen=e->curSubSong->patLen, s=prSnapRows();
  if (s<2) s=ImMax((int)e->curSubSong->hilightA,1);
  prUndoBegin();
  prEraseNotes(notes);
  std::set<std::pair<int,int>> was, put;
  for (PrNote& n:notes) was.insert({n.chan,n.row});
  std::vector<int> to;
  for (PrNote& n:notes) {
    PrTrack t=prTrack(n.chan);
    int at=n.row%patLen, base=n.row-at;
    int r=base+ImMin((at+s/2)/s*s,patLen);
    // stay put instead of landing on another note, or leaving a pattern that plays elsewhere too
    if (r!=n.row&&(r>=t.len||was.count({n.chan,r})||prIsNote(t.get(r)[DIV_PAT_NOTE])||(r/patLen!=n.row/patLen&&t.uses[t.ord[n.row/patLen]]>1))) r=n.row;
    put.insert({n.chan,r});
    to.push_back(r);
    prPutNote(t,n,r,n.note());
  }
  for (size_t i=0;i<notes.size();i++) prPutEnd(prTrack(notes[i].chan),notes[i],to[i]);
  prUndoEnd();
  if (!prSel.empty()) prSel=put;
}

// stretch every note to the next one
void FurnaceGUI::prLegato() {
  prUndoBegin();
  for (const PrNote& n:prSelNotes(true)) {
    PrTrack t=prTrack(n.chan);
    int next=n.end;
    while (next<t.len&&!prIsNote(t.get(next)[DIV_PAT_NOTE])) next++;
    if (next<t.len) prSetLength(t,n.row,next-n.row);
  }
  MARK_MODIFIED;
  prUndoEnd();
}

void FurnaceGUI::prChop() {
  prUndoBegin();
  for (const PrNote& n:prSelNotes(true)) {
    PrTrack t=prTrack(n.chan);
    int end=prSpanEnd(t,n);
    for (int r=prSnapNext(n.row);r<end;r=prSnapNext(r)) {
      prSplitNote(t,r);
      if (!prSel.empty()) prSel.insert({n.chan,r});
    }
  }
  MARK_MODIFIED;
  prUndoEnd();
}

// join touching notes of the same pitch
void FurnaceGUI::prGlue() {
  std::vector<PrNote> notes=prSelNotes(true);
  int patLen=e->curSubSong->patLen;
  prUndoBegin();
  for (size_t i=1;i<notes.size();i++) {
    if (notes[i].chan!=notes[i-1].chan||notes[i].note()!=notes[i-1].note()||notes[i-1].end!=notes[i].row) continue;
    PrTrack t=prTrack(notes[i].chan);
    int r=notes[i].row;
    // the note would go missing where this pattern plays after another one
    if (r%patLen==0&&t.uses[t.ord[r/patLen]]>1) continue;
    t.set(r,DIV_PAT_NOTE,-1);
    t.set(r,DIV_PAT_INS,-1);
    prSel.erase({notes[i].chan,r});
  }
  MARK_MODIFIED;
  prUndoEnd();
}

void FurnaceGUI::drawPianoRollChannelPopup(int totalChans) {
  if (ImGui::BeginPopup("##prChPop")) {
    static const char* chTypeName[6]={"FM","Pulse","Noise","Wave","PCM","OP"};

    auto isBound=[&](int ch)->int {
      for (int gi=0;gi<(int)prPolyGroups.size();gi++)
        if (ch>=prPolyGroups[gi].from&&ch<=prPolyGroups[gi].to) return gi;
      return -1;
    };

    float btnSz=ImMax(26.0f*(float)dpiScale,ImGui::GetFrameHeight()*1.2f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(3.0f*(float)dpiScale,3.0f*(float)dpiScale));
    int prevChip=-1;
    int inRow=0;
    const int chPerRow=12;

    for (int ch=0;ch<totalChans;ch++) {
      int boundGi=isBound(ch);
      int chip=e->song.dispatchOfChan[ch];
      if (chip!=prevChip) {
        if (prevChip>=0) ImGui::NewLine();
        inRow=0;
        DivSystem sys=e->song.sysOfChan[ch];
        ImGui::TextColored(ImVec4(0.55f,0.78f,1.0f,0.9f),"%s",e->getSystemName(sys));
        prevChip=chip;
      } else if (inRow>0&&inRow%chPerRow==0) {
        ImGui::NewLine();
      } else {
        ImGui::SameLine(0,3.0f*(float)dpiScale);
      }

      int ct=ImClamp(e->getChannelType(ch),0,5);
      ImVec4 col=uiColors[GUI_COLOR_CHANNEL_FM+ct];
      bool isSel=(ch==prChan&&!prPolyEnabled);
      bool inGrp=(boundGi>=0);

      float br=isSel?col.x*0.65f:(inGrp?col.x*0.2f:col.x*0.22f);
      float bg=isSel?col.y*0.65f:(inGrp?col.y*0.2f:col.y*0.22f);
      float bb=isSel?col.z*0.65f:(inGrp?col.z*0.2f:col.z*0.22f);
      float ba=inGrp?0.4f:0.85f;
      ImGui::PushStyleColor(ImGuiCol_Button,    ImVec4(br,bg,bb,ba));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(ImMin(br+0.2f,1.0f),ImMin(bg+0.2f,1.0f),ImMin(bb+0.2f,1.0f),1.0f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(ImMin(br+0.35f,1.0f),ImMin(bg+0.35f,1.0f),ImMin(bb+0.35f,1.0f),1.0f));

      const char* sn=e->getChannelShortName(ch);
      bool clicked=ImGui::Button(fmt::sprintf("%s##cb%d",sn?sn:"?",ch).c_str(),ImVec2(btnSz,btnSz));
      ImGui::PopStyleColor(3);

      if (isSel) {
        ImVec2 rm=ImGui::GetItemRectMin(), rx=ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(rm,rx,IM_COL32(100,185,255,255),2.0f*(float)dpiScale,0,2.0f);
      }
      if (ImGui::IsItemHovered()) {
        if (inGrp) ImGui::SetTooltip("Ch %d: %s  [%s]\nIn poly group %d",ch+1,e->getChannelName(ch),chTypeName[ct],boundGi+1);
        else       ImGui::SetTooltip("Ch %d: %s  [%s]",ch+1,e->getChannelName(ch),chTypeName[ct]);
      }
      if (clicked) {
        prChan=ch; prChanEnd=ch; prPolyEnabled=false;
        prSel.clear();
        ImGui::CloseCurrentPopup();
      }
      inRow++;
    }
    ImGui::PopStyleVar();
    ImGui::NewLine();
    ImGui::Separator();
    ImGui::TextDisabled("  ");
    for (int i=0;i<6;i++) {
      ImGui::SameLine(0,5.0f*(float)dpiScale);
      ImGui::TextColored(uiColors[GUI_COLOR_CHANNEL_FM+i],"\xe2\x97\x8f %s",chTypeName[i]);
    }
    ImGui::EndPopup();
  }
}

void FurnaceGUI::drawPianoRollPolyPopup(int totalChans) {
  if (ImGui::BeginPopup("##prPolyPop")) {
    static const char* chTypeName2[6]={"FM","Pulse","Noise","Wave","PCM","OP"};

    auto isBound2=[&](int ch)->int {
      for (int gi=0;gi<(int)prPolyGroups.size();gi++)
        if (ch>=prPolyGroups[gi].from&&ch<=prPolyGroups[gi].to) return gi;
      return -1;
    };

    float btnSz=ImMax(26.0f*(float)dpiScale,ImGui::GetFrameHeight()*1.2f);
    float popW=ImMax(320.0f*(float)dpiScale,ImGui::GetContentRegionAvail().x);
    ImGui::Dummy(ImVec2(popW,0));

    ImGui::TextColored(ImVec4(0.55f,0.78f,1.0f,1.0f),"Polyphonic Groups");
    ImGui::SameLine();
    ImGui::TextDisabled(" — notes spread across voices in a group");
    ImGui::Separator();
    ImGui::Spacing();

    if (prPolyGroups.empty()) {
      ImGui::TextDisabled("No groups. Add one below.");
      ImGui::Spacing();
    } else {
      int toRemove=-1;
      for (int gi=0;gi<(int)prPolyGroups.size();gi++) {
        PrPolyGroup& g=prPolyGroups[gi];
        bool isActive=(prChan==g.from&&prChanEnd==g.to&&prPolyEnabled);
        ImGui::PushID(gi);

        if (isActive) {
          ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.1f,0.42f,0.75f,0.9f));
          ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.15f,0.52f,0.88f,1.0f));
          ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0.2f,0.6f,1.0f,1.0f));
        } else {
          ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.15f,0.2f,0.28f,0.8f));
          ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.22f,0.32f,0.45f,1.0f));
          ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0.28f,0.42f,0.6f,1.0f));
        }
        bool activate=ImGui::Button(isActive?"\xe2\x96\xba ON##act":"\xe2\x96\xba##act",ImVec2(isActive?50.0f*(float)dpiScale:32.0f*(float)dpiScale,btnSz));
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(isActive?"Poly active on this group\nClick to deactivate":"Click to activate this group for polyphony");
        if (activate) {
          if (isActive) { prPolyEnabled=false; }
          else { prChan=g.from; prChanEnd=g.to; prPolyEnabled=true; prSel.clear(); }
        }

        ImGui::SameLine(0,4.0f*(float)dpiScale);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(2.0f*(float)dpiScale,2.0f*(float)dpiScale));
        for (int ch=g.from;ch<=g.to;ch++) {
          int ct=ImClamp(e->getChannelType(ch),0,5);
          ImVec4 col=uiColors[GUI_COLOR_CHANNEL_FM+ct];
          ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(col.x*0.4f,col.y*0.4f,col.z*0.4f,0.9f));
          ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(col.x*0.6f,col.y*0.6f,col.z*0.6f,1.0f));
          ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(col.x*0.75f,col.y*0.75f,col.z*0.75f,1.0f));
          const char* sn=e->getChannelShortName(ch);
          ImGui::Button(fmt::sprintf("%s##pgch%d",sn?sn:"?",ch).c_str(),ImVec2(btnSz,btnSz));
          if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ch %d: %s  [%s]",ch+1,e->getChannelName(ch),chTypeName2[ct]);
          ImGui::PopStyleColor(3);
          ImGui::SameLine(0,2.0f*(float)dpiScale);
        }
        ImGui::PopStyleVar();
        ImGui::TextDisabled("(%d voices)",g.to-g.from+1);
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.4f,0.1f,0.1f,0.7f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.7f,0.15f,0.15f,1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0.85f,0.25f,0.25f,1.0f));
        if (ImGui::SmallButton("Remove##rm")) toRemove=gi;
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove this poly group");
        ImGui::PopID();
        ImGui::Spacing();
      }
      if (toRemove>=0) {
        if (prChan==prPolyGroups[toRemove].from&&prChanEnd==prPolyGroups[toRemove].to)
          { prChanEnd=prChan; prPolyEnabled=false; }
        prPolyGroups.erase(prPolyGroups.begin()+toRemove);
        prPolyCommit(&e->song);
      }
    }

    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.55f,0.78f,1.0f,0.85f),"New Group");
    ImGui::Spacing();

    if (prNewGrpFrom<0||prNewGrpFrom>=totalChans) prNewGrpFrom=0;
    if (prNewGrpTo<prNewGrpFrom||prNewGrpTo>=totalChans) prNewGrpTo=prNewGrpFrom;

    ImGui::Text("From:"); ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f*(float)dpiScale);
    if (ImGui::BeginCombo("##ngFrom",fmt::sprintf("Ch %d: %s",prNewGrpFrom+1,e->getChannelName(prNewGrpFrom)).c_str())) {
      for (int ch=0;ch<totalChans;ch++) {
        if (ImGui::Selectable(fmt::sprintf("Ch %d: %s",ch+1,e->getChannelName(ch)).c_str(),ch==prNewGrpFrom)) {
          prNewGrpFrom=ch; if (prNewGrpTo<prNewGrpFrom) prNewGrpTo=prNewGrpFrom;
        }
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::Text("To:"); ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f*(float)dpiScale);
    if (ImGui::BeginCombo("##ngTo",fmt::sprintf("Ch %d: %s",prNewGrpTo+1,e->getChannelName(prNewGrpTo)).c_str())) {
      for (int ch=prNewGrpFrom;ch<totalChans;ch++) {
        if (ImGui::Selectable(fmt::sprintf("Ch %d: %s",ch+1,e->getChannelName(ch)).c_str(),ch==prNewGrpTo))
          prNewGrpTo=ch;
      }
      ImGui::EndCombo();
    }

    bool canAdd=(prNewGrpTo>prNewGrpFrom);
    String addErr;
    if (canAdd) {
      int refChip=e->song.dispatchOfChan[prNewGrpFrom];
      int refType=e->getChannelType(prNewGrpFrom);
      for (int ch=prNewGrpFrom+1;ch<=prNewGrpTo&&canAdd;ch++) {
        if (e->song.dispatchOfChan[ch]!=refChip) { canAdd=false; addErr="Channels span multiple chips"; }
        else if (e->getChannelType(ch)!=refType) { canAdd=false; addErr="Mixed channel types (e.g. FM + noise)"; }
        else if (isBound2(ch)>=0)                { canAdd=false; addErr=fmt::sprintf("Ch %d already in a group",ch+1); }
      }
      if (isBound2(prNewGrpFrom)>=0) { canAdd=false; addErr=fmt::sprintf("Ch %d already in a group",prNewGrpFrom+1); }
    } else if (prNewGrpTo==prNewGrpFrom) {
      addErr="Need at least 2 channels";
    }

    ImGui::Spacing();
    if (!canAdd) {
      ImGui::TextColored(ImVec4(0.9f,0.5f,0.3f,0.9f),"%s",addErr.empty()?"Select a range above":addErr.c_str());
    } else {
      int voices=prNewGrpTo-prNewGrpFrom+1;
      int ct=ImClamp(e->getChannelType(prNewGrpFrom),0,5);
      ImGui::TextColored(ImVec4(0.5f,0.9f,0.5f,0.9f),"%d %s voices: Ch%d - Ch%d",voices,chTypeName2[ct],prNewGrpFrom+1,prNewGrpTo+1);
    }
    ImGui::Spacing();

    if (!canAdd) ImGui::BeginDisabled();
    if (ImGui::Button("Add Group##prAddGrp")) {
      PrPolyGroup ng={prNewGrpFrom,prNewGrpTo};
      prPolyGroups.push_back(ng);
      prChan=ng.from; prChanEnd=ng.to; prPolyEnabled=true;
      prSel.clear();
      prPolyCommit(&e->song);
    }
    if (ImGui::IsItemHovered()&&canAdd)
      ImGui::SetTooltip("Add Ch%d-Ch%d as a poly group and activate it",prNewGrpFrom+1,prNewGrpTo+1);
    if (!canAdd) ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::TextDisabled("Groups are saved automatically with the module.");

    ImGui::EndPopup();
  }
}

void FurnaceGUI::drawPianoRollMenu() {
  if (!ImGui::BeginPopup("##prMenu")) return;
  if (ImGui::IsKeyPressed(ImGuiKey_Escape,false)) ImGui::CloseCurrentPopup();
  bool sel=!prSel.empty();
  if (ImGui::BeginMenu(_("Edit"))) {
    if (ImGui::MenuItem(_("Undo"),"Ctrl+Z")) doUndo();
    if (ImGui::MenuItem(_("Redo"),"Ctrl+Y")) doRedo();
    ImGui::Separator();
    if (ImGui::MenuItem(_("Cut"),"Ctrl+X",false,sel)) { prCopySel(); prDeleteSel(); }
    if (ImGui::MenuItem(_("Copy"),"Ctrl+C",false,sel)) prCopySel();
    if (ImGui::MenuItem(_("Paste"),"Ctrl+V",false,!prClipboard.empty())) prPaste(prCursorRow());
    if (ImGui::MenuItem(_("Duplicate"),"Ctrl+B",false,sel)) prDuplicate();
    if (ImGui::MenuItem(_("Delete"),"Delete",false,sel)) prDeleteSel();
    ImGui::Separator();
    bool shared=false;
    for (int ch=prChan;ch<=prLastChan();ch++) {
      PrTrack t=prTrack(ch);
      if (prEditOrd<e->curSubSong->ordersLen&&t.uses[t.ord[prEditOrd]]>1) shared=true;
    }
    if (ImGui::MenuItem(_("Make pattern unique"),NULL,false,shared)) prMakeUnique();
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(_("Tools"))) {
    if (ImGui::MenuItem(_("Quantize"),"Ctrl+Q")) prQuantize();
    if (ImGui::MenuItem(_("Legato"),"Ctrl+L")) prLegato();
    if (ImGui::MenuItem(_("Chop"),"Ctrl+U")) prChop();
    if (ImGui::MenuItem(_("Glue"),"Ctrl+G")) prGlue();
    ImGui::Separator();
    if (ImGui::MenuItem(_("Semitone up"),"Shift+Up")) prShift(0,1);
    if (ImGui::MenuItem(_("Semitone down"),"Shift+Down")) prShift(0,-1);
    if (ImGui::MenuItem(_("Octave up"),"Ctrl+Up")) prShift(0,12);
    if (ImGui::MenuItem(_("Octave down"),"Ctrl+Down")) prShift(0,-12);
    ImGui::Separator();
    if (ImGui::BeginMenu(_("Insert at cursor"))) {
      static const short what[3]={DIV_NOTE_OFF,DIV_NOTE_REL,DIV_MACRO_REL};
      const char* name[3]={_("Note off"),_("Note release"),_("Macro release")};
      for (int i=0;i<3;i++) {
        if (!ImGui::MenuItem(name[i])) continue;
        prUndoBegin();
        prTrack(prChan).set(prCursorRow(),DIV_PAT_NOTE,what[i]);
        prUndoEnd(); MARK_MODIFIED;
      }
      ImGui::EndMenu();
    }
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(_("Select"))) {
    if (ImGui::MenuItem(_("Select all"),"Ctrl+A")) prSelectAll();
    if (ImGui::MenuItem(_("Deselect"),"Ctrl+D",false,sel)) prSel.clear();
    if (ImGui::MenuItem(_("Invert selection"),"Shift+I")) prInvertSel();
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(_("View"))) {
    ImGui::MenuItem(_("Ghost channels"),NULL,&prShowAllChans);
    ImGui::MenuItem(_("Follow playback"),NULL,&prFollow);
    ImGui::MenuItem(_("All effect lanes"),NULL,&prFxStack);
    ImGui::MenuItem(_("Pitch curve"),NULL,&prShowPitchSlide);
    ImGui::MenuItem(_("Volume on notes"),NULL,&prShowVolBars);
    ImGui::MenuItem(_("Color by instrument"),NULL,&prColorByIns);
    ImGui::MenuItem(_("Note info"),NULL,&prNoteTooltip);
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(_("Scale"))) {
    static const char* scales[]={"Off","Major","Minor","Dorian","Phrygian","Lydian","Major pentatonic","Minor pentatonic","Harmonic minor","Harmonic major","Whole tone"};
    static const char* roots[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    if (ImGui::BeginMenu(_("Root"),prScaleType>0)) {
      for (int i=0;i<12;i++) if (ImGui::MenuItem(roots[i],NULL,prScaleRoot==i)) prScaleRoot=i;
      ImGui::EndMenu();
    }
    ImGui::Separator();
    for (int i=0;i<11;i++) if (ImGui::MenuItem(scales[i],NULL,prScaleType==i)) prScaleType=i;
    ImGui::EndMenu();
  }
  ImGui::Separator();
  if (ImGui::MenuItem(_("Help"),"F1")) prKbdShowConfig=!prKbdShowConfig;
  ImGui::EndPopup();
}

void FurnaceGUI::prInvertSel() {
  // within the pattern, unless the selection goes further
  std::set<std::pair<int,int>> old=prSel;
  prSel=prPatternNotes();
  for (const std::pair<int,int>& i:old) {
    if (prSel.count(i)) continue;
    prSelectArea(0,e->curSubSong->patLen*e->curSubSong->ordersLen-1,0,179);
    break;
  }
  for (const std::pair<int,int>& i:old) prSel.erase(i);
}

// double-click on a note
void FurnaceGUI::drawPianoRollProps(int volMax) {
  if (prOpenProps) {
    prOpenProps=false;
    ImGui::OpenPopup("##prProps");
  }
  if (!ImGui::BeginPopup("##prProps")) return;
  int patLen=e->curSubSong->patLen;
  PrTrack t=prTrack(ImClamp(prPropChan,0,e->getTotalChannelCount()-1));
  int row=prPropRow;
  if (row<0||row>=t.len||!prIsNote(t.get(row)[DIV_PAT_NOTE])) {
    ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape,false)) ImGui::CloseCurrentPopup();
  int end=prNoteEnd(t,row);
  auto undo=[&]() {
    if (ImGui::IsItemActivated()) prUndoBegin();
    if (ImGui::IsItemDeactivated()) prUndoEnd();
  };
  ImGui::PushItemWidth(220.0f*dpiScale);
  int v=t.get(row)[DIV_PAT_NOTE];
  bool ch=ImGui::SliderInt(_("Note"),&v,0,179,noteNames[v],ImGuiSliderFlags_AlwaysClamp|ImGuiSliderFlags_NoInput);
  undo();
  if (ch) { t.set(row,DIV_PAT_NOTE,(short)v); MARK_MODIFIED; }

  v=t.get(row)[DIV_PAT_VOL];
  ch=ImGui::SliderInt(_("Volume"),&v,-1,volMax,(v<0)?_("not set"):"%d",ImGuiSliderFlags_AlwaysClamp);
  undo();
  if (ch) { t.set(row,DIV_PAT_VOL,(short)v); MARK_MODIFIED; }

  v=end-row;
  ch=ImGui::SliderInt(_("Length"),&v,1,ImMin(ImMax(patLen,end-row),t.len-row),"%d",ImGuiSliderFlags_AlwaysClamp);
  undo();
  if (ch) { end=prSetLength(t,row,v); prPaintLen=end-row; MARK_MODIFIED; }

  short ins=t.get(row)[DIV_PAT_INS];
  String insName=_("not set");
  if (ins>=0) insName=(ins<(int)e->song.ins.size())?fmt::sprintf("%.2X: %s",ins,e->song.ins[ins]->name):fmt::sprintf("%.2X",ins);
  if (ImGui::BeginCombo(_("Instrument"),insName.c_str())) {
    for (int i=0;i<(int)e->song.ins.size();i++) {
      if (ImGui::Selectable(fmt::sprintf("%.2X: %s",i,e->song.ins[i]->name).c_str(),ins==i)) {
        prUndoBegin();
        t.set(row,DIV_PAT_INS,(short)i);
        prUndoEnd(); MARK_MODIFIED;
      }
    }
    ImGui::EndCombo();
  }
  if (end<t.len&&prIsSpecial(t.get(end)[DIV_PAT_NOTE])) {
    static const short what[3]={DIV_NOTE_OFF,DIV_NOTE_REL,DIV_MACRO_REL};
    const char* name[3]={_("Note off"),_("Note release"),_("Macro release")};
    int cur=(t.get(end)[DIV_PAT_NOTE]==DIV_NOTE_OFF)?0:(t.get(end)[DIV_PAT_NOTE]==DIV_NOTE_REL)?1:2;
    if (ImGui::Combo(_("Ends with"),&cur,name,3)) {
      prUndoBegin();
      t.set(end,DIV_PAT_NOTE,what[cur]);
      prUndoEnd(); MARK_MODIFIED;
    }
  }
  ImGui::PopItemWidth();
  ImGui::EndPopup();
}

// keys the piano roll takes over from the global shortcuts while it has focus
bool FurnaceGUI::prKeyDown(int mapped, bool repeat) {
  if (!prFocused) return false;
  int key=mapped&FURK_MASK;
  unsigned int mod=(unsigned int)mapped&(~FURK_MASK);
  bool ctrl=(mod==FURKMOD_CTRL), shift=(mod==FURKMOD_SHIFT);
  auto nudge=[&](int k) {
    if (!shift&&!ctrl) return false;
    if (k==SDLK_UP) prShift(0,shift?1:12);
    else if (k==SDLK_DOWN) prShift(0,shift?-1:-12);
    else if (shift&&k==SDLK_LEFT) prShift(-prSnapRows(),0);
    else if (shift&&k==SDLK_RIGHT) prShift(prSnapRows(),0);
    else return false;
    return true;
  };
  if (prDrag!=PR_NONE||prUndoOrd>=0) return key!=SDLK_LCTRL&&key!=SDLK_LSHIFT;
  if (nudge(key)) return true;
  if (repeat) return false;
  if (ctrl) {
    bool fx=(prFxSelR0>=0);
    switch (key) {
      case SDLK_a: prSelectAll(); return true;
      case SDLK_d: prSel.clear(); prFxSelR0=prFxSelR1=-1; return true;
      case SDLK_c: if (fx) prFxCopy(); else prCopySel(); return true;
      case SDLK_x: if (fx) { prFxCopy(); prFxDelete(); } else { prCopySel(); prDeleteSel(); } return true;
      case SDLK_v:
        if (prClipIsFx) prFxPaste(); else prPaste(prCursorRow());
        return true;
      case SDLK_b: prDuplicate(); return true;
      case SDLK_q: prQuantize(); return true;
      case SDLK_l: prLegato(); return true;
      case SDLK_u: prChop(); return true;
      case SDLK_g: prGlue(); return true;
    }
    return false;
  }
  if (shift&&key==SDLK_i) { prInvertSel(); return true; }
  if (mod!=0) return false;
  switch (key) {
    case SDLK_p: prTool=PR_TOOL_DRAW; return true;
    case SDLK_b: prTool=PR_TOOL_PAINT; return true;
    case SDLK_d: prTool=PR_TOOL_DELETE; return true;
    case SDLK_c: prTool=PR_TOOL_SLICE; return true;
    case SDLK_e: prTool=PR_TOOL_SELECT; return true;
    case SDLK_z: prTool=PR_TOOL_ZOOM; return true;
    case SDLK_y: prTool=PR_TOOL_PLAY; return true;
    case SDLK_DELETE: if (prFxSelR0>=0) prFxDelete(); else prDeleteSel(); return true;
    case SDLK_PAGEUP: prZoom=ImClamp(prZoom*1.25f,0.125f,16.0f); return true;
    case SDLK_PAGEDOWN: prZoom=ImClamp(prZoom/1.25f,0.125f,16.0f); return true;
    case SDLK_SPACE: doAction(GUI_ACTION_PLAY_TOGGLE); return true;
    case SDLK_F1: prKbdShowConfig=!prKbdShowConfig; return true;
  }
  return false;
}

// menu, snap, tools, channel
void FurnaceGUI::drawPianoRollToolbar(int totalChans) {
  const float gap=2.0f*dpiScale, group=10.0f*dpiScale;
  if (ImGui::Button(ICON_FA_CARET_RIGHT "##prMenuB")) ImGui::OpenPopup("##prMenu");
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",_("Piano roll menu"));
  drawPianoRollMenu();

  ImGui::SameLine(0,group);
  static const int snaps[]={PR_SNAP_BAR,PR_SNAP_BEAT,16,12,8,6,4,3,2,1};
  auto snapName=[](int s) {
    if (s==PR_SNAP_BAR) return String(_("Bar"));
    if (s==PR_SNAP_BEAT) return String(_("Beat"));
    return (s==1)?String(_("1 row")):fmt::sprintf(_("%d rows"),s);
  };
  if (ImGui::Button(fmt::sprintf(ICON_FA_MAGNET " %s###prSnap",snapName(prSnap)).c_str())) ImGui::OpenPopup("##prSnapP");
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",_("Snap to grid\nHold Alt to ignore it"));
  if (ImGui::BeginPopup("##prSnapP")) {
    for (int i:snaps) if (ImGui::MenuItem(snapName(i).c_str(),NULL,prSnap==i)) prSnap=i;
    ImGui::EndPopup();
  }

  static const char* icons[]={ICON_FA_PENCIL,ICON_FA_PAINT_BRUSH,ICON_FA_BAN,ICON_FA_SCISSORS,ICON_FA_OBJECT_GROUP,ICON_FA_SEARCH,ICON_FA_VOLUME_UP};
  static const char* tips[]={"Draw (P)","Paint (B)","Delete (D)","Slice (C)","Select (E)","Zoom (Z)","Play from here (Y)"};
  for (int i=0;i<7;i++) {
    ImGui::SameLine(0,(i==0)?group:gap);
    pushToggleColors(prTool==i);
    ImGui::PushID(i);
    if (ImGui::Button(icons[i],ImVec2(ImGui::GetFrameHeight()*1.25f,0))) prTool=i;
    ImGui::PopID();
    popToggleColors();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",tips[i]);
  }

  ImGui::SameLine(0,group);
  if (ImGui::Button(fmt::sprintf("%s " ICON_FA_CARET_DOWN "###prChBtn",e->getChannelName(prChan)).c_str())) ImGui::OpenPopup("##prChPop");
  if (ImGui::IsItemHovered()) {
    int dw=-(int)ImGui::GetIO().MouseWheel;
    if (dw) { prChan=ImClamp(prChan+dw,0,totalChans-1); prChanEnd=prChan; prPolyEnabled=false; prSel.clear(); }
    ImGui::SetTooltip("%s",_("Channel\nScroll to change"));
  }
  drawPianoRollChannelPopup(totalChans);

  ImGui::SameLine(0,gap);
  pushToggleColors(prPolyEnabled);
  String polyLbl=prPolyEnabled?fmt::sprintf(_("Poly %d-%d###prPolyBtn"),prChan+1,prChanEnd+1):String(_("Poly###prPolyBtn"));
  if (ImGui::Button(polyLbl.c_str())) ImGui::OpenPopup("##prPolyPop");
  popToggleColors();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",_("Edit several channels as one, for chords"));
  drawPianoRollPolyPopup(totalChans);

  ImGui::SameLine(0,group);
  pushToggleColors(prShowAllChans);
  if (ImGui::Button(ICON_FA_CLONE "##prGhost")) prShowAllChans=!prShowAllChans;
  popToggleColors();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",_("Ghost channels"));
  ImGui::SameLine(0,gap);
  pushToggleColors(prFollow);
  if (ImGui::Button(ICON_FA_STEP_FORWARD "##prFollowB")) prFollow=!prFollow;
  popToggleColors();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",_("Follow playback"));

  if (prKbdShowConfig) {
    if (ImGui::Begin("Piano Roll Help##prKbdWin",&prKbdShowConfig,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoDocking)) {
      if (ImGui::IsWindowFocused()&&!ImGui::IsWindowAppearing()&&(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||ImGui::IsKeyPressed(ImGuiKey_F1,false))) prKbdShowConfig=false;
      static const char* help[][2]={
        {"Click empty space","Add a note, drag to move it"},
        {"Shift+click empty space","Add a note, drag to set its length"},
        {"Drag a note","Move"},
        {"Drag its right edge","Change length"},
        {"Shift+drag a note","Copy"},
        {"Right-click, right-drag","Delete"},
        {"Double-click a note","Note properties"},
        {"Ctrl+drag","Select (add Shift to extend)"},
        {"Ctrl+click a note","Select it (add Shift to add or remove)"},
        {"Alt","Ignore snap"},
        {"",""},
        {"Wheel, Shift+wheel","Scroll"},
        {"Ctrl+wheel, Page Up/Down","Zoom"},
        {"Alt+wheel","Note volume, or key height on empty space"},
        {"Middle-drag","Pan"},
        {"Ctrl+right-drag","Zoom to area"},
        {"Bar above the ruler","Drag to scroll, drag its ends to zoom"},
        {"Ruler click","Set the play position"},
        {"Ruler right-drag","Select the notes in that time"},
        {"",""},
        {"P B D C E Z Y","Draw, paint, delete, slice, select, zoom, play"},
        {"Space","Play / stop"},
        {"Shift+Up/Down, Ctrl+Up/Down","Semitone, octave"},
        {"Shift+Left/Right","Move by one snap step"},
        {"Ctrl+A, Ctrl+D, Shift+I","Select the pattern (again: the song), none, invert"},
        {"Ctrl+C, X, V, B","Copy, cut, paste at the cursor, duplicate"},
        {"Ctrl+Q, L, U, G","Quantize, legato, chop, glue"}
      };
      if (ImGui::BeginTable("##prHelpT",2)) {
        for (auto& i:help) {
          ImGui::TableNextRow();
          ImGui::TableNextColumn(); ImGui::TextUnformatted(i[0]);
          ImGui::TableNextColumn(); ImGui::TextUnformatted(i[1]);
        }
        ImGui::EndTable();
      }
      ImGui::TextDisabled("%s",_("Quantize, legato, chop, glue and nudging act on the whole pattern if nothing is selected."));
    }
    ImGui::End();
  }
}

// the whole song in one strip: drag to scroll, drag the ends to zoom
void FurnaceGUI::drawPianoRollOverview(float pianoW, float width, float height) {
  int patLen=e->curSubSong->patLen, ordersLen=e->curSubSong->ordersLen;
  float rows=(float)patLen*ordersLen;
  float dpi=dpiScale;
  float w=width-pianoW;
  ImGui::InvisibleButton("##prOver",ImVec2(width,height));
  ImVec2 p=ImGui::GetItemRectMin();
  p.x+=pianoW;
  ImDrawList* dl=ImGui::GetWindowDrawList();
  dl->AddRectFilled(p,ImVec2(p.x+w,p.y+height),ImGui::GetColorU32(uiColors[GUI_COLOR_PIANO_ROLL_BG]));
  ImU32 cn=ImGui::GetColorU32(uiColors[GUI_COLOR_PIANO_ROLL_NOTE]);
  PrTrack t=prTrack(prChan);
  for (int o=0;o<ordersLen;o++) {
    float ox=p.x+w*(float)o/(float)ordersLen;
    dl->AddLine(ImVec2(ox,p.y),ImVec2(ox,p.y+height),ImGui::GetColorU32(uiColors[GUI_COLOR_PIANO_ROLL_GRID]));
    DivPattern* pat=e->curPat[prChan].getPattern(e->curSubSong->orders.ord[prChan][o],false);
    int lo=179, hi=0;
    for (int r=0;r<patLen;r++) {
      short nv=pat->newData[r][DIV_PAT_NOTE];
      if (prIsNote(nv)) { lo=ImMin(lo,(int)nv); hi=ImMax(hi,(int)nv); }
    }
    lo=ImMin(lo,hi-24);
    for (int r=0;r<patLen;r++) {
      short nv=pat->newData[r][DIV_PAT_NOTE];
      if (!prIsNote(nv)) continue;
      float y=p.y+2.0f+(height-5.0f)*(float)(hi-nv)/(float)ImMax(hi-lo,1);
      float x=ox+w*(float)r/rows;
      dl->AddRectFilled(ImVec2(x,y),ImVec2(ImMax(x+w*(float)(prNoteEnd(t,o*patLen+r)-o*patLen-r)/rows,x+1.0f),y+1.5f*dpiScale),cn);
    }
  }
  float rowW=ImMax(12.0f*dpi*prZoom,1.0f);
  float a=prSyncScrollX/rowW, b=ImMin(a+w/rowW,rows);
  float xa=p.x+w*a/rows, xb=p.x+w*b/rows;
  if (e->isPlaying()) {
    float px=p.x+w*((float)playOrder*patLen+oldRow)/rows;
    dl->AddLine(ImVec2(px,p.y),ImVec2(px,p.y+height),ImGui::GetColorU32(uiColors[GUI_COLOR_PATTERN_PLAY_HEAD]),1.5f);
  }
  dl->AddRectFilled(ImVec2(xa,p.y),ImVec2(xb,p.y+height),IM_COL32(255,255,255,35),2.0f);
  dl->AddRect(ImVec2(xa,p.y),ImVec2(xb,p.y+height),IM_COL32(255,255,255,150),2.0f);

  float mx=ImGui::GetMousePos().x, grip=5.0f*dpiScale;
  int part=(fabsf(mx-xa)<grip)?1:(fabsf(mx-xb)<grip)?2:0;
  if (ImGui::IsItemActivated()) {
    prOverPart=part;
    // outside the handle: jump there first
    if (part==0&&(mx<xa||mx>xb)) prSyncScrollX=ImMax((mx-p.x)/w*rows*rowW-w*0.5f,0.0f);
  }
  if (ImGui::IsItemActive()) part=prOverPart;
  if ((ImGui::IsItemHovered()||ImGui::IsItemActive())&&part) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
  if (ImGui::IsItemActive()&&ImGui::GetIO().MouseDelta.x!=0.0f) {
    float at=ImClamp((mx-p.x)/w,0.0f,1.0f)*rows;
    if (part==0) prSyncScrollX=ImMax(prSyncScrollX+ImGui::GetIO().MouseDelta.x/w*rows*rowW,0.0f);
    else {
      if (part==1) a=ImMin(at,b-1.0f); else b=ImMax(at,a+1.0f);
      prZoom=ImClamp(w/((b-a)*12.0f*dpi),0.125f,16.0f);
      prPrevZoom=prZoom;
      prSyncScrollX=a*ImMax(12.0f*dpi*prZoom,1.0f);
    }
  }
}

// mouse in the note grid
void FurnaceGUI::prGridMouse(const PrGrid& g) {
  ImGuiIO& io=ImGui::GetIO();
  ImDrawList* dl=ImGui::GetWindowDrawList();
  ImVec2 mp=ImGui::GetMousePos();
  int patLen=g.patLen, len=g.patLen*g.ordersLen;
  bool lClick=g.hovered&&ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  bool rClick=g.hovered&&ImGui::IsMouseClicked(ImGuiMouseButton_Right);
  bool inKeys=(mp.x<g.x0+g.pianoW);
  int mnote=ImClamp(179-(int)floorf((mp.y-g.oy)/g.noteH),0,179);

  if (g.hovered&&ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) prDrag=(prDrag==PR_NONE)?PR_PAN:prDrag;
  if (prDrag==PR_NONE&&g.hovered&&inKeys) {
    ImGui::SetTooltip("%s",noteNames[mnote]);
    if (lClick) prDrag=PR_KEYS;
  }
  if (prDrag==PR_KEYS) {
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) prPreviewOn(prChan,-1,mnote);
    else { prPreviewOff(); prDrag=PR_NONE; }
    return;
  }
  if (prDrag==PR_PAN) {
    prPanDX-=io.MouseDelta.x;
    prPanDY-=io.MouseDelta.y;
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) prDrag=PR_NONE;
    return;
  }
  if (prDrag==PR_NONE&&(!g.hovered||inKeys)) return;

  float rowF=(mp.x-g.ox-g.pianoW)/g.rowW;
  int mrow=ImClamp((int)floorf(rowF),0,len-1);
  // a click makes the pattern under it the current one
  if (prDrag==PR_NONE&&(lClick||rClick)) prEditOrd=curOrder=mrow/patLen;
  int snap=prSnapRows();
  int srow=prSnapDown(mrow);
  float left=g.ox+g.pianoW;
  auto noteY=[&](int n) { return g.oy+(float)(179-n)*g.noteH; };

  int chan=prChan;
  int hit=(prDrag==PR_NONE)?prFindNote(mrow,mnote,chan):-1;
  PrNote under;
  bool edge=false;
  if (hit>=0) {
    under=prLiftNote(prTrack(chan),hit,chan);
    float w=(under.end-under.row)*g.rowW;
    edge=(mp.x>left+under.end*g.rowW-ImMin(7.0f*(float)dpiScale,w*0.35f));
  }
  bool editTool=(prTool==PR_TOOL_DRAW||prTool==PR_TOOL_PAINT||prTool==PR_TOOL_SELECT);

  auto startMove=[&](int kind) {
    prUndoBegin();
    prSaveRows();
    prDrag=kind;
    prDragMoved=false;
    prDragDR=prDragDN=prDragDL=0;
  };

  if (prDrag==PR_NONE) {
    if (hit>=0&&editTool&&!io.KeyCtrl) ImGui::SetMouseCursor(edge?ImGuiMouseCursor_ResizeEW:ImGuiMouseCursor_ResizeAll);
    if (hit>=0&&prNoteTooltip&&!lClick) {
      String t=fmt::sprintf(_("%s  length %d"),noteNames[mnote],under.end-under.row);
      if (under.rows[0][DIV_PAT_VOL]>=0) t+=fmt::sprintf(_("  volume %d"),under.rows[0][DIV_PAT_VOL]);
      short ins=under.rows[0][DIV_PAT_INS];
      if (ins>=0&&ins<(int)e->song.ins.size()) t+=fmt::sprintf("  %.2X: %s",ins,e->song.ins[ins]->name);
      ImGui::SetTooltip("%s",t.c_str());
    }
    if (hit<0&&(prTool==PR_TOOL_DRAW||prTool==PR_TOOL_PAINT)&&!io.KeyCtrl) {
      // where a click would put the note
      float hy=noteY(prSnapScale(mnote));
      dl->AddRectFilled(ImVec2(left+srow*g.rowW,hy),ImVec2(left+ImMin(srow+prPaintLen,len)*g.rowW,hy+g.noteH),IM_COL32(255,255,255,28));
    }
    if (hit>=0&&prTool==PR_TOOL_SLICE&&srow>hit) {
      dl->AddLine(ImVec2(left+srow*g.rowW,noteY(mnote)),ImVec2(left+srow*g.rowW,noteY(mnote)+g.noteH),IM_COL32(255,90,90,255),2.0f);
    }
    if (io.KeyAlt&&!io.KeyCtrl&&io.MouseWheel!=0.0f) {
      if (hit>=0) {
        // the group follows if the note is part of the selection
        int step=ImMax(g.volMax/32,1)*((io.MouseWheel>0.0f)?1:-1);
        std::vector<PrNote> notes=prSel.count({chan,hit})?prUnique(prSelNotes()):std::vector<PrNote>(1,under);
        prUndoBegin();
        for (const PrNote& n:notes) {
          int vol=n.rows[0][DIV_PAT_VOL];
          prTrack(n.chan).set(n.row,DIV_PAT_VOL,(short)ImClamp(((vol<0)?g.volMax:vol)+step,0,g.volMax));
        }
        prUndoEnd(); MARK_MODIFIED;
      } else {
        prNoteH=ImClamp(prNoteH*powf(1.15f,io.MouseWheel),3.0f,48.0f);
        prPanDY+=(mp.y-g.oy)*(prNoteH*(float)dpiScale/g.noteH-1.0f);
      }
    }

    if (lClick||rClick) {
      prFxSelR0=prFxSelR1=-1;
      prDragMouse=mp;
      prDragRowF=rowF;
      prDragNote=mnote;
      prDragButton=lClick?ImGuiMouseButton_Left:ImGuiMouseButton_Right;
    }
    if (lClick) {
      if (hit>=0) {
        prPaintLen=prSpanEnd(prTrack(chan),under)-under.row;
        if (under.rows[0][DIV_PAT_VOL]>=0) prPaintVol=under.rows[0][DIV_PAT_VOL];
      }
      if (io.KeyCtrl||(prTool==PR_TOOL_SELECT&&hit<0)) {
        prDrag=PR_SELECT;
        prDragMoved=false;
        if (!io.KeyShift) prSel.clear();
        prSelBase=prSel;
        prDragHit=(hit>=0)?std::make_pair(chan,hit):std::make_pair(-1,-1);
      } else if (prTool==PR_TOOL_ZOOM) {
        prDrag=PR_ZOOM;
      } else if (prTool==PR_TOOL_PLAY) {
        cursor.y=mrow%patLen;
        e->setOrder((unsigned char)prEditOrd);
        play(mrow%patLen);
      } else if (prTool==PR_TOOL_DELETE) {
        prUndoBegin();
        prDrag=PR_ERASE;
      } else if (prTool==PR_TOOL_SLICE) {
        if (hit>=0&&srow>hit) {
          prUndoBegin();
          prSplitNote(prTrack(chan),srow);
          prUndoEnd(); MARK_MODIFIED;
          if (prSel.count({chan,hit})) prSel.insert({chan,srow});
        }
      } else if (hit>=0) {
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)&&!edge) {
          prPropChan=chan;
          prPropRow=hit;
          prOpenProps=true;
        } else {
          bool inSel=prSel.count({chan,hit})>0;
          if (!inSel) prSel.clear();
          if (!inSel&&prTool==PR_TOOL_SELECT) { prSel.insert({chan,hit}); inSel=true; }
          prDragBuf=inSel?prSelNotes():std::vector<PrNote>(1,under);
          if (edge) {
            // the grabbed one first, for notes a repeated pattern has twice
            prDragBuf.insert(prDragBuf.begin(),under);
            prDragBuf=prUnique(prDragBuf);
          }
          prDragSel=inSel;
          prDragClone=io.KeyShift&&!edge;
          prDragRow=hit;
          prDragEnd=under.end;
          startMove(edge?PR_RESIZE:PR_MOVE);
          if (!edge) prPreviewOn(chan,hit,mnote);
        }
      } else {
        // new note
        int note=prSnapScale(mnote);
        int dur=ImClamp(prPaintLen,1,len-srow);
        chan=prFreeChan(srow,dur);
        prSel.clear();
        prDragChan=chan;
        prDragRow=srow;
        prPaintCell=0;
        int kind=(prTool==PR_TOOL_PAINT)?PR_PAINT:(io.KeyShift?PR_RESIZE:PR_PLACE);
        startMove(kind);
        prPlaceNote(prTrack(chan),srow,dur,note,(curIns>=0)?curIns:prevIns,(prPaintVol>=0)?ImMin(prPaintVol,g.volMax):g.volMax);
        MARK_MODIFIED;
        if (kind==PR_RESIZE) {
          prSaveRows();
          prDragBuf=std::vector<PrNote>(1,prLiftNote(prTrack(chan),srow,chan));
          prDragEnd=prDragBuf[0].end;
          prDragSel=false;
        }
        prPreviewOn(chan,srow,note);
      }
    } else if (rClick) {
      if (io.KeyCtrl) {
        prDrag=PR_ZOOM;
      } else if (prTool==PR_TOOL_ZOOM) {
        prZoom=ImClamp(prZoom/1.5f,0.125f,16.0f);
      } else {
        prUndoBegin();
        prDrag=PR_ERASE;
        // a note off or release line can be clicked away too
        int r=ImClamp((int)(rowF+0.5f),0,len-1);
        PrTrack t=prTrack(prChan);
        if (hit<0&&prIsSpecial(t.get(r)[DIV_PAT_NOTE])&&(r==0||prNoteAt(t,r-1)<0)&&fabsf(rowF-(float)r)*g.rowW<5.0f*dpiScale) { t.set(r,DIV_PAT_NOTE,-1); MARK_MODIFIED; }
      }
    }
    if (prDrag==PR_NONE) return;
  }

  bool down=ImGui::IsMouseDown(prDragButton);
  if (fabsf(mp.x-prDragMouse.x)+fabsf(mp.y-prDragMouse.y)>4.0f*dpiScale) prDragMoved=true;
  int ins=(curIns>=0)?curIns:prevIns;
  int vol=(prPaintVol>=0)?ImMin(prPaintVol,g.volMax):g.volMax;

  // keep going past the edge of the view
  if (down&&prDragMoved&&prDrag!=PR_ERASE&&prDrag!=PR_ZOOM) {
    float step=8.0f*dpiScale;
    if (mp.x>g.x1-4.0f&&rowF<(float)len) prPanDX+=step;
    if (mp.x<g.x0+g.pianoW&&rowF>0.0f) prPanDX-=step;
    if (mp.y>g.y1) prPanDY+=step;
    if (mp.y<g.y0) prPanDY-=step;
  }

  switch (prDrag) {
    case PR_PLACE: {
      if (!down||!prDragMoved) break;
      int dr=srow-prDragRow, dn=mnote-prDragNote;
      if (dr==prDragDR&&dn==prDragDN) break;
      prDragDR=dr; prDragDN=dn;
      int note=prSnapScale(mnote);
      prRestoreRows();
      prPlaceNote(prTrack(prDragChan),srow,ImMin(prPaintLen,len-srow),note,ins,vol);
      MARK_MODIFIED;
      prPreviewOn(prDragChan,srow,note);
      break;
    }
    case PR_MOVE: {
      if (!down||!prDragMoved) break;
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
      int dr=(int)floorf(rowF)-(int)floorf(prDragRowF), dn=mnote-prDragNote;
      if (dr!=0&&snap>1) dr=prSnapNear(ImClamp(prDragRow+dr,0,len-1))-prDragRow;
      if (io.KeyShift&&!prDragClone) { if (abs(dr)*g.rowW>abs(dn)*g.noteH) dn=0; else dr=0; }
      prClampMove(prDragBuf,dr,dn);
      if (dr==prDragDR&&dn==prDragDN) break;
      prDragDR=dr; prDragDN=dn;
      prRestoreRows();
      if (dr!=0||dn!=0) prMoveNotes(prDragBuf,dr,dn,prDragClone,dn!=0);
      if (prDragSel) prSelectNotes(prDragBuf,dr);
      prPreviewOn(prDragBuf[0].chan,prDragBuf[0].row+dr,prSnapScale(ImClamp(prDragNote+dn,0,179)));
      break;
    }
    case PR_RESIZE: {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
      if (!down||!prDragMoved) break;
      int end=ImMax(prSnapNext(mrow),prDragRow+1);
      int dl=end-prDragEnd;
      if (dl==prDragDL) break;
      prDragDL=dl;
      prRestoreRows();
      for (const PrNote& n:prDragBuf) {
        int got=prSetLength(prTrack(n.chan),n.row,ImMax(n.end-n.row+dl,1));
        if (n.row==prDragRow&&n.chan==prDragBuf[0].chan) prPaintLen=got-n.row;
      }
      MARK_MODIFIED;
      break;
    }
    case PR_PAINT: {
      if (!down) break;
      int step=(ImMax(prPaintLen,1)+snap-1)/snap*snap;
      int cell=(int)floorf((float)(mrow-prDragRow)/(float)step);
      int note=prSnapScale(mnote);
      while (cell!=prPaintCell) {
        prPaintCell+=(cell>prPaintCell)?1:-1;
        int r=prDragRow+prPaintCell*step;
        if (r<0||r>=len) continue;
        int ch=prFreeChan(r,1);
        prPlaceNote(prTrack(ch),r,prPaintLen,note,ins,vol);
        MARK_MODIFIED;
        prPreviewOn(ch,r,note);
      }
      break;
    }
    case PR_ERASE: {
      if (!down) break;
      // every cell between the last position and this one
      int r0=(int)floorf(prDragRowF), n0=prDragNote;
      int steps=ImMax(ImMax(abs(mrow-r0),abs(mnote-n0)),1);
      for (int i=0;i<=steps;i++) {
        int r=ImClamp(r0+(mrow-r0)*i/steps,0,len-1), n=n0+(mnote-n0)*i/steps, ch=prChan;
        int at=prFindNote(r,n,ch);
        if (at<0) continue;
        prSel.erase({ch,at});
        prEraseNotes({prLiftNote(prTrack(ch),at,ch)});
      }
      prDragRowF=(float)mrow;
      prDragNote=mnote;
      break;
    }
    case PR_SELECT:
    case PR_ZOOM: {
      int r0=ImClamp((int)floorf(ImMin(prDragRowF,rowF)),0,len-1), r1=ImClamp((int)floorf(ImMax(prDragRowF,rowF)),0,len-1);
      int nLo=ImMin(prDragNote,mnote), nHi=ImMax(prDragNote,mnote);
      if (prDragMoved&&prDrag==PR_SELECT) {
        prSel=prSelBase;
        prSelectArea(r0,r1,nLo,nHi);
      }
      if (prDragMoved&&down) {
        ImVec2 a(left+prDragRowF*g.rowW,noteY(prDragNote)+g.noteH*0.5f);
        ImVec2 lo(ImMin(a.x,mp.x),ImMin(a.y,mp.y)), hi(ImMax(a.x,mp.x),ImMax(a.y,mp.y));
        dl->AddRectFilled(lo,hi,prColorMulAlpha(uiColors[GUI_COLOR_PIANO_ROLL_SELECTION],0.6f));
        dl->AddRect(lo,hi,IM_COL32(255,255,255,170));
      }
      if (down) break;
      if (prDrag==PR_ZOOM) {
        if (prDragMoved) {
          float w=g.x1-g.x0-g.pianoW;
          prZoom=ImClamp(w/((float)(r1-r0+1)*12.0f*(float)dpiScale),0.125f,16.0f);
          prPrevZoom=prZoom;
          prSyncScrollX=(float)r0*ImMax(12.0f*(float)dpiScale*prZoom,1.0f);
          float h=g.y1-g.y0;
          prNoteH=ImClamp(h/((float)(nHi-nLo+1)*(float)dpiScale),3.0f,48.0f);
          prPanDY=((179.5f-(float)(nHi+nLo)*0.5f)*prNoteH*(float)dpiScale-h*0.5f)-(g.y0-g.oy);
        } else if (prDragButton==ImGuiMouseButton_Left) {
          prZoom=ImClamp(prZoom*1.5f,0.125f,16.0f);
        }
      } else if (!prDragMoved&&prDragHit.first>=0) {
        if (prSelBase.count(prDragHit)) prSel.erase(prDragHit); else prSel.insert(prDragHit);
      }
      break;
    }
    default:
      break;
  }
  if (!down) {
    prDrag=PR_NONE;
    prDragBuf.clear();
    prPreviewOff();
    prUndoEnd();
  }
}

void FurnaceGUI::drawPianoRoll() {
  prFocused=false;
  if (!pianoRollOpen) return;

  ImGui::SetNextWindowSizeConstraints(ImVec2(420*dpiScale,300*dpiScale),ImVec2(FLT_MAX,FLT_MAX));
  ImGui::SetNextWindowSize(ImVec2(1000.0f*dpiScale,640.0f*dpiScale),ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Piano Roll##pianoRoll",&pianoRollOpen,
      ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::End(); return;
  }

  if (settings.prFontScale!=1.0f) ImGui::SetWindowFontScale(settings.prFontScale);
  if (!e->curSubSong) { ImGui::Text("No song loaded."); ImGui::End(); return; }
  int totalChans=e->getTotalChannelCount();
  if (totalChans<=0) { ImGui::Text("No channels."); ImGui::End(); return; }
  if (prChan<0||prChan>=totalChans) prChan=0;
  if (prChanEnd<prChan||prChanEnd>=totalChans) prChanEnd=prChan;
  if (prPolyEnabled&&prChanEnd<=prChan) prPolyEnabled=false;
  if (prChan!=prLastScrollChan) { prLastScrollChan=prChan; prScrollInit=false; }

  {
    String curMarker=prPolyExtractMarker(e->song.notes);
    if (curMarker!=prPolyMarkerCache) {
      prPolyMarkerCache=curMarker;
      prPolyDeserialize(&e->song);
      prPolyEnabled=false;
    }
  }

  prFocused=ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)&&!ImGui::GetIO().WantTextInput;
  drawPianoRollToolbar(totalChans);

  float availH=ImGui::GetContentRegionAvail().y;
  float availW=ImGui::GetContentRegionAvail().x;

  const float noteH=ImMax(prNoteH*(float)dpiScale,2.0f);
  const float rowW=ImMax(12.0f*(float)dpiScale*prZoom,1.0f);
  const int   NOTES=180;
  const float pianoW=56.0f*(float)dpiScale;
  const float timelineH=20.0f*(float)dpiScale;
  const float overviewH=16.0f*(float)dpiScale;
  const float splitterH=6.0f*(float)dpiScale;
  const float effectLaneH=ImMax(prEffectLaneH*(float)dpiScale,40.0f*(float)dpiScale);
  const float noteAreaH=ImMax(availH-overviewH-timelineH-splitterH-effectLaneH-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemSpacing.y*5.0f,60.0f*(float)dpiScale);
  const float noteAreaW=availW;
  const float totalH=NOTES*noteH;

  // a drag stays in the order it began in while the song plays on
  bool prBusy=(prUndoOrd>=0||prDrag!=PR_NONE);
  if (e->isPlaying()&&prFollow&&!prBusy&&playOrder>=0&&playOrder<e->curSubSong->ordersLen)
    curOrder=playOrder;

  int ord=prBusy?prEditOrd:curOrder;
  if (ord<0) ord=0;
  if (ord>=e->curSubSong->ordersLen) ord=e->curSubSong->ordersLen-1;
  if (ord<0) { ImGui::Text("No orders."); ImGui::End(); return; }
  prEditOrd=ord;

  int sub=(int)e->getCurrentSubSong();
  if (!prBusy&&(prSelChan!=prChan||prSelSub!=sub||prSelPatLen!=e->curSubSong->patLen||prSelOrders!=e->curSubSong->ordersLen)) {
    prSel.clear();
    prSelChan=prChan;
    prSelSub=sub;
    prSelPatLen=e->curSubSong->patLen;
    prSelOrders=e->curSubSong->ordersLen;
  }

  int patIdx=e->curSubSong->orders.ord[prChan][ord];
  DivPattern* pat=e->curPat[prChan].getPattern(patIdx,true);
  if (!pat) { ImGui::Text("Pattern unavailable."); ImGui::End(); return; }

  int patLen=e->curSubSong->patLen;
  if (patLen<=0) { ImGui::Text("Pattern is empty."); ImGui::End(); return; }
  int volMax=e->getMaxVolumeChan(prChan);
  if (volMax<=0) volMax=0xff;

  const float totalW=(float)patLen*rowW;
  const PrTrack rollTrack=prTrack(prChan);

  int ordersLen=e->curSubSong->ordersLen;
  const float allW=totalW*(float)ordersLen;

  ImU32 cKeyW    =ImGui::ColorConvertFloat4ToU32(uiColors[GUI_COLOR_PIANO_ROLL_KEY_WHITE]);
  ImU32 cKeyB    =ImGui::ColorConvertFloat4ToU32(uiColors[GUI_COLOR_PIANO_ROLL_KEY_BLACK]);
  ImU32 cKeyBrd  =ImGui::ColorConvertFloat4ToU32(uiColors[GUI_COLOR_PIANO_ROLL_KEY_BORDER]);
  ImU32 cGrid    =ImGui::ColorConvertFloat4ToU32(uiColors[GUI_COLOR_PIANO_ROLL_GRID]);
  ImU32 cGridHi1 =ImGui::ColorConvertFloat4ToU32(uiColors[GUI_COLOR_PIANO_ROLL_GRID_HI1]);
  ImU32 cGridHi2 =ImGui::ColorConvertFloat4ToU32(uiColors[GUI_COLOR_PIANO_ROLL_GRID_HI2]);
  ImVec4 cNote4  =uiColors[GUI_COLOR_PIANO_ROLL_NOTE];
  ImU32 cHead    =ImGui::ColorConvertFloat4ToU32(uiColors[GUI_COLOR_PATTERN_PLAY_HEAD]);
  int hiA=ImMax((int)e->curSubSong->hilightA,1);
  int hiB=ImMax((int)e->curSubSong->hilightB,1);

  bool isPlaying=e->isPlaying();
  if (isPlaying&&!prWasPlaying) {

    float absX=pianoW+(float)ord*totalW+oldRow*rowW;
    prSyncScrollX=ImMax(absX-noteAreaW*prFollowOffset,0.0f);
    prFollowScrollTarget=prSyncScrollX;
  }
  prWasPlaying=isPlaying;

  if (isPlaying&&prFollow&&!prBusy) {
    float absX=pianoW+(float)ord*totalW+oldRow*rowW;
    float target=ImMax(absX-noteAreaW*prFollowOffset,0.0f);
    if (prFollowScrollTarget<0.0f||fabsf(target-prFollowScrollTarget)>=rowW*0.5f) {
      prFollowScrollTarget=target;
      prSyncScrollX=target;
    }
  } else {
    prFollowScrollTarget=-1.0f;
  }
  bool mouseIn=ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
  if (mouseIn&&ImGui::GetIO().KeyCtrl&&!ImGui::GetIO().KeyShift) {
    float wh=ImGui::GetIO().MouseWheel;
    if (wh!=0.0f) prZoom=ImClamp(prZoom*powf(1.18f,wh),0.125f,16.0f);
  }
  // zoom around the mouse, or the cursor row if it is elsewhere
  if (prZoom!=prPrevZoom&&prPrevZoom>0.0f&&!(isPlaying&&prFollow)) {
    float rowOld=ImMax(12.0f*(float)dpiScale*prPrevZoom,1.0f);
    float rowNew=ImMax(12.0f*(float)dpiScale*prZoom,1.0f);
    float at=ImGui::GetMousePos().x-ImGui::GetCursorScreenPos().x-pianoW;
    if (!mouseIn||at<0.0f) at=((float)ord*patLen+(float)cursor.y)*rowOld-prSyncScrollX;
    prSyncScrollX=ImMax((prSyncScrollX+at)/rowOld*rowNew-at,0.0f);
  }
  prPrevZoom=prZoom;

  if (!isPlaying||!prFollow||prBusy) {
    if (prPanDX!=0.0f) {
      prSyncScrollX=ImMax(prSyncScrollX+prPanDX,0.0f);
    }
    float hDelta=ImGui::GetIO().MouseWheelH;
    if (!mouseIn) hDelta=0.0f;
    if (mouseIn&&ImGui::GetIO().KeyShift&&!ImGui::GetIO().KeyCtrl) {
      hDelta+=ImGui::GetIO().MouseWheel;
    }
    if (hDelta!=0.0f) {
      prSyncScrollX=ImMax(prSyncScrollX-hDelta*rowW*3.0f,0.0f);
    }
  }
  prPanDX=0.0f;
  prSyncScrollX=ImClamp(prSyncScrollX,0.0f,ImMax(allW-1.0f,0.0f));

  drawPianoRollOverview(pianoW,noteAreaW,overviewH);

  ImGui::SetNextWindowContentSize(ImVec2(pianoW+allW,timelineH));
  if (ImGui::BeginChild("##prTL",ImVec2(noteAreaW,timelineH),false,
      ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
    if (settings.prFontScale!=1.0f) ImGui::SetWindowFontScale(settings.prFontScale);
    ImGui::SetScrollX(prSyncScrollX);
    // intended scroll (see grid) to avoid playhead jitter
    float tlSX=prSyncScrollX;
    {
      float maxSX=ImGui::GetScrollMaxX();
      if (maxSX>0.0f&&tlSX>maxSX) tlSX=maxSX;
    }
    ImDrawList* dl=ImGui::GetWindowDrawList();
    ImVec2 twp=ImGui::GetWindowPos();
    float ox=twp.x-tlSX;
    float vx0=twp.x, vx1=twp.x+noteAreaW;
    dl->AddRectFilled(twp,ImVec2(twp.x+noteAreaW,twp.y+timelineH),
      prColorMulAlpha(uiColors[GUI_COLOR_PIANO_ROLL_BG],1.5f));
    dl->AddRectFilled(twp,ImVec2(twp.x+pianoW,twp.y+timelineH),
      prColorMulAlpha(uiColors[GUI_COLOR_PIANO_ROLL_BG],2.0f));
    {
      char maxLbl[12]; snprintf(maxLbl,sizeof(maxLbl),"%d",patLen-1);
      float maxLblW=ImGui::CalcTextSize(maxLbl).x+3;
      int lblStep=1;
      while (lblStep*rowW<maxLblW&&lblStep<patLen) lblStep++;
      if (lblStep>1&&hiA>1) lblStep=((lblStep+hiA-1)/hiA)*hiA;
      for (int vi=0;vi<ordersLen;vi++) {
        float oBase=ox+pianoW+vi*totalW;
        if (oBase+totalW<vx0||oBase>vx1) continue;
        bool isCur=(vi==ord);
        for (int r=0;r<patLen;r++) {
          float rx=oBase+r*rowW;
          if (rx+rowW<vx0||rx>vx1) continue;
          ImU32 gc=(r%hiB==0)?cGridHi2:(r%hiA==0)?cGridHi1:cGrid;
          if (!isCur) { ImU32 a=(gc>>24)&0xFF; gc=(gc&0x00FFFFFF)|((ImU32)(a*0.5f)<<24); }
          dl->AddLine(ImVec2(rx,twp.y),ImVec2(rx,twp.y+timelineH),gc);
          if (isCur&&(r%lblStep==0)&&rx>=twp.x+pianoW-1)
            dl->AddText(ImVec2(rx+2,twp.y+1),IM_COL32(180,180,180,200),fmt::sprintf("%d",r).c_str());
        }
        dl->AddLine(ImVec2(oBase,twp.y),ImVec2(oBase,twp.y+timelineH),IM_COL32(255,255,255,isCur?80:40),2.0f);
        String olbl=fmt::sprintf("ORD %02X",vi);
        int uses=rollTrack.uses[rollTrack.ord[vi]];
        if (uses>1) olbl+=fmt::sprintf(_(" (used %dx)"),uses);
        ImVec2 osz=ImGui::CalcTextSize(olbl.c_str());
        float olx=oBase+4, oly=twp.y+2;
        dl->AddRectFilled(ImVec2(olx-1,oly-1),ImVec2(olx+osz.x+2,oly+osz.y+1),
          prColorMulAlpha(uiColors[GUI_COLOR_PIANO_ROLL_BG],2.0f));
        dl->AddText(ImVec2(olx,oly),isCur?IM_COL32(200,200,200,230):IM_COL32(140,140,140,160),olbl.c_str());
      }
    }
    if (e->isPlaying()) {
      float phx=ox+pianoW+(float)playOrder*totalW+oldRow*rowW;
      dl->AddLine(ImVec2(phx,twp.y),ImVec2(phx,twp.y+timelineH),cHead,2.0f);
    }
    {
      float cxl=ox+pianoW+(float)ord*totalW+cursor.y*rowW;
      dl->AddRectFilled(ImVec2(cxl,twp.y),ImVec2(cxl+2,twp.y+timelineH),IM_COL32(255,255,100,200));
    }
    dl->AddLine(ImVec2(twp.x,twp.y+timelineH-1),ImVec2(twp.x+noteAreaW,twp.y+timelineH-1),cKeyBrd);
    ImGui::SetCursorPos(ImVec2(0,0));
    ImGui::InvisibleButton("##prSeek",ImVec2(pianoW+allW,timelineH),ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight);
    if (ImGui::IsItemHovered()||ImGui::IsItemActive()) {
      float lx=ImGui::GetMousePos().x-twp.x+tlSX;
      if (lx>=pianoW) {
        int absRow=(int)((lx-pianoW)/rowW);
        int seekOrd=ImClamp(absRow/patLen,0,ordersLen-1);
        int seekRow=ImClamp(absRow%patLen,0,patLen-1);
        if (prDrag==PR_NONE) {
          String tip=fmt::sprintf(_("Order %.2X  row %d"),seekOrd,seekRow);
          if (rollTrack.uses[rollTrack.ord[seekOrd]]>1) tip+=_("\nThis pattern plays more than once. Edits show up everywhere it does.");
          ImGui::SetTooltip("%s",tip.c_str());
          if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)||(ImGui::GetIO().KeyCtrl&&ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
            prDrag=PR_TIME;
            prDragButton=ImGui::IsMouseClicked(ImGuiMouseButton_Right)?ImGuiMouseButton_Right:ImGuiMouseButton_Left;
            curOrder=prEditOrd=ord=seekOrd;
            prDragRow=seekOrd*patLen+seekRow;
          } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            cursor.y=seekRow;
            curOrder=seekOrd;
            e->seekTo((unsigned char)seekOrd,seekRow);
          }
        }
      }
    }
    if (prDrag==PR_TIME) {
      int at=ImClamp((int)((ImGui::GetMousePos().x-ox-pianoW)/rowW),0,patLen*ordersLen-1);
      int r0=prSnapDown(ImMin(prDragRow,at)), r1=prSnapNext(ImMax(prDragRow,at))-1;
      prSel.clear();
      prSelectArea(r0,r1,0,179);
      float bx=ox+pianoW;
      dl->AddRectFilled(ImVec2(bx+r0*rowW,twp.y),ImVec2(bx+(r1+1)*rowW,twp.y+timelineH),IM_COL32(255,120,90,110));
      if (!ImGui::IsMouseDown(prDragButton)) prDrag=PR_NONE;
    }
  }
  ImGui::EndChild();

  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize,0.0f);
  ImGui::SetNextWindowContentSize(ImVec2(pianoW+allW,totalH));
  bool gridOpen=ImGui::BeginChild("##prGrid",ImVec2(noteAreaW,noteAreaH),false,
    ImGuiWindowFlags_HorizontalScrollbar|((ImGui::GetIO().KeyAlt||ImGui::GetIO().KeyCtrl||ImGui::GetIO().KeyShift)?ImGuiWindowFlags_NoScrollWithMouse:0));

  if (gridOpen) {
    if (settings.prFontScale!=1.0f) ImGui::SetWindowFontScale(settings.prFontScale);
    ImGui::SetScrollX(prSyncScrollX);
    if (!prScrollInit) {
      prScrollInit=true;

      int lo=179, hi=0;
      for (int r=0;r<patLen;r++) {
        short nv=pat->newData[r][DIV_PAT_NOTE];
        if (prIsNote(nv)) { lo=ImMin(lo,(int)nv); hi=ImMax(hi,(int)nv); }
      }
      float c4Y=((lo<=hi)?(179.5f-(float)(lo+hi)*0.5f):71.0f)*noteH;
      ImGui::SetScrollY(ImMax(c4Y-noteAreaH*0.5f,0.0f));
    }
    if (prPanDY!=0) {
      ImGui::SetScrollY(ImGui::GetScrollY()+prPanDY);
      prPanDY=0;
    }
    // draw at the intended scroll (GetScrollX lags a frame and jitters the
    // playhead); clamp to the real max so end-of-song still stops
    float curScrollX=prSyncScrollX;
    {
      float maxSX=ImGui::GetScrollMaxX();
      if (maxSX>0.0f&&curScrollX>maxSX) curScrollX=maxSX;
    }
    float scrollY=ImGui::GetScrollY();
    ImDrawList* dl=ImGui::GetWindowDrawList();
    ImVec2 wp=ImGui::GetWindowPos();
    float ox=wp.x-curScrollX;
    float oy=wp.y-scrollY;
    float vx0=wp.x,vx1=wp.x+ImGui::GetWindowWidth();
    float vy0=wp.y,vy1=wp.y+ImGui::GetWindowHeight();

    ImVec2 fsz=ImGui::CalcTextSize("C-5");
    ImVec4 gv=uiColors[GUI_COLOR_PIANO_ROLL_GRID];
    ImU32 cGridFaint=IM_COL32((int)(gv.x*255),(int)(gv.y*255),(int)(gv.z*255),55);
    int snapStep=prSnapRows();

    for (int vi=0;vi<ordersLen;vi++) {
      float oBase=ox+pianoW+vi*totalW;
      if (oBase+totalW<vx0||oBase>vx1) continue;
      bool isCur=(vi==ord);
      float dimFactor=isCur?1.0f:0.85f;

      for (int n=0;n<NOTES;n++) {
        int dn=NOTES-1-n;
        float ry0=oy+n*noteH,ry1=ry0+noteH;
        if (ry1<vy0||ry0>vy1) continue;
        bool blk=PR_BLACK_KEY[dn%12];
        ImVec4 bgV=uiColors[GUI_COLOR_PIANO_ROLL_BG];
        float dim=blk?(0.72f*dimFactor):(1.0f*dimFactor);
        dl->AddRectFilled(ImVec2(oBase,ry0),ImVec2(oBase+totalW,ry1),
          IM_COL32((int)(bgV.x*dim*255),(int)(bgV.y*dim*255),(int)(bgV.z*dim*255),255));
        if (prScaleType>0&&prScaleHasNote(dn%12))
          dl->AddRectFilled(ImVec2(oBase,ry0),ImVec2(oBase+totalW,ry1),IM_COL32(100,180,255,28));
        dl->AddLine(ImVec2(oBase,ry1),ImVec2(oBase+totalW,ry1),
          (dn%12==0)?cGridHi1:cGrid);
      }

      for (int r=hiB;r<patLen;r+=hiB*2) {
        dl->AddRectFilled(ImVec2(oBase+r*rowW,vy0),ImVec2(oBase+ImMin(r+hiB,patLen)*rowW,vy1),IM_COL32(255,255,255,7));
      }

      for (int r=0;r<=patLen;r++) {
        float cx=oBase+r*rowW;
        if (cx<vx0-rowW||cx>vx1+rowW) continue;
        if (r%hiB==0)           dl->AddLine(ImVec2(cx,oy),ImVec2(cx,oy+totalH),cGridHi2);
        else if (r%hiA==0)      dl->AddLine(ImVec2(cx,oy),ImVec2(cx,oy+totalH),cGridHi1);
        else if (r%snapStep==0) dl->AddLine(ImVec2(cx,oy),ImVec2(cx,oy+totalH),cGridFaint);
      }

      dl->AddLine(ImVec2(oBase,oy),ImVec2(oBase,oy+totalH),IM_COL32(255,255,255,isCur?80:40),2.0f);

    }

    // rows in view. a note that began further left is found from its first row
    const float x0=ox+pianoW;
    int viewR0=ImClamp((int)((vx0-x0)/rowW),0,patLen*ordersLen-1);
    int viewR1=ImClamp((int)((vx1-x0)/rowW)+1,0,patLen*ordersLen-1);

    if (prShowAllChans) {
      for (int ch=0;ch<totalChans;ch++) {
        if (ch>=prChan&&ch<=prLastChan()) continue;
        if (e->isChannelMuted(ch)) continue;
        PrTrack t=prTrack(ch);
        ImU32 gOutline=prChanColor(ch,120);
        ImU32 gFill=prChanColor(ch,25);
        int from=prNoteAt(t,viewR0);
        for (int r=(from<0)?viewR0:from;r<=viewR1;r++) {
          short nv=t.get(r)[DIV_PAT_NOTE];
          if (!prIsNote(nv)) continue;
          int end=prNoteEnd(t,r);
          float nx0=x0+r*rowW+1, nx1=x0+end*rowW-1;
          float ny0=oy+(NOTES-1-nv)*noteH+1, ny1=ny0+noteH-2;
          r=end-1;
          if (ny1<vy0||ny0>vy1) continue;
          nx0=ImMax(nx0,vx0-4.0f); nx1=ImMin(nx1,vx1+4.0f);
          dl->AddRectFilled(ImVec2(nx0,ny0),ImVec2(nx1,ny1),gFill);
          dl->AddRect(ImVec2(nx0,ny0),ImVec2(nx1,ny1),gOutline,0.0f,0,1.2f);
        }
      }
    }

    for (int nc=prLastChan();nc>=prChan;nc--) {
      PrTrack t=prTrack(nc);
      int from=prNoteAt(t,viewR0);
      for (int r=(from<0)?viewR0:from;r<=viewR1;r++) {
        const short* cell=t.get(r);
        short nv=cell[DIV_PAT_NOTE];
        if (nv==-1) continue;
        float rx0=x0+r*rowW;

        if (prIsSpecial(nv)) {
          if (nc!=prChan) continue;
          ImVec4 mc4=(nv==DIV_NOTE_OFF)?uiColors[GUI_COLOR_PIANO_ROLL_NOTE_OFF]:uiColors[GUI_COLOR_PIANO_ROLL_NOTE_REL];
          ImU32 mc=ImGui::ColorConvertFloat4ToU32(mc4);
          ImU32 mcFill=IM_COL32((int)(mc4.x*255),(int)(mc4.y*255),(int)(mc4.z*255),55);
          // the end of a note shows by itself, unless it is a release
          int ended=(r>0)?prNoteAt(t,r-1):-1;
          if (ended>=0&&nv==DIV_NOTE_OFF) continue;
          const char* lbl=(nv==DIV_NOTE_OFF)?"OFF":(nv==DIV_NOTE_REL)?"===":"REL";
          float my0=oy, my1=oy+totalH, lblY=ImMax(oy+2,vy0+2);
          if (ended>=0) {
            my0=lblY=oy+(NOTES-1-t.get(ended)[DIV_PAT_NOTE])*noteH;
            my1=my0+noteH;
          }
          dl->AddRectFilled(ImVec2(rx0+1,my0),ImVec2(rx0+rowW*0.35f,my1),mcFill);
          dl->AddLine(ImVec2(rx0,my0),ImVec2(rx0,my1),mc,2.0f);
          dl->AddText(ImVec2(rx0+2,lblY),mc,lbl);
          continue;
        }
        if (!prIsNote(nv)) continue;

        float nx0=rx0+1, nx1=x0+prNoteEnd(t,r)*rowW-1;
        float ny0=oy+(NOTES-1-nv)*noteH+1, ny1=ny0+noteH-2;
        if (nx1<vx0||nx0>vx1||ny1<vy0||ny0>vy1) continue;

        ImVec4 nc4=(nc==prChan)?uiColors[GUI_COLOR_PIANO_ROLL_NOTE]:ImGui::ColorConvertU32ToFloat4(prChanColor(nc,255));
        if (prColorByIns&&cell[DIV_PAT_INS]>=0) nc4=prInsColor4(cell[DIV_PAT_INS]);
        if (prSel.count({nc,r})) nc4=ImVec4(1.0f,0.52f,0.45f,1.0f);
        float ro=ImMin(2.0f*(float)dpiScale,(ny1-ny0)*0.25f);
        dl->AddRectFilled(ImVec2(nx0,ny0),ImVec2(nx1,ny1),ImGui::ColorConvertFloat4ToU32(nc4),ro);
        dl->AddLine(ImVec2(nx0+ro,ny0),ImVec2(nx1-ro,ny0),IM_COL32(255,255,255,110));
        dl->AddRect(ImVec2(nx0-0.5f,ny0-0.5f),ImVec2(nx1+0.5f,ny1+0.5f),IM_COL32(0,0,0,170),ro);

        if (ny1-ny0>fsz.y*0.75f&&nx1-nx0>fsz.x+6.0f) {
          bool dark=(nc4.x*0.3f+nc4.y*0.59f+nc4.z*0.11f)>0.5f;
          int c=dark?20:255;
          dl->AddText(ImVec2(nx0+3.0f*(float)dpiScale,ny0+(ny1-ny0-fsz.y)*0.5f),IM_COL32(c,c,c,230),noteNames[nv]);
        }

        if (prShowVolBars) {
          short vol=cell[DIV_PAT_VOL];
          if (vol>=0&&volMax>0) {
            float vf=ImClamp((float)vol/(float)volMax,0.0f,1.0f);
            float bh=ImMax((ny1-ny0)*0.18f,2.0f*(float)dpiScale);
            dl->AddRectFilled(ImVec2(nx0,ny1-bh),ImVec2(nx0+(nx1-nx0)*vf,ny1),IM_COL32(255,255,255,120));
          }
        }
      }
    }

    if (prShowPitchSlide) {
      // compute the pitch contour, then render it
      prSimPitch(prChan,prPitchTraj);
      if (prPitchTraj.size()>=2) {
        float lineW=ImClamp(1.5f*(float)dpiScale,1.5f,4.0f);
        dl->PushClipRect(ImVec2(vx0,vy0),ImVec2(vx1,vy1),true);
        for (int i=0;i+1<(int)prPitchTraj.size();i++) {
          const PrPitchPoint& a=prPitchTraj[i];
          const PrPitchPoint& b=prPitchTraj[i+1];
          if (b.brk) continue;
          float ax=ox+pianoW+a.row*rowW;
          float bx=ox+pianoW+b.row*rowW;
          if ((ax<vx0&&bx<vx0)||(ax>vx1&&bx>vx1)) continue;
          float ay=ImClamp(oy+((float)NOTES-0.5f-a.pitch)*noteH,oy,oy+(float)NOTES*noteH);
          float by=ImClamp(oy+((float)NOTES-0.5f-b.pitch)*noteH,oy,oy+(float)NOTES*noteH);
          float bf=0.65f+0.35f*((float)(a.note/12)/14.0f);
          dl->AddLine(ImVec2(ax,ay),ImVec2(bx,by),prColorBrighter(cNote4,bf*1.7f),lineW);
        }
        dl->PopClipRect();
      }
    }

    if (e->isPlaying()) {
      float phx=ox+pianoW+(float)playOrder*totalW+oldRow*rowW;
      dl->AddLine(ImVec2(phx,oy),ImVec2(phx,oy+totalH),cHead,2.0f);
    }
    {
      float cx=ox+pianoW+(float)ord*totalW+cursor.y*rowW;
      dl->AddLine(ImVec2(cx,oy),ImVec2(cx,oy+totalH),IM_COL32(255,255,100,70),1.0f);
    }

    float pkx=wp.x;
    float bkw=pianoW*0.62f;
    float fszH=ImGui::GetFontSize();
    bool showCOnly  =(noteH>=fszH*0.55f);
    bool showAllWhite=(noteH>=fszH*1.0f);
    bool showBlack  =(noteH>=fszH*1.4f);


    dl->PushClipRect(ImVec2(pkx,vy0),ImVec2(pkx+pianoW,vy1),true);
    for (int n=0;n<NOTES;n++) {
      int dn=NOTES-1-n;
      if (PR_BLACK_KEY[dn%12]) continue;
      float ry0=oy+n*noteH,ry1=ry0+noteH;
      if (ry1<vy0||ry0>vy1) continue;
      bool held=(prPreviewNote==dn);
      bool scKey=(prScaleType>0&&prScaleHasNote(dn%12));
      ImU32 keyCol=held?IM_COL32(180,210,255,255):scKey?IM_COL32(210,230,255,255):cKeyW;
      dl->AddRectFilled(ImVec2(pkx,ry0),ImVec2(pkx+pianoW,ry1),keyCol);
      dl->AddLine(ImVec2(pkx,ry1),ImVec2(pkx+pianoW,ry1),cKeyBrd);
      char lb[8]; lb[0]=0;
      bool isC=(dn%12==0);
      if (isC&&showCOnly)          strncpy(lb,noteNames[dn],7);
      else if (!isC&&showAllWhite) strncpy(lb,noteNames[dn],7);
      if (lb[0]) {
        ImVec2 tsz=ImGui::CalcTextSize(lb);
        if (tsz.y<=ry1-ry0) {
          float tx=pkx+bkw-tsz.x-2;
          if (tx<pkx+1) tx=pkx+1;
          float ty=ry0+(ry1-ry0-tsz.y)*0.5f;
          dl->AddText(ImVec2(tx,ty),IM_COL32(40,40,40,230),lb);
        }
      }
    }
    dl->PopClipRect();

    dl->PushClipRect(ImVec2(pkx,vy0),ImVec2(pkx+bkw,vy1),true);
    for (int n=0;n<NOTES;n++) {
      int dn=NOTES-1-n;
      if (!PR_BLACK_KEY[dn%12]) continue;
      float ry0=oy+n*noteH,ry1=ry0+noteH;
      if (ry1<vy0||ry0>vy1) continue;
      bool held=(prPreviewNote==dn);
      bool scKeyB=(prScaleType>0&&prScaleHasNote(dn%12));
      ImU32 keyColB=held?IM_COL32(60,100,180,255):scKeyB?IM_COL32(40,90,160,255):cKeyB;
      dl->AddRectFilled(ImVec2(pkx,ry0),ImVec2(pkx+bkw,ry1),keyColB);
      dl->AddRect(ImVec2(pkx,ry0),ImVec2(pkx+bkw,ry1),cKeyBrd,0.0f,0,0.8f);
      if (showBlack) {
        char lb[8];
        strncpy(lb,noteNames[dn],7);
        ImVec2 tsz=ImGui::CalcTextSize(lb);
        if (tsz.y<=ry1-ry0) {
          float ty=ry0+(ry1-ry0-tsz.y)*0.5f;
          dl->AddText(ImVec2(pkx+2,ty),IM_COL32(200,200,200,210),lb);
        }
      }
    }
    dl->PopClipRect();

    dl->AddLine(ImVec2(pkx+pianoW,oy),ImVec2(pkx+pianoW,oy+totalH),cKeyBrd,1.5f);

    ImGui::SetCursorPos(ImVec2(0,0));
    ImGui::InvisibleButton("##prInteract",ImVec2(pianoW+allW,totalH),ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight|ImGuiButtonFlags_MouseButtonMiddle);
    PrGrid g;
    g.ordersLen=ordersLen; g.patLen=patLen; g.volMax=volMax;
    g.ox=ox; g.oy=oy; g.x0=vx0; g.x1=vx1; g.y0=vy0; g.y1=vy1;
    g.rowW=rowW; g.noteH=noteH; g.pianoW=pianoW;
    g.hovered=ImGui::IsItemHovered();
    if (prDrag!=PR_TIME) prGridMouse(g);
    drawPianoRollProps(volMax);
  }

  ImGui::EndChild();
  ImGui::PopStyleVar();

  {
    ImGui::InvisibleButton("##prSplit",ImVec2(noteAreaW,splitterH));
    bool splHov=ImGui::IsItemHovered();
    bool splAct=ImGui::IsItemActive();
    if (splHov||splAct) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    if (splAct) {
      prEffectLaneH-=ImGui::GetIO().MouseDelta.y/(float)dpiScale;
      prEffectLaneH=ImClamp(prEffectLaneH,40.0f,500.0f);
    }
    ImDrawList* sdl=ImGui::GetWindowDrawList();
    ImVec2 smin=ImGui::GetItemRectMin(), smax=ImGui::GetItemRectMax();
    float smid=smin.y+(smax.y-smin.y)*0.5f;
    sdl->AddRectFilled(smin,smax,prColorMulAlpha(uiColors[GUI_COLOR_PIANO_ROLL_BG],splAct?2.0f:1.6f));
    sdl->AddLine(ImVec2(smin.x+4,smid),ImVec2(smax.x-4,smid),cGridHi1,1.0f);
    for (int i=0;i<3;i++) {
      float dx=smax.x*0.5f-8+(float)i*8;
      sdl->AddLine(ImVec2(dx,smid-2),ImVec2(dx,smid+2),cGridHi2,1.5f);
    }
  }

  {
    PrFxView v;
    v.ordersLen=ordersLen; v.patLen=patLen; v.volMax=volMax;
    v.rowW=rowW; v.pianoW=pianoW; v.width=noteAreaW; v.height=effectLaneH;
    v.hiA=hiA; v.hiB=hiB;
    drawPianoRollFx(v);
  }
  if (prUndoOrd>=0&&prDrag==PR_NONE&&prFxDrag==PR_FX_NONE&&!ImGui::IsAnyItemActive()) prUndoEnd();

  ImGui::End();
}
