# The programs of the fourth sample that are damaged or run again, see PLAN.md
$ErrorActionPreference = 'Continue'
function d($n, $u, $t, $one) {
  New-Item -ItemType Directory -Force $n | Out-Null
  $a = "$PWD\$n.bin.exe"
  curl.exe -sSL -o $a $u
  if ($t -eq 'portable') { Copy-Item $a "$n/$one" }
  elseif ($t -eq 'zip') { 7z x $a "-o$n" -y | Out-Null }
  else {
    $p = Start-Process $a "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /DIR=`"$PWD\$n`"" -PassThru
    if (-not $p.WaitForExit(90000)) { $p.Kill() }
  }
  "$n $((Get-ChildItem $n -Recurse -Filter *.exe).Count) $((Get-FileHash $a).Hash.Substring(0, 12))"
}
d q1972 'https://github.com/abooodbah/leanrows/releases/download/v0.11.0/LeanRows-v0.11.0-windows-x64-unsigned.zip' zip 'leanrows.exe'
d q2070 'https://github.com/ivanxfernandez/Apple-Music-Scrobbler/releases/download/v1.7.0/AppleMusicScrobbler.exe' portable 'AppleMusicScrobbler.exe'
d q2097 'https://github.com/objeck/objeck-lang/releases/download/v2026.9.0/objeck-windows-x64_2026.9.0.zip' zip 'ObLauncher.exe'
d q2534 'https://github.com/leeter/WinMTR-refresh/releases/download/v0.99/WinMTR_x64.zip' zip 'WinMTR.exe'
d q2771 'https://github.com/phatMT97/VKey/releases/download/v4.4.1/VKeyClassic-x64.zip' zip 'VKeyClassic.exe'
d q2782 'https://github.com/BoazCohenJ/OutageLog/releases/download/v1.0.0/OutageLog.exe' portable 'OutageLog.exe'
d q2987 'https://github.com/Dave-Lowndes/ShellExec/releases/download/V1.5.1.0/ShellExec.zip' zip 'ShellExec.exe'
d q2990 'https://github.com/thumbcacheviewer/thumbcacheviewer/releases/download/v1.0.4.0/thumbcache_viewer_64.zip' zip 'thumbcache_viewer.exe'
d q3227 'https://github.com/okkosh/FN-key-lock/releases/download/v2.0b/fnlock.exe' portable 'fnlock.exe'
d q3483 'https://github.com/Vaughanwj/VWMUD2026/releases/download/v1.0.0/vwmud2026-1.0.0-win-x64.zip' zip 'VWMUD2026.exe'
d q4436 'https://github.com/JRpersonal/spacemonger/releases/download/v1.4.8/SpaceMonger-x64.exe' portable 'SpaceMonger-x64.exe'
Get-Process | Where-Object { $_.Path -like "$PWD\*" } | ForEach-Object { "stopped $($_.Path)"; $_.Kill() }
