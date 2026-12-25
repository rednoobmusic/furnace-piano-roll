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
#include "misc/cpp/imgui_stdlib.h"
#include "../ta-log.h"
#include <math.h>

// effect lanes of the piano roll. a lane is one effect (or the volume), wherever
// it sits in the channel's effect columns. columns are found and added as needed.

#define PR_LANE_VOL -1

static float prFxCurve(float t, float tension) {
  if (fabsf(tension)<0.01f) return t;
  float base=powf(10.0f,fabsf(tension));
  if (tension>0) return (powf(base,t)-1.0f)/(base-1.0f);
  return 1.0f-(powf(base,1.0f-t)-1.0f)/(base-1.0f);
}

// pull a value range out of an effect's description, if one is stated
static bool prFxDescRange(const char* d,int& outLo,int& outHi) {
  if (!d||strstr(d,"y:")) return false;
  if (strstr(d,"halt")||strstr(d,"and higher")||strstr(d,"and above")) return false;
  #define PR_ISHEX(c) (((c)>='0'&&(c)<='9')||(((c)|32)>='a'&&((c)|32)<='f'))
  #define PR_HEXV(c) ((c)<='9'?(c)-'0':(((c)|32)-'a'+10))
  #define PR_ISALPHA(c) (((c)|32)>='a'&&((c)|32)<='z')
  // bit fields: value spans bits 0..maxBit, written "bit N", "bits N-M", "bit N/M"
  int maxBit=-1;
  for (const char* p=d;(p=strstr(p,"bit"));p+=3) {
    const char* q=p+3; if (*q=='s') q++;
    while (*q==' ') q++;
    while (*q>='0'&&*q<='9') {
      int b=0; while (*q>='0'&&*q<='9') { b=b*10+(*q-'0'); q++; }
      if (b>maxBit) maxBit=b;
      if ((*q=='-'||*q=='/')&&q[1]>='0'&&q[1]<='9') q++; else break;
    }
  }
  if (maxBit>=0) {
    if (maxBit>=7) return false;
    outLo=0; outHi=(1<<(maxBit+1))-1; return true;
  }
  // enums "(0: a, 1: b)" / "(0: a, 1-3: b)": hex token (or range) before ':'.
  // require >=2 entries so a lone label like "(80: center)" isn't a range.
  int emin=256,emax=-1,ecount=0;
  for (const char* s=d;*s;) {
    if (PR_ISHEX(*s)&&!(s>d&&(PR_ISHEX(s[-1])||PR_ISALPHA(s[-1])))) {
      const char* t=s; int lo=0; while (PR_ISHEX(*t)) { lo=lo*16+PR_HEXV(*t); t++; }
      int hi=lo;
      if (*t=='-'&&PR_ISHEX(t[1])) { t++; hi=0; while (PR_ISHEX(*t)) { hi=hi*16+PR_HEXV(*t); t++; } }
      if (*t==':') { if (lo<emin) emin=lo; if (hi>emax) emax=hi; ecount++; s=t+1; continue; }
    }
    s++;
  }
  if (ecount>=2&&emax>=0&&emax<=255&&emin<=emax&&!(emin==0&&emax==255)) { outLo=emin; outHi=emax; return true; }
  // operator level: "(0 highest, 7F lowest)"
  const char* lw=strstr(d,"lowest");
  if (lw) {
    const char* a=lw; while (a>d&&a[-1]==' ') a--;
    const char* e2=a; while (a>d&&PR_ISHEX(a[-1])) a--;
    if (a<e2&&(a==d||!PR_ISALPHA(a[-1]))) {
      int hi=0; for (const char* q=a;q<e2;q++) hi=hi*16+PR_HEXV(*q);
      if (hi>0&&hi<255) { outLo=0; outHi=hi; return true; }
    }
  }
  // explicit "(N to M)" ranges. take the widest if several are listed.
  // the hex tokens must be standalone (not the tail/head of an English word,
  // so "Write to delta" doesn't read as a range).
  int minLo=256,maxHi=-1;
  for (const char* p=strstr(d," to ");p;p=strstr(p+4," to ")) {
    const char* a=p;  while (a>d&&PR_ISHEX(a[-1])) a--;
    const char* b=p+4; const char* be=b; while (PR_ISHEX(*be)) be++;
    if (a<p&&be>b&&(a==d||!PR_ISALPHA(a[-1]))&&!PR_ISALPHA(*be)) {
      int lo=0,hi=0;
      for (const char* q=a;q<p;q++) lo=lo*16+PR_HEXV(*q);
      for (const char* q=b;q<be;q++) hi=hi*16+PR_HEXV(*q);
      if (lo>=0&&hi<=0xfff&&lo<hi) { if (lo<minLo) minLo=lo; if (hi>maxHi) maxHi=hi; }
    }
  }
  if (maxHi>=0&&!(minLo==0&&maxHi==255)) { outLo=minLo; outHi=maxHi; return true; }
  // bare "(N-M)" ranges, e.g. channel sources "(0-7)"
  for (const char* p=d+1;*p;p++) {
    if (*p=='-'&&PR_ISHEX(p[1])&&PR_ISHEX(p[-1])) {
      const char* a=p;  while (a>d&&PR_ISHEX(a[-1])) a--;
      const char* b=p+1; const char* be=b; while (PR_ISHEX(*be)) be++;
      if (*be==':') continue; // an enum entry, handled above
      if (a<p&&be>b&&(a==d||!PR_ISALPHA(a[-1]))&&!PR_ISALPHA(*be)) {
        int lo=0,hi=0;
        for (const char* q=a;q<p;q++) lo=lo*16+PR_HEXV(*q);
        for (const char* q=b;q<be;q++) hi=hi*16+PR_HEXV(*q);
        if (lo>=0&&hi<=0xfff&&lo<hi&&!(lo==0&&hi==255)) { outLo=lo; outHi=hi; return true; }
      }
    }
  }
  #undef PR_ISHEX
  #undef PR_HEXV
  #undef PR_ISALPHA
  return false;
}

// name of one value of an effect that lists its options, "(0: sine; 1-3: noise)"
static String prFxOption(const String& d, int v) {
  if (d.find("bit ")!=String::npos || d.find("x:")!=String::npos) return "";
  size_t at=d.find(": ");
  if (at==String::npos) return "";
  for (size_t i=at+2; i<d.size(); i++) {
    if (!isxdigit((unsigned char)d[i]) || !strchr(" (;,",d[i-1])) continue;
    int lo=0, hi=0, n=0;
    if (sscanf(d.c_str()+i,"%x%n",&lo,&n)<1) continue;
    size_t p=i+n;
    hi=lo;
    if (p<d.size() && d[p]=='-' && sscanf(d.c_str()+p+1,"%x%n",&hi,&n)==1) p+=1+n;
    if (p>=d.size() || d[p]!=':') continue;
    if (v<lo || v>hi) continue;
    size_t e=d.find_first_of(";,)",p);
    while (++p<d.size() && d[p]==' ');
    return d.substr(p,(e==String::npos)?e:(e-p));
  }
  return "";
}

// "x: speed" -> "speed"
static String prFxPart(const String& d, const char* key) {
  size_t p=d.find('(');
  if (p!=String::npos) p=d.find(key,p);
  if (p==String::npos) return "";
  p+=strlen(key);
  while (p<d.size() && d[p]==' ') p++;
  size_t e=d.find_first_of(";,()",p);
  return d.substr(p,(e==String::npos)?e:(e-p));
}

// effects that act once instead of staying on until the next one
static bool prFxOnce(int code) {
  switch (code) {
    case 0x0b: case 0x0c: case 0x0d: case 0xdc: case 0xe1: case 0xe2: case 0xe6: case 0xe7: case 0xe8: case 0xe9:
    case 0xec: case 0xed: case 0xee: case 0xf1: case 0xf2: case 0xf3: case 0xf4: case 0xf5: case 0xf6: case 0xf7:
    case 0xf8: case 0xf9: case 0xfc: case 0xff: case 0x90: case 0x91: case 0x92:
      return true;
  }
  return false;
}

const PrFxInfo& FurnaceGUI::prFxInfo(int lane, int volMax) {
  int key=prChan|((int)e->song.sysOfChan[prChan]<<8)|(e->song.compatFlags.oldSampleOffset?0x80:0);
  if (key!=prFxInfoKey) {
    prFxInfoKey=key;
    prFxInfoCache.clear();
  }
  auto it=prFxInfoCache.find(lane);
  if (it!=prFxInfoCache.end() && (lane!=PR_LANE_VOL || it->second.hi==volMax)) return it->second;
  PrFxInfo& f=prFxInfoCache[lane];
  f=PrFxInfo();
  f.code=lane;
  if (lane==PR_LANE_VOL) {
    f.hi=volMax;
    f.name=_("Volume");
    f.desc=f.name;
    f.hold=true;
    f.color=uiColors[GUI_COLOR_PIANO_ROLL_FX_VOL];
    return f;
  }
  const char* d=e->getEffectDesc((unsigned char)lane,prChan,false);
  f.desc=d?d:fmt::sprintf("%.2Xxx: ?",lane);
  f.color=uiColors[fxColors[lane]];
  f.hold=!prFxOnce(lane);
  if (f.desc.size()>4 && f.desc.compare(1,3,"xxx")==0) {
    // one long value spread over several codes, Cxxx is C0 to C3
    while (lane+f.span<256 && ((lane+f.span)&15)) {
      const char* o=e->getEffectDesc((unsigned char)(lane+f.span),prChan,false);
      if (!o || f.desc!=o) break;
      f.span++;
    }
  }
  size_t p=f.desc.find(": ");
  f.name=(p==String::npos)?f.desc:f.desc.substr(p+2);
  p=f.name.find(" (");
  if (p!=String::npos) f.name.resize(p);

  f.xy=(f.span==1 && f.desc.size()>4 && f.desc.compare(2,2,"xy")==0);
  bool pan=(fxColors[lane]==GUI_COLOR_PATTERN_EFFECT_PANNING);
  DivDispatch* disp=e->getDispatch(e->song.dispatchOfChan[prChan]);
  // channels without soft panning can only do left, right or both
  f.hardPan=(f.xy && pan && disp!=NULL && disp->getOutputCount()>=2 && !disp->hasSoftPan(e->song.dispatchChanOfChan[prChan]));
  f.nibMax=f.hardPan?1:15;
  if (f.xy) {
    f.xName=prFxPart(f.desc,"x:");
    f.yName=prFxPart(f.desc,"y:");
    if (f.xName.empty()) f.xName=prFxPart(f.desc,"x0:");
    if (f.xName.empty()) f.xName="x";
    if (f.yName.empty()) f.yName="y";
  }
  f.lo=0;
  f.hi=f.span*256-1;
  if (!f.xy) {
    int lo, hi;
    if (prFxDescRange(d,lo,hi)) {
      f.lo=ImClamp(lo,0,f.hi);
      f.hi=ImClamp(hi,f.lo,f.hi);
    }
    if (f.span==1) {
      // the chip itself may refuse values
      int a=-1, b=-1;
      for (int i=0; i<256; i++) {
        if (!e->effectValIsValid(prChan,(unsigned char)lane,(unsigned char)i)) continue;
        if (a<0) a=i;
        b=i;
      }
      if (a>=0 && ImMax(a,f.lo)<=ImMin(b,f.hi)) {
        f.lo=ImMax(a,f.lo);
        f.hi=ImMin(b,f.hi);
      }
    }
    if (f.hi<=f.lo) {
      f.lo=0;
      f.hi=f.span*256-1;
    }
    if (f.desc.find("80: center")!=String::npos && f.lo==0 && f.hi==255) f.center=0x80;
  }
  return f;
}

// column holding the lane's effect on this row, or -1. the last one is what plays
int FurnaceGUI::prFxCol(const DivPattern* p, int row, const PrFxInfo& f) {
  for (int c=ImMax((int)e->curPat[prChan].effectCols,1)-1; c>=0; c--) {
    int code=p->newData[row][DIV_PAT_FX(c)];
    if (code>=f.code && code<f.code+f.span) return c;
  }
  return -1;
}

// lane value on this row, or -1. an effect without a value counts as 0
int FurnaceGUI::prFxGet(const DivPattern* p, int row, const PrFxInfo& f) {
  if (f.code==PR_LANE_VOL) return p->newData[row][DIV_PAT_VOL];
  int c=prFxCol(p,row,f);
  if (c<0) return -1;
  return ((p->newData[row][DIV_PAT_FX(c)]-f.code)<<8)|ImMax((int)p->newData[row][DIV_PAT_FXVAL(c)],0);
}

// v<0 removes. returns false if all eight columns are taken
bool FurnaceGUI::prFxSet(DivPattern* p, int row, const PrFxInfo& f, int v) {
  MARK_MODIFIED;
  if (f.code==PR_LANE_VOL) {
    p->newData[row][DIV_PAT_VOL]=(short)((v<0)?-1:ImClamp(v,f.lo,f.hi));
    return true;
  }
  if (v<0) {
    for (int c; (c=prFxCol(p,row,f))>=0;) p->newData[row][DIV_PAT_FX(c)]=p->newData[row][DIV_PAT_FXVAL(c)]=-1;
    return true;
  }
  if (f.hardPan) v=((v&0xf0)?0x10:0)|((v&15)?1:0);
  else if (!f.xy) v=ImClamp(v,f.lo,f.hi);
  int cols=ImMax((int)e->curPat[prChan].effectCols,1);
  int c=prFxCol(p,row,f);
  for (int i=0; i<cols && c<0; i++) {
    if (p->newData[row][DIV_PAT_FX(i)]==-1) c=i;
  }
  if (c<0) {
    if (cols>=DIV_MAX_EFFECTS) return false;
    c=cols++;
    // whatever an unused column still holds would start playing
    for (int i=0; i<DIV_MAX_PATTERNS; i++) {
      DivPattern* q=e->curPat[prChan].data[i];
      if (q==NULL) continue;
      for (int r=0; r<DIV_MAX_ROWS; r++) q->newData[r][DIV_PAT_FX(c)]=q->newData[r][DIV_PAT_FXVAL(c)]=-1;
    }
  }
  if (cols>(int)e->curPat[prChan].effectCols) e->curPat[prChan].effectCols=cols;
  p->newData[row][DIV_PAT_FX(c)]=(short)(f.code+(v>>8));
  p->newData[row][DIV_PAT_FXVAL(c)]=(short)(v&255);
  return true;
}

// lanes on show: volume, every effect the channel uses anywhere in the song, and
// the ones just added
void FurnaceGUI::prFxListLanes(int volMax) {
  if (prFxLanesChan!=prChan) {
    prFxPinned.clear();
    prFxLanesChan=prChan;
    prFxLane=PR_LANE_VOL;
    prFxSelR0=prFxSelR1=-1;
    prFxLanesTimer=0;
  }
  if (prFxDrag!=PR_FX_NONE || --prFxLanesTimer>0) return;
  prFxLanesTimer=15;
  bool used[256]={};
  int cols=ImMax((int)e->curPat[prChan].effectCols,1);
  bool seen[DIV_MAX_PATTERNS]={};
  for (int o=0; o<e->curSubSong->ordersLen; o++) {
    int idx=e->curSubSong->orders.ord[prChan][o];
    if (seen[idx]) continue;
    seen[idx]=true;
    DivPattern* p=e->curPat[prChan].getPattern(idx,false);
    for (int r=0; r<e->curSubSong->patLen; r++) {
      for (int c=0; c<cols; c++) {
        short code=p->newData[r][DIV_PAT_FX(c)];
        if (code>=0 && code<256) used[code]=true;
      }
    }
  }
  for (int i:prFxPinned) used[i]=true;
  if (prFxLane>=0) used[prFxLane]=true;
  prFxLanes.clear();
  prFxLanes.push_back(PR_LANE_VOL);
  for (int i=0; i<256; i++) {
    if (!used[i]) continue;
    // later codes of a long value belong to its first one
    int base=i;
    const char* d=e->getEffectDesc((unsigned char)i,prChan,false);
    if (d && strncmp(d+1,"xxx",3)==0) {
      const char* o;
      while ((base&15) && (o=e->getEffectDesc((unsigned char)(base-1),prChan,false)) && strcmp(o,d)==0) base--;
    }
    if (prFxLanes.back()!=base) prFxLanes.push_back(base);
  }
}

void FurnaceGUI::prFxAddPopup() {
  ImGui::SetNextWindowSize(ImVec2(420.0f*dpiScale,400.0f*dpiScale));
  if (!ImGui::BeginPopup("##prFxAdd")) return;
  if (ImGui::IsKeyPressed(ImGuiKey_Escape,false)) ImGui::CloseCurrentPopup();
  ImGui::SetNextItemWidth(-1);
  if (ImGui::IsWindowAppearing()) {
    prFxSearch.clear();
    ImGui::SetKeyboardFocusHere();
  }
  bool enter=ImGui::InputTextWithHint("##fxSearch",_("Search..."),&prFxSearch,ImGuiInputTextFlags_EnterReturnsTrue);
  auto lower=[](String t) {
    for (char& c:t) if (c>='A' && c<='Z') c+=32;
    return t;
  };
  String want=lower(prFxSearch);
  DivDispatch* disp=e->getDispatch(e->song.dispatchOfChan[prChan]);
  ImGui::BeginChild("##fxList");
  for (int cat=1; cat<=9; cat++) {
    bool header=false;
    const char* prev=NULL;
    for (int i=0; i<256; i++) {
      const char* d=e->getEffectDesc((unsigned char)i,prChan,false);
      bool again=(d && prev && strcmp(d,prev)==0);
      prev=d;
      if (!d || again || (int)fxColors[i]-(int)GUI_COLOR_PATTERN_EFFECT_INVALID!=cat) continue;
      if (strstr(d,"compatibility only")) continue;
      if (fxColors[i]==GUI_COLOR_PATTERN_EFFECT_PANNING && disp!=NULL) {
        int outs=disp->getOutputCount();
        if (outs<2) continue;
        if (!disp->hasSoftPan(e->song.dispatchChanOfChan[prChan]) && (i==0x80 || i==0x83 || i==0x84)) continue;
        if (outs<3 && i>=0x88 && i<=0x8f) continue;
      }
      if (!want.empty() && lower(d).find(want)==String::npos) continue;
      if (!header) {
        ImGui::TextColored(uiColors[GUI_COLOR_PATTERN_EFFECT_INVALID+cat],"%s",_(fxColorsNames[cat]));
        header=true;
      }
      if (ImGui::Selectable(d) || enter) {
        enter=false;
        prFxPinned.push_back(i);
        prFxLane=i;
        prFxLanesTimer=0;
        prFxScrollTo=true;
        ImGui::CloseCurrentPopup();
      }
    }
  }
  ImGui::EndChild();
  ImGui::EndPopup();
}

void FurnaceGUI::prFxCopy() {
  const PrFxInfo f=prFxInfo(prFxLane,ImMax(e->getMaxVolumeChan(prChan),1));
  prFxClip.clear();
  prClipIsFx=true;
  for (int r=ImMin(prFxSelR0,prFxSelR1); r<=ImMax(prFxSelR0,prFxSelR1) && r<e->curSubSong->patLen; r++) prFxClip.push_back(prFxGet(prPat(prChan),r,f));
}

void FurnaceGUI::prFxDelete() {
  const PrFxInfo f=prFxInfo(prFxLane,ImMax(e->getMaxVolumeChan(prChan),1));
  prUndoBegin();
  for (int r=ImMin(prFxSelR0,prFxSelR1); r<=ImMax(prFxSelR0,prFxSelR1) && r<e->curSubSong->patLen; r++) prFxSet(prPat(prChan),r,f,-1);
  prUndoEnd();
}

// at the mouse, or over the selection
void FurnaceGUI::prFxPaste() {
  int patLen=e->curSubSong->patLen;
  int at=(prFxHoverRow>=0)?prFxHoverRow:ImMin(prFxSelR0,prFxSelR1);
  if (at<0 || prFxClip.empty()) return;
  const PrFxInfo f=prFxInfo(prFxLane,ImMax(e->getMaxVolumeChan(prChan),1));
  prUndoBegin();
  for (int i=0; i<(int)prFxClip.size() && at+i<patLen; i++) prFxSet(prPat(prChan),at+i,f,prFxClip[i]);
  prUndoEnd();
  prSel.clear();
  prFxSelR0=at;
  prFxSelR1=ImMin(at+(int)prFxClip.size(),patLen)-1;
}

static String prFxText(const PrFxInfo& f, int v) {
  if (f.code==PR_LANE_VOL) return fmt::sprintf("%d",v);
  return fmt::sprintf((f.span>1)?"%.3X":"%.2X",v);
}

void FurnaceGUI::drawPianoRollFx(const PrFxView& v) {
  prFxListLanes(v.volMax);
  if (std::find(prFxLanes.begin(),prFxLanes.end(),prFxLane)==prFxLanes.end()) prFxLane=PR_LANE_VOL;
  const float dpi=dpiScale;

  // lane buttons
  float right=ImGui::GetWindowWidth()-ImGui::GetStyle().WindowPadding.x-ImGui::CalcTextSize("?").x-ImGui::GetStyle().FramePadding.x*2.0f-6.0f*dpi;
  float addW=ImGui::CalcTextSize("+ Effect").x+ImGui::GetStyle().FramePadding.x*2.0f+ImGui::CalcTextSize("...").x+ImGui::GetStyle().FramePadding.x*2.0f+12.0f*dpi;
  size_t shown=0;
  for (; shown<prFxLanes.size(); shown++) {
    const PrFxInfo& f=prFxInfo(prFxLanes[shown],v.volMax);
    String label=(f.code==PR_LANE_VOL)?f.name:fmt::sprintf("%.2X %s",f.code,f.name);
    float w=ImGui::CalcTextSize(label.c_str()).x+ImGui::GetStyle().FramePadding.x*2.0f;
    if (shown>0) {
      ImGui::SameLine(0,4.0f*dpi);
      if (ImGui::GetCursorPosX()+w+addW>right) break;
    }
    bool act=(prFxLane==f.code);
    ImVec4 c=f.color;
    c.w=act?0.6f:0.2f;
    ImGui::PushStyleColor(ImGuiCol_Button,c);
    c.w=0.75f;
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,c);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,c);
    ImGui::PushID(f.code);
    if (ImGui::Button(label.c_str())) {
      prFxLane=f.code;
      prFxScrollTo=true;
    }
    ImGui::PopID();
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",f.desc.c_str());
  }
  if (shown<prFxLanes.size()) {
    if (ImGui::Button("...##prFxMore")) ImGui::OpenPopup("##prFxMoreP");
    if (ImGui::BeginPopup("##prFxMoreP")) {
      for (size_t i=shown; i<prFxLanes.size(); i++) {
        if (ImGui::MenuItem(prFxInfo(prFxLanes[i],v.volMax).desc.c_str())) {
          prFxLane=prFxLanes[i];
          prFxScrollTo=true;
        }
      }
      ImGui::EndPopup();
    }
  }
  ImGui::SameLine(0,8.0f*dpi);
  if (ImGui::Button("+ Effect")) ImGui::OpenPopup("##prFxAdd");
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add a lane for another effect");
  prFxAddPopup();
  ImGui::SameLine(right+2.0f*dpi);
  if (ImGui::SmallButton("?##fxHelp")) ImGui::OpenPopup("##prFxHelpP");
  if (ImGui::BeginPopup("##prFxHelpP")) {
    ImGui::TextUnformatted(
      "Left-drag: draw values\n"
      "Shift + left-drag: hold the first value\n"
      "Right-drag: straight line (wheel bends it)\n"
      "Alt + left-drag: erase\n"
      "Right-click: type a value, pick an option, remove\n"
      "Alt + wheel: change a value by one\n"
      "Ctrl + drag: select rows, then Ctrl+C / X / V or Delete\n"
      "\n"
      "Each lane is one effect. Effect columns are handled for you.\n"
      "A faint line shows a value that is still in force.");
    ImGui::EndPopup();
  }

  int n=prFxStack?(int)prFxLanes.size():1;
  float laneH=ImMax(v.height/(float)n,(n>1)?46.0f*dpi:v.height);
  float totalW=v.rowW*(float)v.patLen;
  ImGui::SetNextWindowContentSize(ImVec2(v.pianoW+totalW*(float)v.ordersLen,laneH*(float)n));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize,0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
  bool open=ImGui::BeginChild("##prFX",ImVec2(v.width,v.height),false,ImGuiWindowFlags_HorizontalScrollbar|((ImGui::GetIO().KeyAlt || ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift || prFxDrag!=PR_FX_NONE)?ImGuiWindowFlags_NoScrollWithMouse:0));
  ImGui::PopStyleVar(2);
  if (!open) {
    ImGui::EndChild();
    return;
  }
  if (settings.prFontScale!=1.0f) ImGui::SetWindowFontScale(settings.prFontScale);
  ImGui::SetScrollX(prSyncScrollX);
  float sx=prSyncScrollX;
  if (ImGui::GetScrollMaxX()>0.0f) sx=ImMin(sx,ImGui::GetScrollMaxX());
  if (prFxScrollTo && prFxStack) {
    for (int i=0; i<n; i++) {
      if (prFxLanes[i]!=prFxLane) continue;
      if (i*laneH<ImGui::GetScrollY()) ImGui::SetScrollY(i*laneH);
      else if ((i+1)*laneH>ImGui::GetScrollY()+v.height) ImGui::SetScrollY((i+1)*laneH-v.height);
    }
  }
  prFxScrollTo=false;

  ImDrawList* dl=ImGui::GetWindowDrawList();
  ImVec2 wp=ImGui::GetWindowPos();
  float x0=wp.x+v.pianoW-sx;
  float vx0=wp.x+v.pianoW, vx1=wp.x+v.width;
  float top=wp.y-ImGui::GetScrollY();
  const float pad=3.0f*dpi;
  ImVec2 mp=ImGui::GetMousePos();

  auto col=[](ImVec4 c, float a) {
    c.w*=a;
    return ImGui::ColorConvertFloat4ToU32(c);
  };
  // value to height inside a lane. a band is half of an x/y lane (0 = x, on top)
  auto band=[&](const PrFxInfo& f, float ly, int b, float& a, float& z) {
    a=ly+pad;
    z=ly+laneH-pad;
    if (!f.xy) return;
    float mid=(a+z)*0.5f;
    if (b==0) z=mid-1.0f; else a=mid+1.0f;
  };
  auto toY=[](float a, float z, float t) { return z-(z-a)*ImClamp(t,0.0f,1.0f); };
  auto norm=[](const PrFxInfo& f, int val) { return (float)(val-f.lo)/(float)ImMax(f.hi-f.lo,1); };

  dl->AddRectFilled(wp,ImVec2(wp.x+v.width,wp.y+v.height),col(uiColors[GUI_COLOR_PIANO_ROLL_BG],1.0f));
  dl->PushClipRect(ImVec2(vx0,wp.y),ImVec2(vx1,wp.y+v.height),true);
  for (int o=0; o<v.ordersLen; o++) {
    float ob=x0+totalW*(float)o;
    if (ob+totalW<vx0 || ob>vx1) continue;
    bool cur=(o==prEditOrd);
    float al=cur?1.0f:0.45f;
    DivPattern* p=e->curPat[prChan].getPattern(e->curSubSong->orders.ord[prChan][o],cur);
    int first=ImClamp((int)((vx0-ob)/v.rowW)-1,0,v.patLen-1);
    int last=ImClamp((int)((vx1-ob)/v.rowW)+1,0,v.patLen-1);
    for (int r=first; r<=last; r++) {
      float x=ob+r*v.rowW;
      const ImVec4& g=uiColors[(r%v.hiB==0)?GUI_COLOR_PIANO_ROLL_GRID_HI2:(r%v.hiA==0)?GUI_COLOR_PIANO_ROLL_GRID_HI1:GUI_COLOR_PIANO_ROLL_GRID];
      dl->AddLine(ImVec2(x,wp.y),ImVec2(x,wp.y+v.height),col(g,0.7f*al));
      // where notes start
      if (prIsNote(p->newData[r][DIV_PAT_NOTE])) dl->AddRectFilled(ImVec2(x,wp.y),ImVec2(x+ImMax(2.0f,dpi*1.5f),wp.y+v.height),col(uiColors[GUI_COLOR_PIANO_ROLL_NOTE],0.45f*al));
    }
    dl->AddLine(ImVec2(ob,wp.y),ImVec2(ob,wp.y+v.height),IM_COL32(255,255,255,cur?80:30),2.0f);

    for (int l=0; l<n; l++) {
      const PrFxInfo& f=prFxInfo(prFxStack?prFxLanes[l]:prFxLane,v.volMax);
      float ly=top+laneH*(float)l;
      if (ly+laneH<wp.y || ly>wp.y+v.height) continue;
      if (cur && prFxSelR0>=0 && f.code==prFxLane) {
        dl->AddRectFilled(ImVec2(ob+ImMin(prFxSelR0,prFxSelR1)*v.rowW,ly),ImVec2(ob+(ImMax(prFxSelR0,prFxSelR1)+1)*v.rowW,ly+laneH),IM_COL32(120,180,255,60));
      }
      // the value still in force when the view starts
      int held=-1;
      if (f.hold) for (int r=first-1; r>=0 && held<0; r--) held=prFxGet(p,r,f);
      for (int r=first; r<=last; r++) {
        int val=prFxGet(p,r,f);
        bool here=(val>=0);
        if (here) held=val; else if (!f.hold) continue; else val=held;
        if (val<0) continue;
        float bx0=ob+r*v.rowW, bx1=bx0+v.rowW;
        for (int b=0; b<(f.xy?2:1); b++) {
          float a, z;
          band(f,ly,b,a,z);
          int part=f.xy?((b==0)?(val>>4)&15:(val&15)):val;
          float t=f.xy?((float)ImMin(part,f.nibMax)/(float)f.nibMax):norm(f,part);
          float y=toY(a,z,t);
          float base=(f.center>=0)?toY(a,z,norm(f,f.center)):z;
          if (!here) {
            dl->AddLine(ImVec2(bx0,y),ImVec2(bx1,y),col(f.color,0.35f*al),1.0f*dpi);
            continue;
          }
          float g=(v.rowW>4.0f)?1.0f:0.0f;
          float yt=ImMin(y,base), yb=ImMax(y,base);
          if (yb-yt<2.0f*dpi) yt=yb-2.0f*dpi;
          dl->AddRectFilled(ImVec2(bx0+g,yt),ImVec2(bx1-g,yb),col(f.color,0.55f*al));
          dl->AddRectFilled(ImVec2(bx0+g,y-1.0f*dpi),ImVec2(bx1-g,y+1.0f*dpi),col(f.color,al));
          if (cur) {
            String s=f.xy?(f.hardPan?String(part?((b==0)?"L":"R"):"-"):fmt::sprintf("%X",part)):prFxText(f,val);
            ImVec2 ts=ImGui::CalcTextSize(s.c_str());
            if (ts.x<=v.rowW-2.0f && ts.y<=z-a+2.0f) dl->AddText(ImVec2(bx0+(v.rowW-ts.x)*0.5f,ImClamp(y-ts.y,a-1.0f,z-ts.y)),IM_COL32(255,255,255,235),s.c_str());
          }
        }
      }
      if (f.xy) dl->AddLine(ImVec2(ob,ly+laneH*0.5f),ImVec2(ob+totalW,ly+laneH*0.5f),col(uiColors[GUI_COLOR_PIANO_ROLL_GRID],al));
      if (f.center>=0) dl->AddLine(ImVec2(ob,toY(ly+pad,ly+laneH-pad,norm(f,f.center))),ImVec2(ob+totalW,toY(ly+pad,ly+laneH-pad,norm(f,f.center))),col(uiColors[GUI_COLOR_PIANO_ROLL_GRID_HI1],al));
    }
  }
  if (e->isPlaying()) {
    float x=x0+totalW*(float)playOrder+oldRow*v.rowW;
    dl->AddLine(ImVec2(x,wp.y),ImVec2(x,wp.y+v.height),col(uiColors[GUI_COLOR_PATTERN_PLAY_HEAD],1.0f),2.0f);
  }
  dl->PopClipRect();

  // names on the left
  dl->AddRectFilled(wp,ImVec2(vx0,wp.y+v.height),col(uiColors[GUI_COLOR_PIANO_ROLL_BG],1.0f));
  for (int l=0; l<n; l++) {
    const PrFxInfo& f=prFxInfo(prFxStack?prFxLanes[l]:prFxLane,v.volMax);
    float ly=top+laneH*(float)l, lh=ImGui::GetTextLineHeight();
    if (f.code==prFxLane) dl->AddRectFilled(ImVec2(wp.x,ly),ImVec2(vx0,ly+laneH),col(f.color,0.25f));
    dl->AddRectFilled(ImVec2(wp.x,ly),ImVec2(wp.x+3.0f*dpi,ly+laneH),col(f.color,1.0f));
    dl->PushClipRect(ImVec2(wp.x,ly),ImVec2(vx0-2.0f,ly+laneH),true);
    float tx=wp.x+6.0f*dpi;
    if (f.xy) {
      dl->AddText(ImVec2(tx,ly+laneH*0.25f-lh*0.5f),IM_COL32(220,220,220,255),fmt::sprintf("%.2X %s",f.code,f.xName).c_str());
      dl->AddText(ImVec2(tx,ly+laneH*0.75f-lh*0.5f),IM_COL32(220,220,220,255),f.yName.c_str());
    } else {
      String code=(f.code==PR_LANE_VOL)?f.name:fmt::sprintf("%.2X",f.code);
      dl->AddText(ImVec2(tx,ly+laneH*0.5f-lh*0.5f),IM_COL32(220,220,220,255),code.c_str());
      String hi=prFxText(f,f.hi);
      if (laneH>lh*3.0f) {
        dl->AddText(ImVec2(vx0-4.0f*dpi-ImGui::CalcTextSize(hi.c_str()).x,ly+1.0f),IM_COL32(140,140,140,255),hi.c_str());
        String lo=prFxText(f,f.lo);
        dl->AddText(ImVec2(vx0-4.0f*dpi-ImGui::CalcTextSize(lo.c_str()).x,ly+laneH-lh-1.0f),IM_COL32(140,140,140,255),lo.c_str());
      }
    }
    dl->PopClipRect();
    dl->AddLine(ImVec2(wp.x,ly+laneH),ImVec2(vx1,ly+laneH),col(uiColors[GUI_COLOR_PIANO_ROLL_GRID_HI2],0.8f));
  }
  dl->AddLine(ImVec2(vx0,wp.y),ImVec2(vx0,wp.y+v.height),col(uiColors[GUI_COLOR_PIANO_ROLL_KEY_BORDER],1.0f),1.5f);

  // mouse
  ImGui::SetCursorPos(ImVec2(0,0));
  ImGui::InvisibleButton("##prFXClick",ImVec2(v.pianoW+totalW*(float)v.ordersLen,laneH*(float)n),ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight);
  bool hov=ImGui::IsItemHovered();
  bool lDown=ImGui::IsMouseDown(ImGuiMouseButton_Left), rDown=ImGui::IsMouseDown(ImGuiMouseButton_Right);
  bool lClick=hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left), rClick=hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
  ImGuiIO& io=ImGui::GetIO();
  prFxHoverRow=-1;
  int mLane=ImClamp((int)((mp.y-top)/laneH),0,n-1);

  if (hov && mp.x<vx0) {
    const PrFxInfo& f=prFxInfo(prFxStack?prFxLanes[mLane]:prFxLane,v.volMax);
    ImGui::SetTooltip("%s",f.desc.c_str());
    if (lClick) prFxLane=f.code;
    hov=lClick=rClick=false;
  }
  int absRow=ImClamp((int)((mp.x-x0)/v.rowW),0,v.ordersLen*v.patLen-1);
  if ((lClick || rClick) && prFxDrag==PR_FX_NONE) {
    if (absRow/v.patLen!=prEditOrd) {
      prEditOrd=absRow/v.patLen;
      curOrder=prEditOrd;
    }
    prFxLane=prFxStack?prFxLanes[mLane]:prFxLane;
    prFxDragLaneY=mLane;
  }
  if (prFxDrag!=PR_FX_NONE) mLane=ImClamp(prFxDragLaneY,0,n-1);
  int row=ImClamp(absRow-prEditOrd*v.patLen,0,v.patLen-1);
  bool rowHere=(absRow/v.patLen==prEditOrd);
  const PrFxInfo f=prFxInfo((prFxDrag!=PR_FX_NONE || !prFxStack)?prFxLane:prFxLanes[mLane],v.volMax);
  float ly=top+laneH*(float)mLane;
  DivPattern* pat=prPat(prChan);

  int mBand=(f.xy && mp.y>=ly+laneH*0.5f)?1:0;
  if (prFxDrag!=PR_FX_NONE && prFxBand>=0) mBand=prFxBand;
  float ba, bz;
  band(f,ly,mBand,ba,bz);
  float mt=ImClamp((bz-mp.y)/ImMax(bz-ba,1.0f),0.0f,1.0f);
  int mVal=f.xy?(int)(mt*f.nibMax+0.5f):(f.lo+(int)(mt*(f.hi-f.lo)+0.5f));

  auto put=[&](int r, int val) {
    if (f.xy) {
      int old=ImMax(prFxGet(pat,r,f),0);
      val=(mBand==0)?((val<<4)|(old&15)):((old&0xf0)|val);
    }
    if (!prFxSet(pat,r,f,val)) prFxFull=true;
  };
  auto preview=[&](int val) {
    if (val<0 || val==prFxPreviewLast || e->isPlaying()) return;
    prFxPreviewLast=val;
    if (f.code==PR_LANE_VOL) e->dispatchCmd(DivCommand(DIV_CMD_VOLUME,prChan,val));
    else if (!prIsSongFx((short)f.code)) e->previewEffect(prChan,(unsigned char)(f.code+(val>>8)),(unsigned char)val);
  };

  if (hov && prFxDrag==PR_FX_NONE) {
    if (rowHere) prFxHoverRow=row;
    int have=rowHere?prFxGet(pat,row,f):-1;
    if (io.KeyAlt && io.MouseWheel!=0.0f && have>=0) {
      int step=(io.MouseWheel>0.0f)?1:-1;
      prUndoBegin();
      if (f.xy) put(row,ImClamp(((mBand==0)?(have>>4):(have&15))+step,0,f.nibMax));
      else prFxSet(pat,row,f,ImClamp(have+step,f.lo,f.hi));
      prUndoEnd();
      have=prFxGet(pat,row,f);
      preview(have);
    }
    dl->AddRectFilled(ImVec2(x0+absRow*v.rowW,ly),ImVec2(x0+(absRow+1)*v.rowW,ly+laneH),IM_COL32(255,255,255,22));
    String tip=(f.code==PR_LANE_VOL)?f.name:fmt::sprintf("%.2X %s",f.code,f.name);
    if (have>=0) {
      tip+=": "+prFxText(f,have);
      if (f.xy) tip+=fmt::sprintf("  (%s %d, %s %d)",f.xName,have>>4,f.yName,have&15);
      String opt=prFxOption(f.desc,have);
      if (!opt.empty()) tip+="  ("+opt+")";
    }
    if (f.xy) tip+=fmt::sprintf("\ndraw: %s %d",mBand?f.yName:f.xName,mVal);
    else {
      tip+="\ndraw: "+prFxText(f,mVal);
      String opt=prFxOption(f.desc,mVal);
      if (!opt.empty()) tip+="  ("+opt+")";
    }
    if (prFxFull) tip+="\nall 8 effect columns are taken on that row";
    if (!ImGui::IsPopupOpen("##prFxCell")) ImGui::SetTooltip("%s",tip.c_str());
  }

  if (prFxDrag==PR_FX_NONE) {
    if (lClick || rClick) {
      prFxFull=false;
      prFxPreviewLast=-1;
      prFxDragRow=prFxStartRow=row;
      prFxDragVal=prFxStartVal=mVal;
      prFxBand=f.xy?mBand:-1;
      prFxDragMouse=mp;
    }
    if (lClick && io.KeyCtrl) {
      prFxDrag=PR_FX_SELECT;
      prSel.clear();
      prFxSelR0=prFxSelR1=row;
    } else if (lClick) {
      prFxDrag=io.KeyAlt?PR_FX_ERASE:PR_FX_DRAW;
      prFxSelR0=prFxSelR1=-1;
      prUndoBegin();
    } else if (rClick) {
      prFxDrag=PR_FX_PRESS;
    }
  }
  int r0=ImMin(prFxDragRow,row), r1=ImMax(prFxDragRow,row);
  switch (prFxDrag) {
    case PR_FX_SELECT:
      prFxSelR1=row;
      if (!lDown) prFxDrag=PR_FX_NONE;
      break;
    case PR_FX_DRAW: {
      if (lDown) {
        int to=io.KeyShift?prFxDragVal:mVal;
        for (int r=r0; r<=r1; r++) {
          float t=(prFxDragRow==row)?1.0f:(float)(r-prFxDragRow)/(float)(row-prFxDragRow);
          put(r,(int)((float)prFxDragVal+(float)(to-prFxDragVal)*t+0.5f));
        }
        prFxDragRow=row;
        prFxDragVal=to;
        preview(prFxGet(pat,row,f));
      } else {
        prUndoEnd();
        prFxDrag=PR_FX_NONE;
      }
      break;
    }
    case PR_FX_ERASE:
      if (lDown) {
        for (int r=r0; r<=r1; r++) prFxSet(pat,r,f,-1);
        prFxDragRow=row;
      } else {
        prUndoEnd();
        prFxDrag=PR_FX_NONE;
      }
      break;
    case PR_FX_PRESS:
      if (!rDown) {
        prFxDrag=PR_FX_NONE;
        prFxCellRow=prFxStartRow;
        ImGui::OpenPopup("##prFxCell");
      } else if ((row!=prFxStartRow || fabsf(mp.x-prFxDragMouse.x)+fabsf(mp.y-prFxDragMouse.y)>6.0f*dpi)) {
        prUndoBegin();
        prFxDrag=PR_FX_LINE;
        prFxTension=0.0f;
        prFxSave.clear();
        for (int r=0; r<v.patLen; r++) {
          std::array<short,DIV_MAX_COLS> c;
          for (int i=0; i<DIV_MAX_COLS; i++) c[i]=pat->newData[r][i];
          prFxSave.push_back(c);
        }
      }
      break;
    case PR_FX_LINE:
      if (rDown) {
        prFxTension=ImClamp(prFxTension+io.MouseWheel*0.2f,-3.0f,3.0f);
        // start over from what was there, so pulling the line back restores it
        for (size_t r=0; r<prFxSave.size() && (int)r<v.patLen; r++) {
          for (int i=0; i<DIV_MAX_COLS; i++) pat->newData[r][i]=prFxSave[r][i];
        }
        int a=ImMin(prFxStartRow,row), z=ImMax(prFxStartRow,row);
        int va=(prFxStartRow<=row)?prFxStartVal:mVal, vz=(prFxStartRow<=row)?mVal:prFxStartVal;
        for (int r=a; r<=z; r++) {
          float t=(a==z)?1.0f:prFxCurve((float)(r-a)/(float)(z-a),prFxTension);
          put(r,(int)((float)va+(float)(vz-va)*t+0.5f));
        }
      } else {
        prUndoEnd();
        prFxDrag=PR_FX_NONE;
      }
      break;
    default:
      break;
  }

  // right-click: exact value
  if (ImGui::BeginPopup("##prFxCell")) {
    const PrFxInfo& c=prFxInfo(prFxLane,v.volMax);
    int r=ImClamp(prFxCellRow,0,v.patLen-1);
    int have=prFxGet(pat,r,c);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape,false)) ImGui::CloseCurrentPopup();
    if (ImGui::IsWindowAppearing()) {
      prFxCellText=(have>=0)?prFxText(c,have):"";
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::TextUnformatted(c.desc.c_str());
    ImGui::TextDisabled(_("row %d"),r);
    auto store=[&](int val) {
      prUndoBegin();
      prFxFull=!prFxSet(pat,r,c,val);
      prUndoEnd();
      ImGui::CloseCurrentPopup();
    };
    ImGui::SetNextItemWidth(90.0f*dpi);
    bool dec=(c.code==PR_LANE_VOL);
    if (ImGui::InputTextWithHint(dec?"##prFxCellV":"hex##prFxCellV","value",&prFxCellText,ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll|(dec?ImGuiInputTextFlags_CharsDecimal:ImGuiInputTextFlags_CharsHexadecimal))) {
      int val=0;
      if (sscanf(prFxCellText.c_str(),dec?"%d":"%x",&val)==1) store(ImClamp(val,0,c.xy?255:c.hi));
    }
    if (!c.xy && c.hi-c.lo<16) {
      for (int i=c.lo; i<=c.hi; i++) {
        String opt=prFxOption(c.desc,i);
        if (opt.empty()) continue;
        if (ImGui::MenuItem(fmt::sprintf("%s: %s",prFxText(c,i),opt).c_str(),NULL,have==i)) store(i);
      }
    }
    if (ImGui::MenuItem(_("Remove"),NULL,false,have>=0)) store(-1);
    ImGui::EndPopup();
  }
  ImGui::EndChild();
}
