# The programs of the fourth sample, see PLAN.md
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
d q2087 'https://github.com/Yukhnevich/BrightnessSync/releases/download/v1.3.0/BrightnessSync.exe' portable 'BrightnessSync.exe'
d q2097 'https://github.com/objeck/objeck-lang/releases/download/v2026.9.0/objeck-windows-x64_2026.9.0.zip' zip 'ObLauncher.exe'
d q2228 'https://github.com/UZDoom/UZDoom/releases/download/5.0.3/Windows-UZDoom-Release-x86_64.zip' zip 'uzdoom.exe'
d q2272 'https://github.com/Gsasl/WinOptimizer_exe/releases/download/v1.3.0/PerfectCalendar.exe' portable 'PerfectCalendar.exe'
d q2288 'https://github.com/Deimz/SoundKeeper/releases/download/v1.1.0/SoundKeeper.exe' portable 'SoundKeeper.exe'
d q2502 'https://github.com/anasedf/PimPid/releases/download/v1.0.0/PimPid.exe' portable 'PimPid.exe'
d q2506 'https://github.com/choyy/VirtualDesktopSwitcher/releases/download/1.4.0/VirtualDesktopSwitcher.exe' portable 'VirtualDesktopSwitcher.exe'
d q2534 'https://github.com/leeter/WinMTR-refresh/releases/download/v0.99/WinMTR_x64.zip' zip 'WinMTR.exe'
d q2771 'https://github.com/phatMT97/VKey/releases/download/v4.4.1/VKeyClassic-x64.zip' zip 'VKeyClassic.exe'
d q2777 'https://github.com/runtimenoteslabs/sideband-public/releases/download/v0.1.1/sideband.exe' portable 'sideband.exe'
d q2782 'https://github.com/BoazCohenJ/OutageLog/releases/download/v1.0.0/OutageLog.exe' portable 'OutageLog.exe'
d q2931 'https://github.com/ahmedthebest31/ClipType/releases/download/v3.0.1/ClipType-Windows-x64.exe' portable 'ClipType-Windows-x64.exe'
d q2946 'https://github.com/strobejb/winspy/releases/download/v1.10.0/WinSpy_x64.exe' portable 'WinSpy_x64.exe'
d q2948 'https://github.com/gibbed/SteamAchievementManager/releases/download/7.0.41/SteamAchievementManager-7.0.41.zip' zip 'SAM.Game.exe'
d q2987 'https://github.com/Dave-Lowndes/ShellExec/releases/download/V1.5.1.0/ShellExec.zip' zip 'ShellExec.exe'
d q2990 'https://github.com/thumbcacheviewer/thumbcacheviewer/releases/download/v1.0.4.0/thumbcache_viewer_64.zip' zip 'thumbcache_viewer.exe'
d q3168 'https://github.com/Readarr/Readarr/releases/download/v0.4.18.2805/Readarr.develop.0.4.18.2805.windows-core-x64-installer.exe' inno 'Readarr.exe'
d q3215 'https://github.com/BelalovBM/claude-code-traffic-light/releases/download/v0.9.17/ClaudeCodeTrafficLight.exe' portable 'ClaudeCodeTrafficLight.exe'
d q3227 'https://github.com/okkosh/FN-key-lock/releases/download/v2.0b/fnlock.exe' portable 'fnlock.exe'
d q3378 'https://github.com/tingtmu/meowtab/releases/download/v0.1.0/meowtab.zip' zip 'meowtab.exe'
d q3483 'https://github.com/Vaughanwj/VWMUD2026/releases/download/v1.0.0/vwmud2026-1.0.0-win-x64.zip' zip 'VWMUD2026.exe'
d q3560 'https://github.com/zhugecaomao/ALTRun/releases/download/2026.12.16/ALTRun_v2026.12.16.zip' zip 'ALTRun.exe'
d q3640 'https://github.com/86Box/86BoxManager/releases/download/1.7.4/86BoxManager_1.7.4.zip' zip '86Manager.exe'
d q3645 'https://github.com/i2van/WinNumTip/releases/download/v2.7.0/WinNumTip-x64.zip' zip 'WinNumTip.exe'
d q3681 'https://github.com/MojtabaTajik/WSBBuilder/releases/download/10.0.0.28/WSBBuilder.exe' portable 'WSBBuilder.exe'
d q3729 'https://github.com/ImpulseAdventure/JPEGsnoop/releases/download/v1.8.0/JPEGsnoop_v1_8_0a.zip' zip 'JPEGsnoop.exe'
d q3848 'https://github.com/ynjmxn/gengchou/releases/download/v2.5.4/gengchou-windows-x64.zip' zip 'gengchou.exe'
d q3990 'https://github.com/lkraider/keywise/releases/download/v2.4.0/Keywise-2.4.0-windows-x86_64.zip' zip 'Keywise.exe'
d q4001 'https://github.com/VerySleepy/verysleepy/releases/download/v0.91/verysleepy-0.91.exe' inno 'sleepy.exe'
d q4122 'https://github.com/thxnlo/tether/releases/download/v3.4.2/tether.exe' portable 'tether.exe'
d q4430 'https://github.com/1nstntKaRma/Legacy-Paint-Dark-Mode/releases/download/v1.4/PaintDark.exe' portable 'PaintDark.exe'
d q4436 'https://github.com/JRpersonal/spacemonger/releases/download/v1.4.8/SpaceMonger-x64.exe' portable 'SpaceMonger-x64.exe'
d q4447 'https://github.com/hadufer/ai-usage-monitor/releases/download/v1.9.0/ai-usage-monitor.exe' portable 'ai-usage-monitor.exe'
Get-Process | Where-Object { $_.Path -like "$PWD\*" } | ForEach-Object { "stopped $($_.Path)"; $_.Kill() }
