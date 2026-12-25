// In-process probe: fakes the DPI (optional) and dumps every HWND with the text size it needs.
#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <cstdio>
#include "MinHook.h"
static UINT g_dpi = 0; static wchar_t g_out[MAX_PATH];
static UINT (WINAPI *oSys)(); static UINT (WINAPI *oWnd)(HWND);
static HRESULT (WINAPI *oMon)(HMONITOR,int,UINT*,UINT*);
static int (WINAPI *oCaps)(HDC,int); static int (WINAPI *oMet)(int);
static BOOL (WINAPI *oSpiW)(UINT,UINT,PVOID,UINT);
static HWND (WINAPI *oCDI)(HINSTANCE,LPCDLGTEMPLATEW,HWND,DLGPROC,LPARAM,DWORD);
static INT_PTR (WINAPI *oDBI)(HINSTANCE,LPCDLGTEMPLATEW,HWND,DLGPROC,LPARAM);
static HWND (WINAPI *oCDIW)(HINSTANCE,LPCDLGTEMPLATEW,HWND,DLGPROC,LPARAM);
static INT_PTR (WINAPI *oDBP)(HINSTANCE,LPCWSTR,HWND,DLGPROC,LPARAM);
static HWND (WINAPI *oCDP)(HINSTANCE,LPCWSTR,HWND,DLGPROC,LPARAM);
// A DPI-unaware thread really sees 96 on any screen, so leave it alone.
static bool aware(){ return GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext())!=DPI_AWARENESS_UNAWARE; }
static UINT WINAPI hSys(){return aware()?g_dpi:oSys();}
static UINT WINAPI hWnd(HWND h){return aware()?g_dpi:oWnd(h);}
static HRESULT WINAPI hMon(HMONITOR m,int t,UINT*x,UINT*y){HRESULT r=oMon(m,t,x,y); if(SUCCEEDED(r)&&aware()){*x=*y=g_dpi;} return r;}
static int WINAPI hCaps(HDC d,int i){ if((i==LOGPIXELSX||i==LOGPIXELSY)&&aware()&&oCaps(d,TECHNOLOGY)==DT_RASDISPLAY) return g_dpi; return oCaps(d,i);}
static int (WINAPI *pMetDpi)(int,UINT); static BOOL (WINAPI *pSpiDpi)(UINT,UINT,PVOID,UINT,UINT);
static int WINAPI hMet(int i){ switch(i){case SM_CXSCREEN:case SM_CYSCREEN:case SM_CXVIRTUALSCREEN:case SM_CYVIRTUALSCREEN:case SM_CXFULLSCREEN:case SM_CYFULLSCREEN:case SM_CXMAXIMIZED:case SM_CYMAXIMIZED: return oMet(i);} return pMetDpi&&aware()?pMetDpi(i,g_dpi):oMet(i);}
static BOOL WINAPI hSpiW(UINT a,UINT p,PVOID v,UINT f){ if(pSpiDpi&&aware()&&(a==SPI_GETNONCLIENTMETRICS||a==SPI_GETICONTITLELOGFONT||a==SPI_GETICONMETRICS)) return pSpiDpi(a,p,v,f,g_dpi); return oSpiW(a,p,v,f);}
// A dialog lays itself out from its font, so a bigger point size scales the whole template.
static std::vector<BYTE> scaleTpl(HINSTANCE h,LPCDLGTEMPLATEW t){ if(!aware())return {};
  const WORD*w=(const WORD*)t; bool ex=w[1]==0xFFFF&&w[0]==1; DWORD style=ex?*(DWORD*)(w+6):*(DWORD*)w; const WORD*p=w+(ex?13:9);
  auto skip=[&](const WORD*q){ if(*q==0xFFFF) return q+2; while(*q)q++; return q+1;}; 
  p=skip(p);p=skip(p); while(*p)p++; p++;
  std::vector<BYTE> r; if(!(style&DS_SETFONT)) return r;
  size_t off=(BYTE*)p-(BYTE*)t; MEMORY_BASIC_INFORMATION mi{}; VirtualQuery(t,&mi,sizeof mi);
  size_t max=(BYTE*)mi.BaseAddress+mi.RegionSize-(BYTE*)t; if(max>65536)max=65536;
  r.assign((BYTE*)t,(BYTE*)t+max); WORD*pt=(WORD*)(r.data()+off); if(*pt!=0x7fff)*pt=(WORD)MulDiv(*pt,g_dpi,96); return r;}
static HWND WINAPI hCDI(HINSTANCE h,LPCDLGTEMPLATEW t,HWND o,DLGPROC p,LPARAM l,DWORD f){auto v=scaleTpl(h,t);return oCDI(h,v.empty()?t:(LPCDLGTEMPLATEW)v.data(),o,p,l,f);}
static HWND WINAPI hCDIW(HINSTANCE h,LPCDLGTEMPLATEW t,HWND o,DLGPROC p,LPARAM l){auto v=scaleTpl(h,t);return oCDIW(h,v.empty()?t:(LPCDLGTEMPLATEW)v.data(),o,p,l);}
static INT_PTR WINAPI hDBI(HINSTANCE h,LPCDLGTEMPLATEW t,HWND o,DLGPROC p,LPARAM l){auto v=scaleTpl(h,t);return oDBI(h,v.empty()?t:(LPCDLGTEMPLATEW)v.data(),o,p,l);}
static LPCDLGTEMPLATEW load(HINSTANCE h,LPCWSTR n){HRSRC r=FindResourceW(h,n,(LPCWSTR)RT_DIALOG);return r?(LPCDLGTEMPLATEW)LockResource(LoadResource(h,r)):nullptr;}
static INT_PTR WINAPI hDBP(HINSTANCE h,LPCWSTR n,HWND o,DLGPROC p,LPARAM l){auto t=load(h,n);return t?hDBI(h,t,o,p,l):oDBP(h,n,o,p,l);}
static HWND WINAPI hCDP(HINSTANCE h,LPCWSTR n,HWND o,DLGPROC p,LPARAM l){auto t=load(h,n);return t?hCDIW(h,t,o,p,l):oCDP(h,n,o,p,l);}
static HGDIOBJ (WINAPI *oGso)(int);
static HGDIOBJ WINAPI hGso(int i){ static HFONT f; HGDIOBJ o=oGso(i); if(i!=DEFAULT_GUI_FONT||!aware())return o; if(!f){LOGFONTW l;GetObjectW(o,sizeof l,&l);l.lfHeight=MulDiv(l.lfHeight,g_dpi,96);f=CreateFontIndirectW(&l);} return f;}
// What the program really draws: text, the room it was given and the room it needs, per window.
struct Drawn{HWND h;std::wstring t;int nw,nh,hw,hh;UINT f;}; static std::vector<Drawn> g_drawn; static SRWLOCK g_lock=SRWLOCK_INIT;
static thread_local std::vector<HWND> t_paint; static thread_local int t_in;
static HDC (WINAPI *oBegin)(HWND,LPPAINTSTRUCT); static BOOL (WINAPI *oEnd)(HWND,const PAINTSTRUCT*);
static int (WINAPI *oDte)(HDC,LPWSTR,int,LPRECT,UINT,LPDRAWTEXTPARAMS); static int (WINAPI *oDt)(HDC,LPCWSTR,int,LPRECT,UINT);
static HDC WINAPI hBegin(HWND h,LPPAINTSTRUCT p){t_paint.push_back(h);return oBegin(h,p);}
static BOOL WINAPI hEnd(HWND h,const PAINTSTRUCT*p){if(!t_paint.empty())t_paint.pop_back();return oEnd(h,p);}
static void note(HDC d,LPCWSTR s,int n,const RECT*r,UINT f,LPDRAWTEXTPARAMS p){
  if(t_in||!s||!r||(f&DT_CALCRECT))return; HWND h=WindowFromDC(d); if(!h&&!t_paint.empty())h=t_paint.back(); if(!h)return; std::wstring t=n<0?std::wstring(s):std::wstring(s,n); if(t.empty()||t.size()>2000)return;
  ++t_in; RECT c=*r; DRAWTEXTPARAMS q{sizeof q}; if(p)q=*p; std::wstring k=t; k.resize(t.size()+8); UINT g=(f&~(DT_END_ELLIPSIS|DT_WORD_ELLIPSIS|DT_PATH_ELLIPSIS|DT_MODIFYSTRING|DT_VCENTER|DT_BOTTOM))|DT_CALCRECT;
  oDte(d,k.data(),(int)t.size(),&c,g,&q); RECT cl{0,0,0,0},v=*r; GetClientRect(h,&cl); if(cl.right>0){IntersectRect(&v,r,&cl);} --t_in;
  Drawn x{h,t,(int)(c.right-c.left),(int)(c.bottom-c.top),(int)(v.right-v.left),(int)(v.bottom-v.top),f}; AcquireSRWLockExclusive(&g_lock); bool found=false; for(auto&y:g_drawn)if(y.h==h&&y.t==t){y=x;found=true;} if(!found&&g_drawn.size()<4000)g_drawn.push_back(x); ReleaseSRWLockExclusive(&g_lock);}
static int WINAPI hDte(HDC d,LPWSTR s,int n,LPRECT r,UINT f,LPDRAWTEXTPARAMS p){note(d,s,n,r,f,p);++t_in;int v=oDte(d,s,n,r,f,p);--t_in;return v;}
static int WINAPI hDt(HDC d,LPCWSTR s,int n,LPRECT r,UINT f){note(d,s,n,r,f,nullptr);++t_in;int v=oDt(d,s,n,r,f);--t_in;return v;}
static void hk(const wchar_t*m,const char*f,void*h,void**o){ LPVOID t=(LPVOID)GetProcAddress(LoadLibraryW(m),f); if(t&&MH_CreateHook(t,h,o)==MH_OK) MH_EnableHook(t);}
static void watch(){ hk(L"user32","BeginPaint",(void*)hBegin,(void**)&oBegin); hk(L"user32","EndPaint",(void*)hEnd,(void**)&oEnd); hk(L"user32","DrawTextExW",(void*)hDte,(void**)&oDte); hk(L"user32","DrawTextW",(void*)hDt,(void**)&oDt); }
static void install(){ auto u=LoadLibraryW(L"user32");
  pMetDpi=(decltype(pMetDpi))GetProcAddress(u,"GetSystemMetricsForDpi"); pSpiDpi=(decltype(pSpiDpi))GetProcAddress(u,"SystemParametersInfoForDpi");
  hk(L"user32","GetDpiForSystem",(void*)hSys,(void**)&oSys); hk(L"user32","GetDpiForWindow",(void*)hWnd,(void**)&oWnd);
  hk(L"shcore","GetDpiForMonitor",(void*)hMon,(void**)&oMon); hk(L"gdi32","GetDeviceCaps",(void*)hCaps,(void**)&oCaps);
  hk(L"gdi32","GetStockObject",(void*)hGso,(void**)&oGso);
  hk(L"user32","GetSystemMetrics",(void*)hMet,(void**)&oMet); hk(L"user32","SystemParametersInfoW",(void*)hSpiW,(void**)&oSpiW);
  if(GetEnvironmentVariableW(L"RSS_TPL",nullptr,0)){hk(L"user32","CreateDialogIndirectParamW",(void*)hCDIW,(void**)&oCDIW); hk(L"user32","DialogBoxIndirectParamW",(void*)hDBI,(void**)&oDBI);
  hk(L"user32","CreateDialogParamW",(void*)hCDP,(void**)&oCDP); hk(L"user32","DialogBoxParamW",(void*)hDBP,(void**)&oDBP);}}
static std::string esc(const std::wstring&s){std::string o;for(wchar_t c:s)o+=c<32||c>126?(c<32?' ':'?'):(char)c;return o.empty()?"-":o;}
struct Ctx{FILE*f;};
static void dump(HWND h,HWND root,Ctx&c){
  wchar_t cls[128]=L"";GetClassNameW(h,cls,128); std::wstring txt; DWORD_PTR n=0; 
  if(SendMessageTimeoutW(h,WM_GETTEXTLENGTH,0,0,SMTO_ABORTIFHUNG,500,&n)&&n&&n<4000){txt.resize(n+1);DWORD_PTR k=0;SendMessageTimeoutW(h,WM_GETTEXT,n+1,(LPARAM)txt.data(),SMTO_ABORTIFHUNG,500,&k);txt.resize(k);}
  LONG st=GetWindowLongW(h,GWL_STYLE),ex=GetWindowLongW(h,GWL_EXSTYLE); RECT r,cr;GetWindowRect(h,&r);GetClientRect(h,&cr);
  DWORD_PTR font=0;SendMessageTimeoutW(h,WM_GETFONT,0,0,SMTO_ABORTIFHUNG,500,&font);
  int nw=-1,nh=-1,ww=-1,wh=-1; if(!txt.empty()){HDC d=GetDC(h);HGDIOBJ o=font?SelectObject(d,(HFONT)font):nullptr;
    UINT np=0; if(!lstrcmpiW(cls,L"Static")&&(st&SS_NOPREFIX))np=DT_NOPREFIX; if(!lstrcmpiW(cls,L"Edit"))np=DT_NOPREFIX;
    // Windows Forms draws labels with a margin of a sixth of the line height on the left and a quarter on the right.
    DRAWTEXTPARAMS dp{sizeof dp}; if(wcsstr(cls,L"WindowsForms")){TEXTMETRICW tm;GetTextMetricsW(d,&tm);dp.iLeftMargin=(tm.tmHeight+5)/6;dp.iRightMargin=(tm.tmHeight+3)/4;}
    RECT a{0,0,0,0};DrawTextExW(d,txt.data(),-1,&a,DT_CALCRECT|np,&dp);nw=a.right;nh=a.bottom;
    RECT b{0,0,cr.right,0};DrawTextExW(d,txt.data(),-1,&b,DT_CALCRECT|DT_WORDBREAK|np,&dp);ww=b.right;wh=b.bottom; if(o)SelectObject(d,o);ReleaseDC(h,d);}
  SIZE id{-1,-1}; if(!lstrcmpiW(cls,L"Button")){id={0,0};if(!SendMessageW(h,BCM_GETIDEALSIZE,0,(LPARAM)&id))id={-1,-1};}
  fprintf(c.f,"%u\t%u\t%u\t%d\t%s\t%s\t%lu\t%d\t%ld\t%ld\t%ld\t%ld\t%ld\t%ld\t%d\t%d\t%d\t%d\t%ld\t%d\n",(unsigned)(UINT_PTR)h,(unsigned)(UINT_PTR)GetAncestor(h,GA_PARENT),(unsigned)(UINT_PTR)GetWindow(h,GW_OWNER),GetDlgCtrlID(h),esc(cls).c_str(),esc(txt).c_str(),(unsigned long)st,(int)IsWindowVisible(h),r.left,r.top,r.right,r.bottom,cr.right,cr.bottom,nw,nh,ww,wh,id.cx,font?1:0);
  for(HWND k=GetWindow(h,GW_CHILD);k;k=GetWindow(k,GW_HWNDNEXT))dump(k,root,c);}
static DWORD WINAPI worker(void*){ wchar_t ev[64];swprintf(ev,64,L"rsscaled_%lu",GetCurrentProcessId());HANDLE e=CreateEventW(0,0,0,ev);
  HANDLE dn; wcscat(ev,L"_d");dn=CreateEventW(0,0,0,ev);
  while(WaitForSingleObject(e,INFINITE)==0){
    wchar_t cmd[64]; if(GetEnvironmentVariableW(L"RSS_CMD",cmd,64)){ HWND t=0; EnumWindows([](HWND h,LPARAM l)->BOOL{DWORD p;GetWindowThreadProcessId(h,&p);if(p==GetCurrentProcessId()&&IsWindowVisible(h)&&GetMenu(h)){*(HWND*)l=h;return FALSE;}return TRUE;},(LPARAM)&t); if(t){PostMessageW(t,WM_COMMAND,_wtoi(cmd),0);Sleep(2500);}}FILE*f=_wfopen(g_out,L"wb");if(!f)continue;Ctx c{f};MONITORINFO mi{sizeof mi};GetMonitorInfoW(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY),&mi);
    // Everything is drawn once more after the layout has settled, so stale records go away.
    AcquireSRWLockExclusive(&g_lock);g_drawn.clear();ReleaseSRWLockExclusive(&g_lock);
    EnumWindows([](HWND h,LPARAM)->BOOL{DWORD p;GetWindowThreadProcessId(h,&p);if(p==GetCurrentProcessId()&&IsWindowVisible(h))RedrawWindow(h,0,0,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);return TRUE;},0); Sleep(2000);
    fprintf(f,"work\t%ld\t%ld\t%ld\t%ld\n",mi.rcWork.left,mi.rcWork.top,mi.rcWork.right,mi.rcWork.bottom);
    EnumWindows([](HWND h,LPARAM l)->BOOL{DWORD p;GetWindowThreadProcessId(h,&p);if(p==GetCurrentProcessId()&&IsWindowVisible(h))dump(h,h,*(Ctx*)l);return TRUE;},(LPARAM)&c);
    
    EnumWindows([](HWND h,LPARAM l)->BOOL{DWORD p;GetWindowThreadProcessId(h,&p);if(p==GetCurrentProcessId()&&IsWindowVisible(h)){fprintf((FILE*)l,"aware\t%d\t%u\n",(int)GetAwarenessFromDpiAwarenessContext(GetWindowDpiAwarenessContext(h)),oWnd?oWnd(h):GetDpiForWindow(h));return FALSE;}return TRUE;},(LPARAM)f);AcquireSRWLockExclusive(&g_lock);for(auto&x:g_drawn)fprintf(f,"drawn\t%u\t%d\t%d\t%d\t%d\t%u\t%s\n",(unsigned)(UINT_PTR)x.h,x.nw,x.nh,x.hw,x.hh,x.f,esc(x.t).c_str());ReleaseSRWLockExclusive(&g_lock);
    fclose(f);SetEvent(dn);} return 0;}
BOOL WINAPI DllMain(HINSTANCE i,DWORD r,LPVOID){ if(r==DLL_PROCESS_ATTACH){DisableThreadLibraryCalls(i);wchar_t b[32];if(GetEnvironmentVariableW(L"RSS_DPI",b,32))g_dpi=_wtoi(b);GetEnvironmentVariableW(L"RSS_OUT",g_out,MAX_PATH);MH_Initialize();watch();if(g_dpi)install();CloseHandle(CreateThread(0,0,worker,0,0,0));}return TRUE;}
