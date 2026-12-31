#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commdlg.h>
#include <tlhelp32.h>
#include <algorithm>
#include <vector>
#include <cmath>
using std::min; using std::max;
#include <gdiplus.h>
using namespace Gdiplus;

// ---------------- config ----------------
struct Cfg {
  int style=0,len=10,thick=2,gap=4,outline=1,dot=0,alpha=100,ox=0,oy=0,allmon=1;
  COLORREF col=RGB(0,255,170), ocol=RGB(0,0,0);
  int ratio=2,stretch=1,rexit=0,lw=0,lh=0,lhz=0;
  int cfon=0,fsat=100,fcon=100,fbri=0,fwarm=0,autoxh=0,rtimer=1;
} C;

struct Sl { const wchar_t* n; int mn,mx; int* v; };
Sl SL[] = {
  {L"Size",2,60,&C.len},{L"Thickness",1,12,&C.thick},{L"Gap",0,30,&C.gap},
  {L"Outline",0,4,&C.outline},{L"Center dot",0,12,&C.dot},{L"Opacity %",10,100,&C.alpha},
  {L"Offset X",-50,50,&C.ox},{L"Offset Y",-50,50,&C.oy},
  {L"Saturation",0,200,&C.fsat},{L"Contrast",50,150,&C.fcon},{L"Brightness",-30,30,&C.fbri},{L"Warmth",-50,50,&C.fwarm},
};
const int NS = 12, N0 = 8;
COLORREF PRE[8] = {RGB(0,255,170),RGB(0,200,255),RGB(255,255,255),RGB(255,230,0),RGB(255,60,60),RGB(255,60,220),RGB(255,140,0),RGB(120,100,255)};
int PF[4][4] = {{100,100,0,0},{150,110,0,0},{110,100,0,30},{100,105,0,-30}};
const wchar_t* PN[4] = {L"Natural",L"Vivid",L"Warm",L"Cool"};

float SC = 1; const float W = 900, H = 500;
HWND hMain; bool gOn = true; int act = -1, hov = 0; COLORREF cust[16]; int page = 0;

static Color mk(COLORREF c, BYTE a){ return Color(a, GetRValue(c), GetGValue(c), GetBValue(c)); }
static Color AC1(int a=255){ return Color((BYTE)a,198,203,210); }
static Color AC2(int a=255){ return Color((BYTE)a,124,128,136); }
static Color Mix(Color a, Color b, float t){ return Color((BYTE)(a.GetA()+(b.GetA()-a.GetA())*t), (BYTE)(a.GetR()+(b.GetR()-a.GetR())*t), (BYTE)(a.GetG()+(b.GetG()-a.GetG())*t), (BYTE)(a.GetB()+(b.GetB()-a.GetB())*t)); }
static Color TXT(){ return Color(255,236,236,240); } static Color T2(){ return Color(255,176,176,184); } static Color DIM(){ return Color(255,120,120,128); }

void RR(GraphicsPath& p, float x, float y, float w, float h, float r) {
  if (r <= 0.01f) { p.AddRectangle(RectF(x,y,w,h)); return; }
  p.AddArc(x,y,2*r,2*r,180,90); p.AddArc(x+w-2*r,y,2*r,2*r,270,90);
  p.AddArc(x+w-2*r,y+h-2*r,2*r,2*r,0,90); p.AddArc(x,y+h-2*r,2*r,2*r,90,90); p.CloseFigure();
}

// ---------------- crosshair drawing ----------------
void Draw(Graphics& g, float cx, float cy) {
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  BYTE A = (BYTE)(C.alpha * 255 / 100);
  auto pass = [&](float e, COLORREF c) {
    SolidBrush b(mk(c, A)); float L=(float)C.len, T=(float)C.thick, G=(float)C.gap;
    if (C.style == 0 || C.style == 2) {
      g.FillRectangle(&b, cx-G-L-e, cy-T/2-e, L+2*e, T+2*e);
      g.FillRectangle(&b, cx+G-e,   cy-T/2-e, L+2*e, T+2*e);
      g.FillRectangle(&b, cx-T/2-e, cy-G-L-e, T+2*e, L+2*e);
      g.FillRectangle(&b, cx-T/2-e, cy+G-e,   T+2*e, L+2*e);
    }
    if (C.style == 1 || C.style == 2) {
      float r = (C.style == 1) ? L : L+G+6; Pen p(mk(c, A), T+2*e);
      g.DrawEllipse(&p, cx-r, cy-r, 2*r, 2*r);
    }
    if (C.style == 3) {
      Pen p(mk(c, A), T+2*e); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
      PointF pts[3] = {PointF(cx-L,cy+L*0.8f), PointF(cx,cy), PointF(cx+L,cy+L*0.8f)};
      g.DrawLines(&p, pts, 3);
    }
    if (C.dot > 0) { float r = C.dot/2.f + e; g.FillEllipse(&b, cx-r, cy-r, 2*r, 2*r); }
  };
  if (C.outline > 0) pass((float)C.outline, C.ocol);
  pass(0, C.col);
}

// ---------------- monitors / overlays ----------------
struct Mon { HWND h, ht; RECT r; }; std::vector<Mon> mons;
bool robOn = false; ULONGLONG timerStart = 0;
HWND NewOverlay() { return CreateWindowEx(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE, L"XhOverlay", L"", WS_POPUP, 0,0,256,256, 0,0,GetModuleHandle(0),0); }

void UpdateOverlay() {
  const int S = 256; HDC scr = GetDC(0);
  Bitmap bmp(S, S, PixelFormat32bppPARGB);
  { Graphics g(&bmp); g.Clear(Color(0,0,0,0)); Draw(g, S/2.f, S/2.f); }
  HBITMAP hb; bmp.GetHBITMAP(Color(0,0,0,0), &hb);
  HDC mem = CreateCompatibleDC(scr); HGDIOBJ old = SelectObject(mem, hb);
  SIZE sz = {S, S}; POINT src = {0,0}; BLENDFUNCTION bf = {AC_SRC_OVER,0,255,AC_SRC_ALPHA};
  for (auto& m : mons) {
    POINT pos = {(m.r.left+m.r.right)/2 - S/2 + C.ox, (m.r.top+m.r.bottom)/2 - S/2 + C.oy};
    UpdateLayeredWindow(m.h, scr, &pos, &sz, mem, &src, 0, &bf, ULW_ALPHA);
  }
  SelectObject(mem, old); DeleteObject(hb); DeleteDC(mem); ReleaseDC(0, scr);
}
BOOL CALLBACK MonCb(HMONITOR hm, HDC, LPRECT, LPARAM) {
  MONITORINFO mi = {sizeof(mi)}; GetMonitorInfo(hm, &mi);
  if (C.allmon || (mi.dwFlags & MONITORINFOF_PRIMARY)) { Mon m; m.r = mi.rcMonitor; m.h = NewOverlay(); m.ht = NewOverlay(); mons.push_back(m); }
  return TRUE;
}
void ApplyVis() { bool v = gOn && (!C.autoxh || robOn); for (auto& m : mons) ShowWindow(m.h, v ? SW_SHOWNOACTIVATE : SW_HIDE); }
void UpdateTimerWin();
void Rebuild() {
  for (auto& m : mons) { DestroyWindow(m.h); DestroyWindow(m.ht); } mons.clear();
  EnumDisplayMonitors(0, 0, MonCb, 0);
  ApplyVis(); UpdateOverlay(); UpdateTimerWin();
}
void SetOn(bool b) { gOn = b; ApplyVis(); InvalidateRect(hMain, 0, FALSE); }
void Refresh() { UpdateOverlay(); InvalidateRect(hMain, 0, FALSE); }

// ---------------- display / stretched resolution ----------------
struct ModeE { int w, h, hz; };
std::vector<ModeE> dlist; int dsel = -1, dscroll = 0, monIdx = -1, monN = 1, pend = 0, curW = 0, curH = 0, curHz = 0;
wchar_t monName[32] = L"", dmsg[64] = L"";
struct OrigE { wchar_t dev[32]; DEVMODE dm; }; std::vector<OrigE> origs;
const float RATV[6] = {16.f/9, 1.6f, 4.f/3, 1.25f, 1.5f, 2.37f}, RATT[6] = {0.02f, 0.02f, 0.02f, 0.02f, 0.02f, 0.08f};
static const int CAND[][3] = {
  {0,3840,2160},{0,2560,1440},{0,1920,1080},{0,1600,900},{0,1366,768},{0,1280,720},
  {1,2560,1600},{1,1920,1200},{1,1680,1050},{1,1440,900},{1,1280,800},
  {2,2048,1536},{2,1920,1440},{2,1600,1200},{2,1440,1080},{2,1280,960},{2,1152,864},{2,1024,768},{2,800,600},
  {3,1600,1280},{3,1280,1024},
  {4,2160,1440},{4,1920,1280},{4,1536,1024},{4,1440,960},
  {5,3840,1600},{5,3440,1440},{5,2560,1080}};
int MonCount() { DISPLAY_DEVICE dd = {sizeof(dd)}; int c = 0; for (int i = 0; EnumDisplayDevices(0, i, &dd, 0); i++) if (dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) c++; return c; }
bool MonNameAt(int idx, wchar_t* out) { DISPLAY_DEVICE dd = {sizeof(dd)}; int c = 0;
  for (int i = 0; EnumDisplayDevices(0, i, &dd, 0); i++) if (dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) { if (c == idx) { lstrcpy(out, dd.DeviceName); return true; } c++; }
  return false; }
void RefreshCur() {
  int n = MonCount(); monN = n; if (monIdx >= n || (monIdx < 0 && n < 2)) monIdx = 0;
  if (!MonNameAt(monIdx < 0 ? 0 : monIdx, monName)) monName[0] = 0;
  DEVMODE d = {}; d.dmSize = sizeof(d);
  if (EnumDisplaySettings(monName[0] ? monName : 0, ENUM_CURRENT_SETTINGS, &d)) { curW = d.dmPelsWidth; curH = d.dmPelsHeight; curHz = d.dmDisplayFrequency; }
}
void BuildOne(const wchar_t* dev, std::vector<ModeE>& out) {
  float rt = RATV[C.ratio], tol = RATT[C.ratio];
  DEVMODE c0 = {}; c0.dmSize = sizeof(c0); EnumDisplaySettings(dev, ENUM_CURRENT_SETTINGS, &c0); int hzc = (int)c0.dmDisplayFrequency;
  DEVMODE dm = {}; dm.dmSize = sizeof(dm);
  for (int i = 0; EnumDisplaySettings(dev, i, &dm); i++) {
    if (dm.dmBitsPerPel < 32 || dm.dmPelsHeight == 0 || dm.dmPelsWidth < 640) continue;
    float r = (float)dm.dmPelsWidth / dm.dmPelsHeight; if (fabsf(r - rt) > tol) continue;
    int w = (int)dm.dmPelsWidth, h = (int)dm.dmPelsHeight, hz = (int)dm.dmDisplayFrequency; bool found = false;
    for (auto& e : out) if (e.w == w && e.h == h) { found = true; if (hz == hzc) e.hz = hz; else if (e.hz != hzc && hz > e.hz) e.hz = hz; break; }
    if (!found) { ModeE e = {w, h, hz}; out.push_back(e); }
  }
  for (auto& c : CAND) {
    if (c[0] != C.ratio) continue; bool have = false; for (auto& e : out) if (e.w == c[1] && e.h == c[2]) have = true; if (have) continue;
    DEVMODE t = c0; t.dmPelsWidth = c[1]; t.dmPelsHeight = c[2]; t.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_BITSPERPEL;
    if (ChangeDisplaySettingsEx(dev, &t, 0, CDS_TEST, 0) == DISP_CHANGE_SUCCESSFUL) { ModeE e = {c[1], c[2], hzc}; out.push_back(e); }
  }
}
void BuildList() {
  RefreshCur(); dlist.clear(); dsel = -1; dscroll = 0; dmsg[0] = 0;
  if (monIdx < 0) {
    for (int i = 0; i < monN; i++) { wchar_t nm[32]; if (!MonNameAt(i, nm)) continue; std::vector<ModeE> t; BuildOne(nm, t);
      for (auto& e : t) { bool have = false; for (auto& d : dlist) if (d.w == e.w && d.h == e.h) have = true; if (!have) dlist.push_back(e); } }
  } else BuildOne(monName[0] ? monName : 0, dlist);
  std::sort(dlist.begin(), dlist.end(), [](const ModeE& a, const ModeE& b) { return a.w*a.h > b.w*b.h; });
}
void ApplyE(ModeE e) {
  if (monIdx < 0) { int n = MonCount(), ok = 0;
    for (int i = 0; i < n; i++) { wchar_t nm[32]; if (!MonNameAt(i, nm)) continue;
      DEVMODE cur = {}; cur.dmSize = sizeof(cur); if (!EnumDisplaySettings(nm, ENUM_CURRENT_SETTINGS, &cur)) continue;
      int hzs[2] = {(int)cur.dmDisplayFrequency, e.hz};
      for (int k = 0; k < 2; k++) {
        DEVMODE dm = cur; dm.dmPelsWidth = e.w; dm.dmPelsHeight = e.h; dm.dmDisplayFrequency = hzs[k];
        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_BITSPERPEL | DM_DISPLAYFIXEDOUTPUT;
        dm.dmDisplayFixedOutput = C.stretch ? 2 : 0;
        if (ChangeDisplaySettingsEx(nm, &dm, 0, CDS_TEST, 0) != DISP_CHANGE_SUCCESSFUL) continue;
        bool have = false; for (auto& o : origs) if (!lstrcmp(o.dev, nm)) have = true;
        if (!have) { OrigE o = {}; lstrcpy(o.dev, nm); o.dm = cur; origs.push_back(o); }
        if (ChangeDisplaySettingsEx(nm, &dm, 0, 0, 0) == DISP_CHANGE_SUCCESSFUL) ok++; break;
      }
    }
    if (ok == 0) lstrcpy(dmsg, L"No display supports that mode"); else { dmsg[0] = 0; pend = 10; SetTimer(hMain, 2, 1000, 0); } RefreshCur(); return;
  }
  const wchar_t* dev = monName[0] ? monName : 0; DEVMODE cur = {}; cur.dmSize = sizeof(cur); EnumDisplaySettings(dev, ENUM_CURRENT_SETTINGS, &cur);
  DEVMODE dm = cur; dm.dmPelsWidth = e.w; dm.dmPelsHeight = e.h; dm.dmDisplayFrequency = e.hz;
  dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_BITSPERPEL | DM_DISPLAYFIXEDOUTPUT; dm.dmDisplayFixedOutput = C.stretch ? 2 : 0;
  if (ChangeDisplaySettingsEx(dev, &dm, 0, CDS_TEST, 0) != DISP_CHANGE_SUCCESSFUL) { lstrcpy(dmsg, L"That mode isn't supported here"); return; }
  bool have = false; for (auto& o : origs) if (!lstrcmp(o.dev, dev ? dev : L"")) have = true;
  if (!have) { OrigE o = {}; lstrcpy(o.dev, dev ? dev : L""); o.dm = cur; origs.push_back(o); }
  if (ChangeDisplaySettingsEx(dev, &dm, 0, 0, 0) == DISP_CHANGE_SUCCESSFUL) { dmsg[0] = 0; pend = 10; SetTimer(hMain, 2, 1000, 0); } else lstrcpy(dmsg, L"Windows rejected the change");
  RefreshCur();
}
void ApplyMode() { if (dsel < 0 || dsel >= (int)dlist.size()) return; C.lw = dlist[dsel].w; C.lh = dlist[dsel].h; C.lhz = dlist[dsel].hz; ApplyE(dlist[dsel]); }
void RestoreMode() {
  pend = 0; KillTimer(hMain, 2);
  for (int i = (int)origs.size() - 1; i >= 0; i--) ChangeDisplaySettingsEx(origs[i].dev, &origs[i].dm, 0, 0, 0);
  if (origs.empty()) ChangeDisplaySettingsEx(0, 0, 0, 0, 0); origs.clear();
  dmsg[0] = 0; RefreshCur();
}
void DispTick() { if (--pend <= 0) RestoreMode(); InvalidateRect(hMain, 0, FALSE); }

// ---------------- Rob Run: detection, color filter, raid timer ----------------
int kills = 0, exts = 0, deaths = 0;
bool RobRunning() {
  HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); if (sn == INVALID_HANDLE_VALUE) return false;
  PROCESSENTRY32 pe = {sizeof(pe)}; bool f = false;
  if (Process32First(sn, &pe)) do { if (!lstrcmpi(pe.szExeFile, L"ROB RUN.exe")) f = true; } while (!f && Process32Next(sn, &pe));
  CloseHandle(sn); return f;
}
struct MagFx { float t[5][5]; };
typedef BOOL (WINAPI *FnB)(); typedef BOOL (WINAPI *FnFx)(const MagFx*);
HMODULE hMag = 0; FnB pInit = 0, pUn = 0; FnFx pFx = 0; bool magOn = false;
void ApplyFilter() {
  bool want = C.cfon && robOn;
  if (!want) { if (magOn) { MagFx id = {}; for (int i = 0; i < 5; i++) id.t[i][i] = 1.f; pFx(&id); pUn(); magOn = false; } return; }
  if (!hMag) { hMag = LoadLibrary(L"magnification.dll"); if (!hMag) return;
    pInit = (FnB)GetProcAddress(hMag, "MagInitialize"); pUn = (FnB)GetProcAddress(hMag, "MagUninitialize"); pFx = (FnFx)GetProcAddress(hMag, "MagSetFullscreenColorEffect"); }
  if (!pInit || !pUn || !pFx) return;
  if (!magOn) { if (!pInit()) return; magOn = true; }
  float sa = C.fsat/100.f, co = C.fcon/100.f, br = C.fbri/100.f, w = C.fwarm/50.f, lr = .3086f, lg = .6094f, lb = .0820f;
  float sat[3][3] = {{(1-sa)*lr+sa,(1-sa)*lr,(1-sa)*lr},{(1-sa)*lg,(1-sa)*lg+sa,(1-sa)*lg},{(1-sa)*lb,(1-sa)*lb,(1-sa)*lb+sa}};
  float cs[3] = {1+0.2f*w, 1.f, 1-0.2f*w}; MagFx m = {};
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m.t[i][j] = sat[i][j]*cs[j]*co;
  m.t[3][3] = 1.f; for (int j = 0; j < 3; j++) m.t[4][j] = (0.5f - 0.5f*co) + br; m.t[4][4] = 1.f;
  pFx(&m);
}
void UpdateTimerWin() {
  if (!(robOn && C.rtimer)) { for (auto& m : mons) ShowWindow(m.ht, SW_HIDE); return; }
  const int Wt = 180, Ht = 62; long long sec = (long long)((GetTickCount64() - timerStart) / 1000); wchar_t t[24];
  if (sec >= 3600) wsprintf(t, L"%d:%02d:%02d", (int)(sec/3600), (int)(sec/60%60), (int)(sec%60)); else wsprintf(t, L"%02d:%02d", (int)(sec/60), (int)(sec%60));
  Bitmap bmp(Wt, Ht, PixelFormat32bppPARGB);
  { Graphics g(&bmp); g.Clear(Color(0,0,0,0)); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    SolidBrush bg(Color(170,6,6,7)); g.FillRectangle(&bg, 1.f, 1.f, Wt-2.f, Ht-2.f); Pen bd(Color(90,255,255,255), 1.f); g.DrawRectangle(&bd, 0.5f, 0.5f, Wt-1.f, Ht-1.f);
    FontFamily ff(L"Segoe UI"); Font f1(&ff, 20.f, FontStyleBold, UnitPixel); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    SolidBrush tb(Color(255,235,235,240)); g.DrawString(t, -1, &f1, PointF(Wt/2.f, 20.f), &sf, &tb);
    wchar_t ked[48]; wsprintf(ked, L"K %d   E %d   D %d", kills, exts, deaths); Font f2(&ff, 13.f, FontStyleRegular, UnitPixel);
    SolidBrush kb(Color(230,205,210,218)); g.DrawString(ked, -1, &f2, PointF(Wt/2.f, 44.f), &sf, &kb); }
  HBITMAP hb; bmp.GetHBITMAP(Color(0,0,0,0), &hb); HDC scr = GetDC(0); HDC mem = CreateCompatibleDC(scr); HGDIOBJ old = SelectObject(mem, hb);
  SIZE sz = {Wt, Ht}; POINT src = {0,0}; BLENDFUNCTION bf = {AC_SRC_OVER,0,255,AC_SRC_ALPHA};
  for (auto& m : mons) { POINT pos = {(m.r.left+m.r.right)/2 - Wt/2, m.r.top + 14}; UpdateLayeredWindow(m.ht, scr, &pos, &sz, mem, &src, 0, &bf, ULW_ALPHA); ShowWindow(m.ht, SW_SHOWNOACTIVATE); }
  SelectObject(mem, old); DeleteObject(hb); DeleteDC(mem); ReleaseDC(0, scr);
}
void RobPoll() {
  bool now = RobRunning();
  if (now != robOn) { robOn = now; if (now) { timerStart = GetTickCount64(); kills = exts = deaths = 0; } ApplyFilter(); ApplyVis(); UpdateTimerWin(); if (!now && page == 2) page = 0; InvalidateRect(hMain, 0, FALSE); }
  else if (robOn) UpdateTimerWin();
}

// ---------------- settings ----------------
void Ini(bool save) {
  wchar_t path[MAX_PATH]; GetModuleFileName(0, path, MAX_PATH);
  wchar_t* d = wcsrchr(path, L'\\'); if (d) *d = 0; wcscat(path, L"\\lezy.ini");
  for (int i = 0; i < NS; i++) { wchar_t buf[32];
    if (save) { wsprintf(buf, L"%d", *SL[i].v); WritePrivateProfileString(L"Crosshair", SL[i].n, buf, path); }
    else { wchar_t b2[32]; GetPrivateProfileString(L"Crosshair", SL[i].n, L"", b2, 32, path); if (b2[0]) *SL[i].v = _wtoi(b2); } }
  struct E { const wchar_t* n; int* v; }; E ex[] = {{L"Style",&C.style},{L"Color",(int*)&C.col},{L"OutlineColor",(int*)&C.ocol},{L"AllMonitors",&C.allmon},
    {L"Ratio",&C.ratio},{L"Stretch",&C.stretch},{L"RestoreOnExit",&C.rexit},{L"ColorFilter",&C.cfon},{L"CrosshairOnlyInGame",&C.autoxh},{L"RaidTimer",&C.rtimer}};
  for (auto& e : ex) { wchar_t buf[32];
    if (save) { wsprintf(buf, L"%d", *e.v); WritePrivateProfileString(L"Crosshair", e.n, buf, path); }
    else { wchar_t b2[32]; GetPrivateProfileString(L"Crosshair", e.n, L"", b2, 32, path); if (b2[0]) *e.v = _wtoi(b2); } }
}
void PickColor(COLORREF& c) {
  CHOOSECOLOR cc = {sizeof(cc)}; cc.hwndOwner = hMain; cc.rgbResult = c; cc.lpCustColors = cust; cc.Flags = CC_RGBINIT | CC_FULLOPEN;
  if (ChooseColor(&cc)) { c = cc.rgbResult; Refresh(); }
}

// ---------------- UI widgets ----------------
struct Hit { float x,y,w,h; int id; }; std::vector<Hit> hits; int hoverId = 0; float slTx[32], slTw[32];
enum { H_NAV=100, H_MIN=180, H_CLOSE, H_STYLE=200, H_COL=210, H_OCOL, H_PRE=220, H_OVERLAY=230, H_ALLMON,
  H_RATIO=240, H_DROW=250, H_MONSEL=260, H_APPLY, H_RESTORE, H_STRETCH, H_REXIT,
  H_FP=270, H_CFON=280, H_AUTOXH, H_RTIMER, H_RESET, H_SAVESET=300, H_RESETSET, H_SL=1000 };
void AH(float x, float y, float w, float h, int id) { Hit t = {x,y,w,h,id}; hits.push_back(t); }
int HitAt(float x, float y) { for (int i = (int)hits.size()-1; i >= 0; i--) { const Hit& t = hits[i]; if (x>=t.x && x<t.x+t.w && y>=t.y && y<t.y+t.h) return t.id; } return 0; }
bool Hv(int id) { return hoverId == id; }
void T(Graphics& g, const wchar_t* s, float x, float y, float sz, Color c, int al=0, bool bold=false) {
  FontFamily ff(L"Segoe UI"); Font f(&ff, sz, bold?FontStyleBold:FontStyleRegular, UnitPixel);
  StringFormat sf; sf.SetAlignment(al==0?StringAlignmentNear:al==1?StringAlignmentCenter:StringAlignmentFar); sf.SetLineAlignment(StringAlignmentCenter);
  SolidBrush b(c); g.DrawString(s,-1,&f,PointF(x,y),&sf,&b);
}
void Card(Graphics& g, float x, float y, float w, float h, const wchar_t* title) {
  SolidBrush b(Color(255,22,22,24)); g.FillRectangle(&b, x, y, w, h); Pen pn(Color(255,48,48,52), 1.f); g.DrawRectangle(&pn, x+0.5f, y+0.5f, w-1.f, h-1.f);
  float ck = 8; Pen cp(AC1(150), 1.2f);
  g.DrawLine(&cp, x, y+ck, x, y); g.DrawLine(&cp, x, y, x+ck, y); g.DrawLine(&cp, x+w-ck, y, x+w, y); g.DrawLine(&cp, x+w, y, x+w, y+ck);
  if (title) { T(g, title, x+16, y+21, 11.f, T2(), 0, true); Pen ul(Color(255,40,40,44), 1.f); g.DrawLine(&ul, x+14, y+38, x+w-14, y+38); }
}
void Btn(Graphics& g, int id, float x, float y, float w, float h, const wchar_t* s, bool prim=false) {
  float hv = Hv(id) ? 1.f : 0.f; GraphicsPath p; RR(p, x, y, w, h, 0);
  if (prim) { SolidBrush b(Mix(AC1(235), AC2(235), 0.5f)); g.FillPath(&b, &p); Pen pn(Mix(AC1(), AC2(), 0.5f), 1.f); g.DrawPath(&pn, &p); }
  else { SolidBrush b(Mix(Color(255,27,27,29), Color(255,38,38,41), hv)); g.FillPath(&b, &p); Pen pn(Mix(Color(255,52,52,55), AC1(160), hv), 1.f); g.DrawPath(&pn, &p); }
  T(g, s, x+w/2, y+h/2, 12.f, prim ? Color(255,10,10,12) : TXT(), 1, prim); AH(x,y,w,h,id);
}
void Chip(Graphics& g, int id, float x, float y, float w, float h, const wchar_t* s, bool sel) {
  bool hv = Hv(id); GraphicsPath p; RR(p, x, y, w, h, 0);
  SolidBrush b(sel ? Color(255,38,38,42) : (hv ? Color(255,32,32,35) : Color(255,24,24,26))); g.FillPath(&b, &p);
  Pen pn(sel ? AC1() : Color(255,50,50,54), 1.f); g.DrawPath(&pn, &p);
  if (sel) { SolidBrush ub(AC1()); g.FillRectangle(&ub, x+3, y+h-2.5f, w-6, 1.6f); }
  T(g, s, x+w/2, y+h/2-0.5f, 11.5f, sel ? TXT() : T2(), 1, sel); AH(x,y,w,h,id);
}
void Swatch(Graphics& g, int id, float x, float y, float sz, COLORREF c) { SolidBrush b(mk(c,255)); g.FillRectangle(&b,x,y,sz,sz); Pen pn(Hv(id)?Color(255,255,255,255):Color(150,255,255,255),1.6f); g.DrawRectangle(&pn,x,y,sz,sz); AH(x,y,sz,sz,id); }
void Dot(Graphics& g, int id, float x, float y, float sz, COLORREF c, bool sel) { SolidBrush b(mk(c,255)); g.FillRectangle(&b,x,y,sz,sz); Pen pn(sel?Color(255,255,255,255):Color(70,255,255,255),sel?2.f:1.f); g.DrawRectangle(&pn,x,y,sz,sz); AH(x-2,y-2,sz+4,sz+4,id); }
void Tgl(Graphics& g, int id, float lx, float cy, float rx, const wchar_t* label, bool on) {
  T(g, label, lx, cy, 12.f, T2()); float sx = rx-40; GraphicsPath p; RR(p, sx, cy-7, 40, 14, 0);
  SolidBrush off(Hv(id) ? Color(255,42,42,46) : Color(255,30,30,32)); g.FillPath(&off, &p); Pen trk(Color(255,52,52,55), 1.f); g.DrawPath(&trk, &p);
  if (on) { GraphicsPath fp; RR(fp, sx+1, cy-6, 38, 12, 0); SolidBrush b(Mix(AC1(), AC2(), 0.5f)); g.FillPath(&b, &fp); }
  float kx = on ? sx+33 : sx+7; SolidBrush sh(Color(80,0,0,0)); g.FillRectangle(&sh, kx-5.5f, cy-5.5f, 11.f, 11.f);
  SolidBrush k(on ? Color(255,12,12,14) : Color(255,210,210,214)); g.FillRectangle(&k, kx-6.f, cy-6.f, 12.f, 12.f); AH(lx-8, cy-15, rx-lx+16, 30, id);
}
void Slid(Graphics& g, int idx, float lx, float cy, float tx, float tw, float vx) {
  T(g, SL[idx].n, lx, cy, 12.f, T2()); float t = (float)(*SL[idx].v - SL[idx].mn) / (SL[idx].mx - SL[idx].mn);
  SolidBrush tb(Color(255,38,38,40)); g.FillRectangle(&tb, tx, cy-1.f, tw, 2.f);
  if (t > 0.005f) { SolidBrush fb(Mix(AC1(), AC2(), 0.4f)); g.FillRectangle(&fb, tx, cy-1.f, tw*t, 2.f); }
  float kx = tx + tw*t; SolidBrush kn(Color(255,235,235,238)); g.FillRectangle(&kn, kx-5.5f, cy-5.5f, 11.f, 11.f); Pen kpn(Color(255,60,60,64),1.f); g.DrawRectangle(&kpn, kx-5.5f, cy-5.5f, 11.f, 11.f);
  wchar_t v[16]; wsprintf(v, L"%d", *SL[idx].v); T(g, v, vx, cy, 12.f, AC1(), 2, true); slTx[idx] = tx; slTw[idx] = tw; AH(tx-8, cy-12, tw+16, 24, H_SL+idx);
}
void TopTab(Graphics& g, int pg, const wchar_t* n, float x, float w) {
  bool sel = page == pg; bool hv = Hv(H_NAV+pg); Pen bd(Color(255,38,38,42), 1.f); g.DrawRectangle(&bd, x+0.5f, 40.5f, w-1.f, 25.f);
  if (sel) { SolidBrush fb(Color(255,34,34,37)); g.FillRectangle(&fb, x, 41.f, w, 26.f); SolidBrush ind(AC1()); g.FillRectangle(&ind, x+2, 64.f, w-4, 2.f); }
  else if (hv) { SolidBrush hb(Color(255,27,27,29)); g.FillRectangle(&hb, x, 41.f, w, 26.f); }
  T(g, n, x+w/2, 54.f, 11.5f, sel ? TXT() : T2(), 1, sel); AH(x, 41, w, 26, H_NAV+pg);
}
void Preview(Graphics& g, float x, float y, float w, float h) {
  GraphicsPath pp; RR(pp,x,y,w,h,0); GraphicsState st = g.Save(); g.SetClip(&pp);
  LinearGradientBrush pb(PointF(x,y), PointF(x+w,y+h), Color(255,15,15,17), Color(255,22,22,25)); g.FillPath(&pb,&pp);
  Pen gr(Color(14,255,255,255),1); for (float i=0;i<=w;i+=26) g.DrawLine(&gr,x+i,y,x+i,y+h); for (float j=0;j<=h;j+=26) g.DrawLine(&gr,x,y+j,x+w,y+j);
  SolidBrush w1(Color(255,220,221,224)), r1(Color(255,110,112,117)), g1(Color(255,72,74,78));
  g.FillRectangle(&w1, x+w-58, y+16, 38.f, 38.f); g.FillRectangle(&r1, x+16, y+h-56, 50.f, 36.f); g.FillRectangle(&g1, x+w-74, y+h-48, 52.f, 30.f);
  Draw(g, x+w/2, y+h/2); g.Restore(st); Pen bd(Color(255,48,48,51),1); g.DrawRectangle(&bd,x+0.5f,y+0.5f,w-1.f,h-1.f);
  float cl=14; Pen cp(AC1(190),1.6f);
  g.DrawLine(&cp,x+2,y+2,x+2+cl,y+2); g.DrawLine(&cp,x+2,y+2,x+2,y+2+cl);
  g.DrawLine(&cp,x+w-2,y+2,x+w-2-cl,y+2); g.DrawLine(&cp,x+w-2,y+2,x+w-2,y+2+cl);
  g.DrawLine(&cp,x+2,y+h-2,x+2+cl,y+h-2); g.DrawLine(&cp,x+2,y+h-2,x+2,y+h-2-cl);
  g.DrawLine(&cp,x+w-2,y+h-2,x+w-2-cl,y+h-2); g.DrawLine(&cp,x+w-2,y+h-2,x+w-2,y+h-2-cl);
}

// ---------------- pages ----------------
void PageCross(Graphics& g) {
  // Compact editor on the left, preview docked on the right in the SAME window.
  Card(g, 16, 78, 560, 406, L"CROSSHAIR");

  T(g, L"STYLE", 32, 126, 10.5f, DIM(), 0, true);
  const wchar_t* sn[4] = {L"Cross",L"Ring",L"Both",L"Chevron"};
  for (int i=0;i<4;i++) Chip(g, H_STYLE+i, 32+i*130.f, 146, 120, 34, sn[i], C.style==i);

  // Only the essential sliders are shown in the main view.
  Slid(g, 0, 32, 208, 130, 300, 468);  // Size
  Slid(g, 1, 32, 252, 130, 300, 468);  // Thickness
  Slid(g, 2, 32, 296, 130, 300, 468);  // Gap
  Slid(g, 5, 32, 340, 130, 300, 468);  // Opacity

  T(g, L"COLOR", 32, 384, 10.5f, DIM(), 0, true);
  const float sw = 26.f;
  for (int i=0;i<8;i++) Dot(g, H_PRE+i, 32+i*34.f, 402, sw, PRE[i], PRE[i]==C.col);
  Btn(g, H_COL, 318, 398, 108, 34, L"Custom");
  Btn(g, H_OCOL, 434, 398, 124, 34, L"Outline");

  Btn(g, H_SAVESET, 32, 446, 250, 28, L"Save Settings");
  Btn(g, H_RESETSET, 292, 446, 266, 28, L"Reset");

  // Preview stays attached to this layout; it is not a second top-level window.
  Card(g, 592, 78, 292, 406, L"PREVIEW");
  T(g, L"LIVE VIEW", 610, 126, 10.5f, DIM(), 0, true);
  Preview(g, 610, 146, 256, 222);
  T(g, L"OVERLAY", 610, 394, 10.5f, DIM(), 0, true);
  T(g, gOn ? L"ACTIVE" : L"PAUSED", 866, 394, 11.5f,
    gOn ? Color(255,0,220,185) : DIM(), 2, true);
  Tgl(g, H_OVERLAY, 610, 430, 866, L"Enable overlay   F8", gOn);
  Tgl(g, H_ALLMON, 610, 462, 866, L"All monitors", C.allmon!=0);
}
void PageDisp(Graphics& g) {
  Card(g, 16, 76, 688, 388, L"STRETCHED RESOLUTION"); const wchar_t* rn[6] = {L"16:9",L"16:10",L"4:3",L"5:4",L"3:2",L"21:9"};
  for (int i=0;i<6;i++) Chip(g, H_RATIO+i, 32+i*90.f, 106, 84, 26, rn[i], C.ratio==i);
  int total = (int)dlist.size(); if (total==0) T(g, L"No supported modes for this ratio", 360, 220, 12.f, DIM(), 1);
  for (int r=0;r<6 && dscroll+r<total;r++) { const ModeE& e = dlist[dscroll+r]; float y0 = 146+r*32.f; bool sel = dscroll+r==dsel;
    GraphicsPath rp; RR(rp,32,y0,640,28,0); SolidBrush rb(sel?Color(255,34,34,37):(Hv(H_DROW+r)?Color(255,28,28,31):Color(255,24,24,26))); g.FillPath(&rb,&rp);
    if (sel) { Pen pn(AC1(),1.f); g.DrawPath(&pn,&rp); }
    wchar_t v[48]; wsprintf(v, L"%d \u00d7 %d", e.w, e.h); T(g, v, 48, y0+14, 13.f, sel?TXT():T2(), 0, sel);
    wsprintf(v, L"%d Hz", e.hz); T(g, v, 656, y0+14, 12.f, DIM(), 2); AH(32,y0,640,28,H_DROW+r); }
  wchar_t st[96]; Color sc = Hv(H_MONSEL)?TXT():T2();
  if (pend>0) { wsprintf(st, L"Keep this resolution?  Reverting in %ds", pend); sc = AC1(); }
  else if (dmsg[0]) { lstrcpy(st, dmsg); sc = Color(255,255,170,120); }
  else if (monIdx<0) wsprintf(st, L"All displays (%d)  \u2022  click to switch  \u203a", monN);
  else wsprintf(st, L"Display %d:  %d \u00d7 %d @ %d Hz  \u203a", monIdx+1, curW, curH, curHz);
  T(g, st, 34, 368, 12.f, sc); AH(24,356,620,24,H_MONSEL);
  bool can = pend>0 || dsel>=0; Btn(g, H_APPLY, 32, 392, 200, 36, pend>0?L"Keep":L"Apply", can); Btn(g, H_RESTORE, 240, 392, 200, 36, pend>0?L"Revert":L"Restore");
  Tgl(g, H_STRETCH, 32, 452, 688, L"Stretch to fill screen", C.stretch!=0);
}
void PageRob(Graphics& g) {
  Card(g, 16, 76, 440, 388, L"ROB RUN COLOR FILTER"); T(g, L"ROB RUN.exe detected", 32, 106, 12.f, Color(255,200,235,215));
  for (int i=0;i<4;i++) Chip(g, H_FP+i, 32+i*102.f, 128, 96, 26, PN[i], C.fsat==PF[i][0]&&C.fcon==PF[i][1]&&C.fbri==PF[i][2]&&C.fwarm==PF[i][3]);
  for (int k=0;k<4;k++) Slid(g, 8+k, 32, 184+k*32.f, 110, 220, 350);
  Tgl(g, H_CFON, 32, 334, 440-16, L"Color filter   Ctrl+Alt+C", C.cfon!=0); Tgl(g, H_AUTOXH, 32, 370, 440-16, L"Crosshair only in game", C.autoxh!=0);
  T(g, L"Screen tint only - never touches the game.", 32, 414, 11.f, DIM());
  Card(g, 464, 76, 240, 388, L"RAID TIMER"); long long sec=(long long)((GetTickCount64()-timerStart)/1000);
  wchar_t tt[24]; wsprintf(tt, L"%02d:%02d", (int)(sec/60), (int)(sec%60)); T(g, tt, 584, 132, 28.f, AC1(), 1, true);
  wchar_t kd[48]; wsprintf(kd, L"K %d   E %d   D %d", kills, exts, deaths); T(g, kd, 584, 168, 12.f, T2(), 1);
  T(g, L"Ctrl+Alt+K / E / D add to each count.", 480, 206, 10.5f, DIM());
  Tgl(g, H_RTIMER, 480, 300, 688, L"Show raid timer   Ctrl+Alt+R", C.rtimer!=0);
  Btn(g, H_RESET, 480, 336, 184, 32, L"Reset counts");
}

// ---------------- act / window ----------------
void GoPage(int p) { if (p==page) return; page=p; if (p==1) BuildList(); hits.clear(); InvalidateRect(hMain,0,FALSE); }
void SetSliderX(int i, float x) { float t=(x-slTx[i])/slTw[i]; if(t<0)t=0; if(t>1)t=1; *SL[i].v = SL[i].mn + (int)(t*(SL[i].mx-SL[i].mn)+0.5f); }
void Act(HWND h, int id, float x) {
  if (id>=H_SL && id<H_SL+32) { int i=id-H_SL; act=i; SetCapture(h); SetSliderX(i,x); if(i>=8) ApplyFilter(); Refresh(); return; }
  if (id>=H_NAV && id<H_NAV+3) { GoPage(id-H_NAV); return; }
  if (id>=H_STYLE && id<H_STYLE+4) { C.style=id-H_STYLE; Refresh(); return; }
  if (id>=H_PRE && id<H_PRE+8) { C.col=PRE[id-H_PRE]; Refresh(); return; }
  if (id>=H_RATIO && id<H_RATIO+6) { if (id-H_RATIO!=C.ratio) { C.ratio=id-H_RATIO; BuildList(); } InvalidateRect(h,0,FALSE); return; }
  if (id>=H_DROW && id<H_DROW+6) { if (dscroll+(id-H_DROW)<(int)dlist.size()) { dsel=dscroll+(id-H_DROW); dmsg[0]=0; } InvalidateRect(h,0,FALSE); return; }
  if (id>=H_FP && id<H_FP+4) { int i=id-H_FP; C.fsat=PF[i][0]; C.fcon=PF[i][1]; C.fbri=PF[i][2]; C.fwarm=PF[i][3]; ApplyFilter(); Refresh(); return; }
  switch (id) {
  case H_MIN: ShowWindow(h, SW_MINIMIZE); break; case H_CLOSE: DestroyWindow(h); break;
  case H_COL: PickColor(C.col); break; case H_OCOL: PickColor(C.ocol); break;
  case H_OVERLAY: SetOn(!gOn); break; case H_ALLMON: C.allmon=!C.allmon; Rebuild(); InvalidateRect(h,0,FALSE); break;
  case H_MONSEL: { monIdx++; int n=MonCount(); if (monIdx>=n) monIdx = n>1 ? -1 : 0; BuildList(); InvalidateRect(h,0,FALSE); break; }
  case H_APPLY: if (pend>0) { pend=0; KillTimer(h,2); } else ApplyMode(); InvalidateRect(h,0,FALSE); break;
  case H_RESTORE: RestoreMode(); InvalidateRect(h,0,FALSE); break;
  case H_STRETCH: C.stretch=!C.stretch; InvalidateRect(h,0,FALSE); break;
  case H_CFON: C.cfon=!C.cfon; ApplyFilter(); InvalidateRect(h,0,FALSE); break;
  case H_AUTOXH: C.autoxh=!C.autoxh; ApplyVis(); InvalidateRect(h,0,FALSE); break;
  case H_RTIMER: C.rtimer=!C.rtimer; UpdateTimerWin(); InvalidateRect(h,0,FALSE); break;
  case H_RESET: kills=exts=deaths=0; UpdateTimerWin(); InvalidateRect(h,0,FALSE); break;
  case H_SAVESET: Ini(true); InvalidateRect(h,0,FALSE); break;
  case H_RESETSET:
    C = Cfg{};
    Ini(true);
    ApplyFilter();
    Rebuild();
    Refresh();
    InvalidateRect(h,0,FALSE);
    break;
  }
}
void Render(Graphics& g) {
  hits.clear(); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
  SolidBrush bg(Color(255,10,10,12)); g.FillRectangle(&bg, 0.f, 0.f, W, H);
  T(g, L"lezy.ware", 16, 22, 17.f, TXT(), 0, true); T(g, L"— crosshair", 108, 23, 12.f, DIM(), 0, true);
  bool hm = Hv(H_MIN), hc = Hv(H_CLOSE); if (hm) { SolidBrush hb(Color(60,255,255,255)); g.FillRectangle(&hb, W-66.f, 12.f, 22.f, 22.f); } if (hc) { SolidBrush hb(Color(190,235,60,80)); g.FillRectangle(&hb, W-34.f, 12.f, 22.f, 22.f); }
  Pen gl(Color(220,232,234,244), 1.5f); g.DrawLine(&gl, W-57.f, 23.f, W-47.f, 23.f); g.DrawLine(&gl, W-27.f, 18.f, W-17.f, 28.f); g.DrawLine(&gl, W-17.f, 18.f, W-27.f, 28.f);
  AH(W-66,12,22,22,H_MIN); AH(W-34,12,22,22,H_CLOSE);
  Pen tl(Color(255,34,34,38),1); g.DrawLine(&tl, 0.f, 40.f, W, 40.f);
  struct NavI { int pg; const wchar_t* n; }; std::vector<NavI> nav = {{0,L"Crosshair"},{1,L"Display"}}; if (robOn) nav.push_back({2,L"Rob Run"});
  float tw = (W-32.f)/nav.size(), tx = 16; for (auto& n : nav) { TopTab(g, n.pg, n.n, tx, tw); tx += tw; }
  switch (page) { case 0: PageCross(g); break; case 1: PageDisp(g); break; case 2: PageRob(g); break; }
  Pen fp(Color(255,42,42,46), 1.f); g.DrawRectangle(&fp, 0.5f, 0.5f, W-1.f, H-1.f);
}

LRESULT CALLBACK EdProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case WM_ERASEBKGND: return 1;
  case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h,&ps); RECT cr; GetClientRect(h,&cr);
    Bitmap buf(cr.right, cr.bottom, PixelFormat32bppPARGB); { Graphics g(&buf); g.ScaleTransform(SC,SC); Render(g); }
    Graphics gg(dc); gg.DrawImage(&buf,0,0,cr.right,cr.bottom); EndPaint(h,&ps); return 0; }
  case WM_NCHITTEST: { POINT p={(short)LOWORD(l),(short)HIWORD(l)}; ScreenToClient(h,&p); float x=p.x/SC,y=p.y/SC;
    if (y<40 && x>=0 && x<W && HitAt(x,y)==0) return HTCAPTION; return HTCLIENT; }
  case WM_MOUSEMOVE: { float x=(short)LOWORD(l)/SC,y=(short)HIWORD(l)/SC; TRACKMOUSEEVENT te={sizeof(te),TME_LEAVE,h,0}; TrackMouseEvent(&te);
    if (act>=0) { SetSliderX(act,x); if(act>=8) ApplyFilter(); Refresh(); } else { int id=HitAt(x,y); if (id!=hoverId) { hoverId=id; InvalidateRect(h,0,FALSE); } } return 0; }
  case WM_MOUSELEAVE: hoverId=0; InvalidateRect(h,0,FALSE); return 0;
  case WM_LBUTTONDOWN: { SetFocus(h); float x=(short)LOWORD(l)/SC,y=(short)HIWORD(l)/SC; int id=HitAt(x,y); if (id) Act(h,id,x); return 0; }
  case WM_LBUTTONUP: if (act>=0) { act=-1; ReleaseCapture(); Refresh(); } return 0;
  case WM_MOUSEWHEEL: if (page==1) { int d=(short)HIWORD(w)>0?-1:1; int mx=(int)dlist.size()-6; if(mx<0)mx=0; dscroll+=d; if(dscroll<0)dscroll=0; if(dscroll>mx)dscroll=mx; InvalidateRect(h,0,FALSE); } return 0;
  case WM_HOTKEY: if (w==2) { timerStart=GetTickCount64(); UpdateTimerWin(); } else if (w==3) { if(robOn){C.cfon=!C.cfon; ApplyFilter(); InvalidateRect(h,0,FALSE);} }
    else if (w>=4&&w<=6) { if(robOn){ if(w==4)kills++; else if(w==5)exts++; else deaths++; UpdateTimerWin(); InvalidateRect(h,0,FALSE);} }
    else if (w==7) { bool had=!origs.empty(); if(had) RestoreMode(); else if (C.lw>0) { ModeE e={C.lw,C.lh,C.lhz}; ApplyE(e); pend=0; KillTimer(h,2); } InvalidateRect(h,0,FALSE); }
    else SetOn(!gOn); return 0;
  case WM_TIMER: if (w==2) { DispTick(); return 0; } if (w==3) { RobPoll(); return 0; } return 0;
  case WM_DISPLAYCHANGE: Rebuild(); RefreshCur(); InvalidateRect(h,0,FALSE); return 0;
  case 0x02E0: { SC = HIWORD(w)/96.f; RECT* r=(RECT*)l; SetWindowPos(h,0,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE); InvalidateRect(h,0,FALSE); return 0; }
  case WM_DESTROY: Ini(true); robOn=false; ApplyFilter(); for (int k=2;k<=7;k++) if(k!=2) UnregisterHotKey(h,k); KillTimer(h,3);
    if (C.rexit && !origs.empty()) RestoreMode(); UnregisterHotKey(h,1); PostQuitMessage(0); return 0;
  }
  return DefWindowProc(h,m,w,l);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE, LPSTR, int) {
  ULONG_PTR tok; GdiplusStartupInput gi; GdiplusStartup(&tok,&gi,0); Ini(false);
  HDC sdc = GetDC(0); SC = GetDeviceCaps(sdc, LOGPIXELSX)/96.f; ReleaseDC(0, sdc);
  WNDCLASS ov = {}; ov.lpfnWndProc = DefWindowProc; ov.hInstance = hi; ov.lpszClassName = L"XhOverlay"; RegisterClass(&ov);
  WNDCLASS ed = {}; ed.lpfnWndProc = EdProc; ed.hInstance = hi; ed.lpszClassName = L"XhEditor"; ed.hCursor = LoadCursor(0, IDC_ARROW); ed.hIcon = LoadIcon(0, IDI_APPLICATION); RegisterClass(&ed);
  int ww=(int)(W*SC), wh=(int)(H*SC);
  hMain = CreateWindowEx(WS_EX_APPWINDOW, L"XhEditor", L"lezy.ware - crosshair", WS_POPUP|WS_MINIMIZEBOX|WS_SYSMENU,
    (GetSystemMetrics(SM_CXSCREEN)-ww)/2, (GetSystemMetrics(SM_CYSCREEN)-wh)/2, ww, wh, 0,0,hi,0);
  // squared window: explicitly do not round corners (DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_DONOTROUND)
  { typedef HRESULT (WINAPI *DwmSet)(HWND,DWORD,LPCVOID,DWORD); HMODULE d = LoadLibrary(L"dwmapi.dll");
    if (d) { DwmSet f = (DwmSet)GetProcAddress(d, "DwmSetWindowAttribute"); if (f) { int pref = 1; f(hMain, 33, &pref, 4); } } }
  RegisterHotKey(hMain,1,0,VK_F8); RegisterHotKey(hMain,2,MOD_CONTROL|MOD_ALT,'R'); RegisterHotKey(hMain,3,MOD_CONTROL|MOD_ALT,'C');
  RegisterHotKey(hMain,4,MOD_CONTROL|MOD_ALT,'K'); RegisterHotKey(hMain,5,MOD_CONTROL|MOD_ALT,'E'); RegisterHotKey(hMain,6,MOD_CONTROL|MOD_ALT,'D'); RegisterHotKey(hMain,7,MOD_CONTROL|MOD_ALT,'X');
  SetTimer(hMain,3,1000,0); Rebuild(); RobPoll(); ShowWindow(hMain, SW_SHOW);
  MSG msg; while (GetMessage(&msg,0,0,0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
  GdiplusShutdown(tok); return 0;
}