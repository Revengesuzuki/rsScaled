// run <wait-ms> <probe.dll>, with RSS_EXE naming the program.
// RSS_ARGS are its arguments, RSS_STEPS names elements to press before measuring, separated by >.
// RSS_SECOND starts it again with those arguments, for programs that open a window that way.
// Starts one child suspended, loads the probe, lets it settle, asks for a dump and walks it with UI Automation.
// Everything it starts goes into a job object, so nothing outlives this process.
#include <windows.h>
#include <uiautomation.h>
#include <cstdio>
#include <string>
#include <map>
static FILE*g_out; static int g_n,g_named,g_off; static std::map<int,int> g_types;
static void walk(IUIAutomationTreeWalker*w,IUIAutomationElement*e,int depth,std::string path){
  if(depth>25||g_n>3000)return; ++g_n; BSTR b=nullptr; if(SUCCEEDED(e->get_CurrentName(&b))&&b){if(SysStringLen(b))++g_named;}
  CONTROLTYPEID t=0;e->get_CurrentControlType(&t);g_types[t]++; BOOL o=0;e->get_CurrentIsOffscreen(&o);g_off+=!!o; RECT r{};e->get_CurrentBoundingRectangle(&r);
  if(g_out){std::string n;for(UINT i=0;b&&i<SysStringLen(b)&&i<60;i++)n+=b[i]<32||b[i]>126?'?':(char)b[i];fprintf(g_out,"%s\t%d\t%d\t%ld\t%ld\t%ld\t%ld\t%s\n",path.c_str(),(int)t,!!o,r.left,r.top,r.right,r.bottom,n.empty()?"-":n.c_str());} SysFreeString(b); int kid=0;
  IUIAutomationElement*k=nullptr; w->GetFirstChildElement(e,&k);
  while(k){walk(w,k,depth+1,path+"/"+std::to_string(kid++));IUIAutomationElement*n=nullptr;w->GetNextSiblingElement(k,&n);k->Release();k=n;}}
static DWORD WINAPI uia(void*arg){ DWORD pid=(DWORD)(UINT_PTR)arg; CoInitializeEx(0,COINIT_MULTITHREADED);IUIAutomation*a=nullptr;CoCreateInstance(__uuidof(CUIAutomation),0,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation),(void**)&a);if(!a)return 1;
 IUIAutomationTreeWalker*w=nullptr;a->get_ControlViewWalker(&w);struct A{DWORD p;IUIAutomation*a;IUIAutomationTreeWalker*w;int i;}q{pid,a,w,0};
 wchar_t out[MAX_PATH+8]=L"";GetEnvironmentVariableW(L"RSS_OUT",out,MAX_PATH);wcscat(out,L".uia");g_out=_wfopen(out,L"wb");
 EnumWindows([](HWND h,LPARAM l)->BOOL{auto q=(A*)l;DWORD p;GetWindowThreadProcessId(h,&p);if(p==q->p&&IsWindowVisible(h)){IUIAutomationElement*r=nullptr;if(SUCCEEDED(q->a->ElementFromHandle(h,&r))&&r){walk(q->w,r,0,std::to_string(q->i++));r->Release();}}return TRUE;},(LPARAM)&q);
 if(g_out)fclose(g_out);return 0;}
// The whole screen, so a finding can be looked at.
static void picture(){ wchar_t p[MAX_PATH+8]=L"";GetEnvironmentVariableW(L"RSS_OUT",p,MAX_PATH);wcscat(p,L".bmp"); int w=GetSystemMetrics(SM_CXSCREEN),h=GetSystemMetrics(SM_CYSCREEN); HDC s=GetDC(0),m=CreateCompatibleDC(s); BITMAPINFO b{}; b.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB,0,0,0,0,0}; void*bits=nullptr; HBITMAP bm=CreateDIBSection(s,&b,0,&bits,0,0); auto o=SelectObject(m,bm); BitBlt(m,0,0,w,h,s,0,0,SRCCOPY); GdiFlush();
 if(FILE*f=_wfopen(p,L"wb")){BITMAPFILEHEADER fh{0x4D42,(DWORD)(54+w*h*4),0,0,54};fwrite(&fh,14,1,f);fwrite(&b.bmiHeader,40,1,f);fwrite(bits,4,w*h,f);fclose(f);} SelectObject(m,o);DeleteObject(bm);DeleteDC(m);ReleaseDC(0,s);}
// Presses or selects the first element with this name in the child's windows, like a user would.
static bool press(IUIAutomation*a,DWORD pid,const std::wstring&name){ IUIAutomationCondition*c1=nullptr,*c2=nullptr,*c=nullptr; VARIANT v;VariantInit(&v);v.vt=VT_BSTR;v.bstrVal=SysAllocString(name.c_str());a->CreatePropertyCondition(UIA_NamePropertyId,v,&c1);VariantClear(&v);
 VARIANT p;VariantInit(&p);p.vt=VT_I4;p.lVal=(LONG)pid;a->CreatePropertyCondition(UIA_ProcessIdPropertyId,p,&c2);a->CreateAndCondition(c1,c2,&c); IUIAutomationElement*root=nullptr,*e=nullptr;a->GetRootElement(&root);
 IUIAutomationElementArray*all=nullptr;root->FindAll(TreeScope_Children,c2,&all);int n=0;if(all)all->get_Length(&n);for(int i=0;i<n&&!e;i++){IUIAutomationElement*w=nullptr;all->GetElement(i,&w);if(w)w->FindFirst((TreeScope)7,c,&e);} if(!e)return false;
 IUIAutomationInvokePattern*ip=nullptr;e->GetCurrentPatternAs(UIA_InvokePatternId,__uuidof(IUIAutomationInvokePattern),(void**)&ip);if(ip)return SUCCEEDED(ip->Invoke());
 IUIAutomationSelectionItemPattern*sp=nullptr;e->GetCurrentPatternAs(UIA_SelectionItemPatternId,__uuidof(IUIAutomationSelectionItemPattern),(void**)&sp);if(sp)return SUCCEEDED(sp->Select());
 IUIAutomationLegacyIAccessiblePattern*lp=nullptr;e->GetCurrentPatternAs(UIA_LegacyIAccessiblePatternId,__uuidof(IUIAutomationLegacyIAccessiblePattern),(void**)&lp);return lp&&SUCCEEDED(lp->DoDefaultAction());}
int wmain(int c,wchar_t**v){ if(c<3)return 2; SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 // A stuck accessibility provider must not hold up the whole job.
 CloseHandle(CreateThread(0,0,[](void*w)->DWORD{Sleep((DWORD)(UINT_PTR)w+90000);TerminateProcess(GetCurrentProcess(),3);return 0;},(void*)(UINT_PTR)_wtoi(v[1]),0,0));
 HANDLE job=CreateJobObjectW(0,0);JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};li.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;SetInformationJobObject(job,JobObjectExtendedLimitInformation,&li,sizeof li);
 auto env=[](const wchar_t*n){std::wstring s(2048,0);s.resize(GetEnvironmentVariableW(n,s.data(),2048));return s;};
 std::wstring exe=env(L"RSS_EXE"),second=env(L"RSS_SECOND"),args=env(L"RSS_ARGS"),steps=env(L"RSS_STEPS"),cmd=L"\""+exe+L"\""+(args.empty()?L"":L" "+args); STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};
 if(!CreateProcessW(0,cmd.data(),0,0,0,CREATE_SUSPENDED,0,0,&si,&pi)){printf("start failed %lu: %ls\n",GetLastError(),cmd.c_str());return 2;}
 AssignProcessToJobObject(job,pi.hProcess);
 size_t n=(wcslen(v[2])+1)*2;void*m=VirtualAllocEx(pi.hProcess,0,n,MEM_COMMIT,PAGE_READWRITE);WriteProcessMemory(pi.hProcess,m,v[2],n,0);
 HANDLE t=CreateRemoteThread(pi.hProcess,0,0,(LPTHREAD_START_ROUTINE)(void*)GetProcAddress(GetModuleHandleW(L"kernel32"),"LoadLibraryW"),m,0,0);
 if(!t){printf("remote thread failed %lu\n",GetLastError());TerminateProcess(pi.hProcess,1);return 2;} WaitForSingleObject(t,15000);DWORD x=0;GetExitCodeThread(t,&x);if(!x){printf("inject failed\n");TerminateProcess(pi.hProcess,1);return 2;}
 ResumeThread(pi.hThread);Sleep(_wtoi(v[1])/2);
 if(!second.empty()){SetEnvironmentVariableW(L"RSS_DPI",nullptr);std::wstring k=cmd+L" "+second;STARTUPINFOW s2{};s2.cb=sizeof s2;PROCESS_INFORMATION p2{};if(CreateProcessW(0,k.data(),0,0,0,0,0,0,&s2,&p2))AssignProcessToJobObject(job,p2.hProcess);}
 Sleep(_wtoi(v[1])/2);DWORD ec=0;GetExitCodeProcess(pi.hProcess,&ec);if(ec!=STILL_ACTIVE){printf("child exited %lu\n",ec);return 2;}
 if(!steps.empty()){CoInitializeEx(0,COINIT_MULTITHREADED);IUIAutomation*a=nullptr;CoCreateInstance(__uuidof(CUIAutomation),0,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation),(void**)&a);
  for(size_t i=0;a&&i<steps.size();){size_t j=steps.find(L'>',i);if(j==std::wstring::npos)j=steps.size();auto s=steps.substr(i,j-i);printf("step \"%ls\" %s; ",s.c_str(),press(a,pi.dwProcessId,s)?"done":"NOT FOUND");Sleep(5000);i=j+1;}}
 wchar_t ev[64];swprintf(ev,64,L"rsscaled_%lu",pi.dwProcessId);HANDLE e=OpenEventW(EVENT_ALL_ACCESS,0,ev);wcscat(ev,L"_d");HANDLE d=OpenEventW(EVENT_ALL_ACCESS,0,ev);
 if(e&&d){SetEvent(e);if(WaitForSingleObject(d,20000))printf("dump timeout\n");}else printf("no probe\n");
 picture(); fflush(stdout); HANDLE u=CreateThread(0,0,uia,(void*)(UINT_PTR)pi.dwProcessId,0,0);
 if(WaitForSingleObject(u,20000)==WAIT_OBJECT_0)printf("uia: %d elements, %d named, %d offscreen, %zu types\n",g_n,g_named,g_off,g_types.size());else printf("uia: timed out\n");
 fflush(stdout);TerminateProcess(pi.hProcess,0);TerminateProcess(GetCurrentProcess(),0);return 0;}
