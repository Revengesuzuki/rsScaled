New-Item -ItemType Directory -Force ../out | Out-Null
Set-Content old.c @'
#include <windows.h>
#include <commctrl.h>
static HFONT f;
static HWND child(HWND p, const wchar_t* c, const wchar_t* t, DWORD s, int y)
{
    HWND w = CreateWindowExW(0, c, t, WS_CHILD | WS_VISIBLE | s, 10, y, 120, 34, p, 0, 0, 0);
    SendMessageW(w, WM_SETFONT, (WPARAM)f, 0);
    return w;
}
int WINAPI wWinMain(HINSTANCE i, HINSTANCE x, PWSTR c, int n)
{
    HWND p, w[9]; int k;
    SetProcessDPIAware();
    InitCommonControls();
    f = CreateFontW(-18, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Segoe UI");
    p = CreateWindowExW(0, L"#32770", L"old", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 500, 600, 0, 0, i, 0);
    w[0] = child(p, L"STATIC", L"&Left label wraps over lines", SS_LEFT, 10);
    w[1] = child(p, L"STATIC", L"Center label", SS_CENTER, 50);
    w[2] = child(p, L"STATIC", L"Simple label", SS_SIMPLE, 90);
    w[3] = child(p, L"STATIC", L"No wrap label that is long", SS_LEFTNOWORDWRAP, 130);
    w[4] = child(p, L"STATIC", L"Path C:\\ellipsis\\end\\of\\this", SS_ENDELLIPSIS, 170);
    w[5] = child(p, L"BUTTON", L"&Push button", BS_PUSHBUTTON, 210);
    w[6] = child(p, L"BUTTON", L"Check &box that wraps", BS_AUTOCHECKBOX | BS_MULTILINE, 250);
    w[7] = child(p, L"BUTTON", L"Radio", BS_AUTORADIOBUTTON, 290);
    w[8] = child(p, L"BUTTON", L"Group", BS_GROUPBOX, 330);
    for (k = 0; k < 9; ++k) UpdateWindow(w[k]);
    DebugBreak();
    for (k = 0; k < 9; ++k) { OutputDebugStringA("#### next\n"); RedrawWindow(w[k], 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW); }
    return 0;
}
'@
Set-Content cmds.txt @'
.reload /f user32.dll
.reload /f gdi32.dll
.reload /f gdi32full.dll
.echo ==== names
x user32!*DrawText*
x user32!*Static*Paint*
x user32!*PSMText*
x user32!*fpLpk*
x user32!*PaintBuffered*
x gdi32!Lpk*
x gdi32full!Lpk*
.echo ==== code
uf /c user32!DrawTextExW
uf /c user32!DrawTextW
uf user32!DrawTextExW
uf user32!DrawTextW
.echo ==== run
g
bm /a user32!DrawTextExWorker "kn 7;gc"
bm /a user32!DrawText*W "kn 5;gc"
bm /a gdi32!*TextOut* "kn 12;gc"
bm /a gdi32full!*TextOut* "kn 12;gc"
bm /a gdi32full!Lpk*Draw* "kn 9;gc"
bm /a user32!*BeginPaint "kn 4;gc"
g
g
q
'@
$vs = & "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -property installationPath
Invoke-WebRequest https://www.nuget.org/api/v2/package/Microsoft.Debugging.Platform.CDB -OutFile cdb.zip
Expand-Archive cdb.zip cdb
$sdk = "${env:ProgramFiles(x86)}/Windows Kits/10/Debuggers"
"sdk debuggers: $(Test-Path $sdk)" | Tee-Object ../out/info.txt
Get-ChildItem cdb -Recurse -Filter *.exe | ForEach-Object FullName | Add-Content ../out/info.txt
(Get-Item C:/Windows/System32/user32.dll).VersionInfo.FileVersion | Add-Content ../out/info.txt
foreach ($a in 'x64', 'x86') {
  $sys = if ($a -eq 'x64') { 'System32' } else { 'SysWOW64' }
  cmd /c "`"$vs/VC/Auxiliary/Build/vcvarsall.bat`" $a >nul && cl /nologo /MT /Zi /Feold$a.exe old.c user32.lib gdi32.lib comctl32.lib /link /MANIFEST:NO /SUBSYSTEM:WINDOWS && dumpbin /imports C:\Windows\$sys\user32.dll > ..\out\imports-$a.txt && dumpbin /exports C:\Windows\$sys\gdi32.dll > ..\out\exports-$a.txt"
  $cdb = "$sdk/$a/cdb.exe"
  if (-not (Test-Path $cdb)) { $cdb = (Get-ChildItem cdb -Recurse -Filter cdb.exe | Where-Object FullName -match "$a|$(if ($a -eq 'x64') {'amd64'} else {'win32'})" | Select-Object -First 1).FullName }
  "$a $cdb" | Add-Content ../out/info.txt
  $p = Start-Process $cdb "-y srv*C:\sym*https://msdl.microsoft.com/download/symbols -logo ..\out\cdb-$a.txt -cf cmds.txt old$a.exe" -PassThru
  if (-not $p.WaitForExit(240000)) { $p.Kill(); "$a too slow" | Add-Content ../out/info.txt }
}
