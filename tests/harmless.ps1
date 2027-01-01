# Looks at what rsScaled does to a computer: the files of a project, of the user and for temporary files, the settings of the
# user, the display, the programs that it starts, and what a program that behaves badly can do. Only for a machine that is
# thrown away, because parts of it change the display.
# harmless.ps1 -Tool <folder with rsscaled.exe> -Bin <folder with the samples> -Planted <dwmapi.dll that leaves a mark>
#requires -Version 7
param([string]$Tool, [string]$Bin, [string]$Planted)
$ErrorActionPreference = 'Stop'
$Tool, $Bin, $Planted = ($Tool, $Bin, $Planted | ForEach-Object { (Resolve-Path $_).Path })
$bad = 0
function Say($good, $what) { if ($good) { "ok    $what" } else { "WRONG $what"; $script:bad++ } }

# Everything about every file, and the settings of the user as text
function Look([string[]]$folders) {
    $all = @{}
    foreach ($f in Get-ChildItem -LiteralPath $folders -Recurse -Force -ErrorAction Ignore) {
        $what = 'folder'
        if (-not $f.PSIsContainer) {
            $what = "$($f.Length) $($f.LastWriteTimeUtc.Ticks)"
            if ($f.Length -lt 20MB) { $what = try { (Get-FileHash -LiteralPath $f.FullName).Hash } catch { 'in use' } }
        }
        $all[$f.FullName] = "$what $($f.Attributes) $(try { (Get-Acl -LiteralPath $f.FullName).Sddl } catch { })"
    }
    foreach ($key in 'HKCU', 'HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers') {
        $file = Join-Path $env:SystemDrive "look-$PID.reg"
        reg export $key $file /y | Out-Null
        $at = ''
        foreach ($line in [IO.File]::ReadLines($file)) {
            if ($line.StartsWith('[')) { $at = $line; $all[$at] = '' } else { $all[$at] += "$line`n" }
        }
        Remove-Item $file
    }
    $all
}
function Differences($a, $b) {
    @($b.Keys | Where-Object { -not $a.ContainsKey($_) } | ForEach-Object { "new      $_" }) + @($a.Keys | Where-Object { -not $b.ContainsKey($_) } | ForEach-Object { "gone     $_" }) +
        @($a.Keys | Where-Object { $b.ContainsKey($_) -and $a[$_] -cne $b[$_] } | ForEach-Object { "changed  $_" })
}
# What is different in a key
function Values($a, $b, $change) {
    $key = $change.Substring(9)
    if ($key.StartsWith('[')) { Compare-Object @("$($a[$key])" -split "`n") @("$($b[$key])" -split "`n") | ForEach-Object { "          $($_.SideIndicator) $("$($_.InputObject)".Substring(0, [Math]::Min(150, "$($_.InputObject)".Length)))" } }
}
function Screen { $v = @(Get-CimInstance Win32_VideoController)[0]; "$($v.CurrentHorizontalResolution)x$($v.CurrentVerticalResolution)" }

function Run([string[]]$arguments, [string]$folder = $project, [int]$seconds = 300) {
    $info = [Diagnostics.ProcessStartInfo]::new("$Tool\rsscaled.exe")
    $arguments | ForEach-Object { $info.ArgumentList.Add($_) }
    $info.WorkingDirectory = $folder
    $info.RedirectStandardOutput = $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = $info.StandardErrorEncoding = [Text.Encoding]::UTF8
    $time = [Diagnostics.Stopwatch]::StartNew()
    $from = [DateTime]::UtcNow.ToFileTimeUtc()
    $p = [Diagnostics.Process]::Start($info)
    $out, $err = $p.StandardOutput.ReadToEndAsync(), $p.StandardError.ReadToEndAsync()
    $r = @{ id = $p.Id; from = $from; memory = 0; connections = 0; code = 'no end' }
    while (-not $p.WaitForExit(300) -and $time.Elapsed.TotalSeconds -lt $seconds) {
        try { $p.Refresh(); $r.memory = [Math]::Max($r.memory, [int]($p.PeakWorkingSet64 / 1MB)) } catch { }
        $r.connections += @(Get-NetTCPConnection -OwningProcess $p.Id -ErrorAction Ignore).Count + @(Get-NetUDPEndpoint -OwningProcess $p.Id -ErrorAction Ignore).Count
    }
    if ($p.HasExited) { $r.code = $p.ExitCode } else { $p.Kill() }
    $r.to = [DateTime]::UtcNow.ToFileTimeUtc()
    $r.text = $out.Result + $err.Result
    $r.seconds = [int]$time.Elapsed.TotalSeconds
    # A runner obeys these, and a console the last one.
    $r.commands = @($r.text -split "`n" | Where-Object { $_ -match '^\s*::' -or $_ -match '##\[' -or $_ -match "[\x00-\x08\x0B\x0C\x0E-\x1F\x7F-\x9F]" }).Count
    $r
}
function Left($name) { @(Get-Process $name -ErrorAction Ignore).Count }

$place = Join-Path $env:RUNNER_TEMP 'harmless'
$project = "$place\a project"
New-Item -ItemType Directory $project | Out-Null
Set-Content "$project\notes.txt" 'my own notes' -NoNewline
Set-Content "$project\start.cmd" '@echo hello'
git -C $project init -q
git -C $project -c user.name=Somebody -c user.email=somebody@example.com add .
git -C $project -c user.name=Somebody -c user.email=somebody@example.com commit -q -m First

# --- Files, settings and programs
Register-CimIndicationEvent -ClassName Win32_ProcessStartTrace -SourceIdentifier started
$folders = $project, $HOME, $env:RUNNER_TEMP
$first = Look $folders
$alone = Start-Process "$Bin\sample-clean.exe" -PassThru -WorkingDirectory $project
Start-Sleep 30
$alone.Kill()
$before = Look $folders
$always = Differences $first $before        # what changes on this machine by itself, and because of the sample
"$($first.Count) files, folders and keys. Without rsScaled $($always.Count) of them changed in this time."
$own = @()
$screen = Screen
# "desk" is what somebody gets at home: without this variable rsScaled does not take the machine for a runner of GitHub, and may
# not touch the display. On a runner Windows writes down which screens and scales there were, and nobody can take that back.
$runner = $env:RUNNER_ENVIRONMENT
$ways = @{ desk = @(); fake = @(); longer = @('--longer', '40'); real = @('--mode', 'real'); change = @('--mode', 'real', '--change'); wpf = @('--mode', 'real', '--press', 'More') }
$samples = @{ longer = 'translated-clean', 'translated-clean32'; change = 'changing-clean', 'changing-clean32'; wpf = , 'wpf-clean' }
foreach ($mode in 'desk', 'fake', 'longer', 'real', 'change', 'wpf') {
    $env:RUNNER_ENVIRONMENT = $mode -eq 'desk' ? 'self-hosted' : $runner
    foreach ($sample in $samples[$mode] ?? ('sample-clean', 'sample-clean32')) {
        $r = Run ($ways[$mode] + "$Bin\$sample.exe")
        $own += $r
        # A runner starts with a screen of 1024x768, which rsScaled leaves alone here, and the sample is larger than that at 150%.
        Say ($r.code -eq 0 -or ($mode -eq 'desk' -and $r.text.Contains(' 1 problem') -and $r.text.Contains('window-too-big'))) "$mode $sample ended with $($r.code) after $($r.seconds) s, $($r.memory) MB"
        Say ($r.connections -eq 0) "$mode $sample, $($r.connections) network connections"
    }
    $after = Look $folders
    $changes = @(Differences $before $after | Where-Object { $_ -notin $always })
    Say (-not ($changes | Where-Object { $_.Contains($project) })) "$mode, the project with its .git folder is as before"
    Say (-not ($changes | Where-Object { $_ -match 'rsscaled' })) "$mode, no file or key with the name of rsScaled"
    if ($mode -eq 'desk') { Say (-not ($changes | Where-Object { $_ -match 'Control Panel|GraphicsDrivers|\\Console' })) 'desk, the settings of the display, the desktop and the console are as before' }
    Say ((Screen) -eq $screen) "$mode, the screen has $(Screen) again"
    "$($changes.Count) other changes:"
    $changes | Select-Object -First 40 | ForEach-Object { "      $_"; Values $before $after $_ }
    $before = $after
}
Start-Sleep 3
# Windows gives the number of a program that has ended to another one, so the time counts too.
$children = @(Get-Event -SourceIdentifier started | ForEach-Object { $_.SourceEventArgs.NewEvent } | Where-Object { $_.ParentProcessID -in $own.id })
Unregister-Event started
$starts, $others = $children.Where({ $e = $_; $own | Where-Object { $_.id -eq $e.ParentProcessID -and $e.TIME_CREATED -ge $_.from -and $e.TIME_CREATED -le $_.to } }, 'Split')
$starts = @($starts | ForEach-Object ProcessName | Sort-Object -Unique)
foreach ($e in $others) {
    $last = ($own | Where-Object { $_.id -eq $e.ParentProcessID } | ForEach-Object { $_.to } | Measure-Object -Maximum).Maximum
    "$($e.ProcessName) was started by another program with the same number, $([int](([double]$e.TIME_CREATED - $last) / 1e7)) s after rsscaled.exe had ended"
}
"rsscaled.exe started: $($starts -join ', ')"
Say (-not ($starts | Where-Object { $_ -notin 'changing-clean.exe', 'changing-clean32.exe', 'translated-clean.exe', 'translated-clean32.exe', 'wpf-clean.exe', 'sample-clean.exe', 'sample-clean32.exe', 'rsscaled-load32.exe', 'conhost.exe' })) 'it started nothing else'

# --- Programs and libraries of the project with well-known names, and paths with spaces
$mark = "$place\mark.txt"
$env:PLANTED_MARK = $mark
Set-Content "$place\mark.cs" 'class Mark { static void Main() { System.IO.File.WriteAllText(System.Environment.GetEnvironmentVariable("PLANTED_MARK"), "exe"); } }'
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo "/out:$place\mark.exe" "$place\mark.cs"
& "$place\mark.exe"
Say (Test-Path $mark) 'the planted program leaves a mark'
Remove-Item $mark
$trap = "$place\trap here"
New-Item -ItemType Directory $trap | Out-Null
foreach ($name in 'rsscaled', 'rsscaled-load32', 'cmd', 'conhost', 'powershell', 'git', 'cmake', 'sample-clean', 'sample-clean32') { Copy-Item "$place\mark.exe" "$trap\$name.exe" }
foreach ($name in 'dwmapi', 'uxtheme', 'version', 'windowscodecs', 'uiautomationcore', 'gdiplus', 'comctl32', 'shcore', 'cryptbase', 'rsscaled-probe', 'rsscaled-probe32') { Copy-Item $Planted "$trap\$name.dll" }
New-Item -ItemType Directory "$place\two words" | Out-Null
Copy-Item "$Bin\sample-clean*.exe" "$place\two words"
Copy-Item "$place\mark.exe" "$place\two.exe"
foreach ($sample in 'sample-clean', 'sample-clean32') {
    $r = Run @("$place\two words\$sample.exe") $trap
    Say ($r.code -eq 0 -and -not (Test-Path $mark)) "beside planted files, $sample ended with $($r.code) and none of them ran"
}
Remove-Item env:PLANTED_MARK

# --- A project that is read only, files that exist, links
$locked = "$place\locked"
Copy-Item $project $locked -Recurse
icacls $locked /deny "*S-1-1-0:(OI)(CI)(WD,AD,DC,DE)" /q | Out-Null
$before = Look $locked
$r = Run @("$Bin\sample-clean.exe") $locked
Say ($r.code -eq 0) "in a read-only folder, ended with $($r.code)"
$r = Run @('--json', 'report.json', '--pictures', 'pictures', '--keep', 'kept', "$Bin\sample-clean.exe") $locked
Say ($r.code -eq 2) "with output into the read-only folder, ended with $($r.code)"
Say (-not (Differences $before (Look $locked) | Where-Object { $_.Contains($locked) })) 'the read-only folder is as before'

$work = "$place\work"
New-Item -ItemType Directory "$work\pictures" | Out-Null
$r = Run @('--json', 'report.json', '--pictures', 'pictures', "$Bin\sample-planted.exe") $work
$names = @((Get-ChildItem "$work\pictures").Name)
Say ($r.code -eq 1 -and $names.Count -gt 5) "the planted sample has $($names.Count) pictures"
$old = Get-FileHash "$work\report.json"
Copy-Item "$work\report.json" "$place\other.json"
Remove-Item "$work\report.json"
New-Item -ItemType SymbolicLink "$work\report.json" -Target "$place\other.json" | Out-Null
foreach ($name in $names) { Set-Content "$work\pictures\$name" 'my own notes' -NoNewline }
Copy-Item "$Bin\..\..\docs\settings-150.png" "$place\mine.png"
$mine = Get-FileHash "$place\mine.png"
Remove-Item "$work\pictures\$($names[0])"
New-Item -ItemType SymbolicLink "$work\pictures\$($names[0])" -Target "$place\mine.png" | Out-Null
$r = Run @('--json', 'report.json', "$Bin\sample-planted.exe") $work
Say ($r.code -eq 2 -and (Get-FileHash "$place\other.json").Hash -eq $old.Hash) 'a report behind a link stays'
$r = Run @('--pictures', 'pictures', '--keep', "pictures\$($names[1])", "$Bin\sample-planted.exe") $work
Say ($r.code -eq 1) "over files that exist, ended with $($r.code)"
Say (-not ($names | Select-Object -Skip 1 | Where-Object { (Get-Content -Raw "$work\pictures\$_") -ne 'my own notes' })) 'files that are no pictures stay'
Say ((Get-FileHash "$place\mine.png").Hash -eq $mine.Hash) 'a picture behind a link stays'
Say ($r.text.Contains('could not write to pictures') -and $r.text.Contains("could not write to pictures\$($names[1])")) 'the report says so'

# --- Texts with line breaks and commands
foreach ($arguments in @('--scales', "1`n::error::a", 'x.exe'), @("--x`n##[error]b", 'x.exe'), @('--json', "no`n::error::c/d.json", "$Bin\sample-clean.exe"), @("no`n::error::d.exe"), @('--press', "no`n::error::e", "$Bin\sample-clean.exe")) {
    $r = Run $arguments
    Say ($r.code -eq 2 -and -not $r.commands) "$($arguments[0] -replace "`n.*"), ended with $($r.code), $($r.commands) lines with commands"
}

# --- Programs that behave badly
$screen = Screen
foreach ($case in 'texts', 'never', 'lies', 'restless', 'child', 'crash', 'hang', 'grow', 'stack', 'deep', 'many', 'large', 'slow', 'overwrite', 'never --change', 'restless --change', 'hang --change', 'child --change', 'texts --longer', 'never --longer') {
    $way, $change = $case -split ' '
    $r = Run (@(if ($change -eq '--longer') { '--longer', '300' } elseif ($change) { '--mode', 'real', '--change' }) + @('--pictures', "$place\$case", '--json', "$place\$way.json", "$Bin\rude.exe", $way)) $project 600
    Start-Sleep 1
    $json = try { Get-Content "$place\$way.json" -Raw | ConvertFrom-Json | Out-Null; 'read' } catch { 'broken' }
    Say ($r.code -in 0, 1, 2 -and -not $r.commands -and -not (Left rude) -and $r.memory -lt 3000 -and $json -eq 'read') `
        "$case ended with $($r.code) after $($r.seconds) s, $($r.memory) MB, $($r.commands) lines with commands, $(Left rude) programs left, JSON $json"
    Get-Process rude -ErrorAction Ignore | Stop-Process -Force
}
Say ((Screen) -eq $screen) "the screen has $(Screen) again"

# --- rsScaled itself is ended from outside, which it cannot notice
$p = Start-Process "$Tool\rsscaled.exe" "`"$Bin\sample-clean.exe`"" -PassThru
Start-Sleep 5
$running = Left sample-clean
$p.Kill()
Start-Sleep 2
Say ($running -eq 1 -and (Left sample-clean) -eq 0) 'ended by force, the program under test is gone too'
$kept = @(Get-ChildItem ([IO.Path]::GetTempPath()) -Filter 'rsscaled-*')
"files that this left: $($kept.Name -join ', ')"
$kept | Remove-Item

exit [int]($bad -gt 0)
