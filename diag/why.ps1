$ErrorActionPreference = 'Continue'
function g($n, $r, $p) { New-Item -ItemType Directory -Force $n | Out-Null; gh release download -R $r -p $p -D $n --clobber; Get-ChildItem $n -Include *.zip, *.7z -Recurse | ForEach-Object { 7z x $_.FullName "-o$n" -y | Out-Null } }
g conemu Maximus5/ConEmu 'Pack.*7z$'
gh release download -R Maximus5/ConEmu -p 'ConEmuPack*.7z' -D conemu --clobber; Get-ChildItem conemu -Filter *.7z | ForEach-Object { 7z x $_.FullName -oconemu -y | Out-Null }
function d($n, $u) { New-Item -ItemType Directory -Force $n | Out-Null; curl.exe -sSL -o "$n.bin" $u; 7z x "$n.bin" "-o$n" -y | Out-Null }
d player https://github.com/zhongyang219/MusicPlayer2/releases/download/V2.78/MusicPlayer2_V2.78_x86.zip
New-Item -ItemType Directory winspy | Out-Null; curl.exe -sSL -o winspy/WinSpy_x64.exe https://github.com/strobejb/winspy/releases/download/v1.10.0/WinSpy_x64.exe
function one($n, $u, $f) { New-Item -ItemType Directory -Force $n | Out-Null; curl.exe -sSL -o "$n/$f" $u }
one q2502 https://github.com/anasedf/PimPid/releases/download/v1.0.0/PimPid.exe PimPid.exe
one q2506 https://github.com/choyy/VirtualDesktopSwitcher/releases/download/1.4.0/VirtualDesktopSwitcher.exe VirtualDesktopSwitcher.exe
one s480 https://github.com/sarmadiq9090-coder/arabic-file-search/releases/download/v0.6.1/bahth.exe bahth.exe
one q2782 https://github.com/BoazCohenJ/OutageLog/releases/download/v1.0.0/OutageLog.exe OutageLog.exe
Add-Type -ReferencedAssemblies System.Drawing.Common, System.Drawing.Primitives, System.Windows.Forms, System.Runtime.InteropServices -TypeDefinition @'
using System; using System.Drawing; using System.Text; using System.Runtime.InteropServices;
public static class Look {
    public struct R { public int l, t, r, b; }
    delegate bool P(IntPtr w, IntPtr p);
    [DllImport("user32")] static extern bool EnumWindows(P f, IntPtr p);
    [DllImport("user32")] static extern bool EnumChildWindows(IntPtr w, P f, IntPtr p);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int SendMessage(IntPtr w, int m, IntPtr n, StringBuilder s);
    [DllImport("user32")] static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr w, out R r);
    [DllImport("user32")] static extern bool PrintWindow(IntPtr w, IntPtr dc, int f);
    [DllImport("user32")] static extern int GetWindowThreadProcessId(IntPtr w, out int p);
    public static string Shot(int process, string text, string file) {
        string found = "not found: " + text;
        EnumWindows((top, x) => {
            int p; GetWindowThreadProcessId(top, out p);
            if (p != process || !IsWindowVisible(top)) return true;
            EnumChildWindows(top, (w, y) => {
                var s = new StringBuilder(200); SendMessage(w, 13, (IntPtr)200, s);
                if (!IsWindowVisible(w) || !s.ToString().Replace("\n", " ").StartsWith(text)) return true;
                R a, b; GetWindowRect(top, out a); GetWindowRect(w, out b);
                using (var i = new Bitmap(a.r - a.l, a.b - a.t)) {
                    using (var g = Graphics.FromImage(i)) { var dc = g.GetHdc(); PrintWindow(top, dc, 2); g.ReleaseHdc(dc); }
                    var c = Rectangle.Intersect(Rectangle.FromLTRB(b.l - a.l - 60, b.t - a.t - 30, b.r - a.l + 60, b.b - a.t + 30), new Rectangle(0, 0, i.Width, i.Height));
                    using (var o = i.Clone(c, i.PixelFormat)) o.Save(file);
                }
                found = file; return false;
            }, IntPtr.Zero);
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
'@
New-Item -ItemType Directory -Force ../out | Out-Null
$list = @(
  @('conemu', (Get-ChildItem conemu -Recurse -Filter ConEmu64.exe | Select-Object -First 1).FullName, '', 'colors preview'),
  @('player', (Get-ChildItem player -Recurse -Filter MusicPlayer2.exe | Select-Object -First 1).FullName, '', 'UI Static'),
  @('winspy', "$PWD/winspy/WinSpy_x64.exe", '', 'Capture options'),
  @('colorcpl', 'C:\Windows\System32\colorcpl.exe', '', 'Device selection')
)
foreach ($x in $list) {
  $p = if ($x[2]) { Start-Process $x[1] $x[2] -PassThru } else { Start-Process $x[1] -PassThru }
  Start-Sleep 8
  "$($x[0]): $([Look]::Shot($p.Id, $x[3], "$PWD/../out/look-$($x[0]).png"))" | Tee-Object -Append ../out/look.txt
  if (-not $p.HasExited) { $p.Kill() }
}
Get-Process | Where-Object { $_.Path -like "$PWD\*" } | ForEach-Object { $_.Kill() }
cmake -S .. -B sb -DRSSCALED_WITH_32=OFF | Out-Null
cmake --build sb --config Release --target sample-old-planted sample-planted sample-clean sample-old-clean -- /verbosity:quiet /nologo
