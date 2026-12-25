// CI only: reports the desktop, sets a resolution and a real display scale so the fake one has something to be compared with.
// Changing the scale is a user setting, so this refuses to run anywhere but on a throwaway runner.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
struct Get{DISPLAYCONFIG_DEVICE_INFO_HEADER h;INT32 lo,cur,hi;}; struct Set{DISPLAYCONFIG_DEVICE_INFO_HEADER h;INT32 rel;};
static const int S[]={100,125,150,175,200,225,250,300,350,400,450,500};
int main(int c,char**v){ const char*g=getenv("GITHUB_ACTIONS"); if(!g||std::string(g)!="true"){puts("refusing: not a CI runner");return 2;}
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 if(c==3){DEVMODEW m{};m.dmSize=sizeof m;m.dmPelsWidth=atoi(v[1]);m.dmPelsHeight=atoi(v[2]);m.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT;printf("resolution result %ld\n",ChangeDisplaySettingsW(&m,0));}
 UINT32 np=0,nm=0;GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&np,&nm);std::vector<DISPLAYCONFIG_PATH_INFO>p(np);std::vector<DISPLAYCONFIG_MODE_INFO>m(nm);
 LONG q=QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&np,p.data(),&nm,m.data(),0);
 if(q==0&&np){Get i{};i.h={(DISPLAYCONFIG_DEVICE_INFO_TYPE)-3,sizeof i,p[0].sourceInfo.adapterId,p[0].sourceInfo.id};LONG r=DisplayConfigGetDeviceInfo(&i.h);
  printf("scale get %ld: now %d%%, max %d%%\n",r,r?0:S[i.cur-i.lo],r?0:S[i.hi-i.lo]);
  if(c==2&&!r)for(int k=0;k<12;k++)if(S[k]==atoi(v[1])){Set s{};s.h={(DISPLAYCONFIG_DEVICE_INFO_TYPE)-4,sizeof s,p[0].sourceInfo.adapterId,p[0].sourceInfo.id};s.rel=k+i.lo;printf("scale set %ld\n",DisplayConfigSetDeviceInfo(&s.h));Sleep(2500);}
 }else printf("display config %ld, %u paths\n",q,np);
 DWORD sid=0;ProcessIdToSessionId(GetCurrentProcessId(),&sid);POINT z{0,0};MONITORINFO mi{sizeof mi};HMONITOR mo=MonitorFromPoint(z,MONITOR_DEFAULTTOPRIMARY);GetMonitorInfoW(mo,&mi);
 auto gm=(HRESULT(WINAPI*)(HMONITOR,int,UINT*,UINT*))GetProcAddress(LoadLibraryW(L"shcore"),"GetDpiForMonitor");UINT x=0,y=0;if(gm)gm(mo,0,&x,&y);
 printf("session %lu, monitor %ldx%ld, monitor dpi %u, system dpi %u\n",sid,mi.rcMonitor.right,mi.rcMonitor.bottom,x,GetDpiForSystem());return 0;}
