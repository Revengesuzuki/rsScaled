# Programs that draw their texts themselves, at the real scale: finds the bugs planted in samples/backup.cs, and counts the false alarms in
# samples/roomy.cs, which has nothing wrong. Only for a machine that is thrown away, because the scale of the display changes.
# wpf.ps1 -Bin build\bin -Out out
#requires -Version 7
param([string]$Bin, [string]$Out = 'out', [string]$Scales = '125,150,175')

$planted = 'cut-text: Look for other computers', 'covered-text: Name of the computer in the office:', 'covered-text: Who may read them:', 'covered-text: Tell me when it is done',
    'cut-text: The disk has room for 40 more copies'
# The same with the newest .NET of this machine, which has a WPF of its own
$major = (dotnet --version) -replace '\..*'
foreach ($kind in 'planted', 'clean', 'roomy', 'monitor') {
    $folder = "$Out/net-$kind"
    New-Item -ItemType Directory -Force $folder | Out-Null
    Copy-Item "$PSScriptRoot/../samples/$($kind -in 'roomy', 'monitor' ? 'roomy' : 'backup').cs", "$PSScriptRoot/../samples/monitor.manifest" $folder
    Set-Content "$folder/net-$kind.csproj" @"
<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><OutputType>WinExe</OutputType><TargetFramework>net$major.0-windows</TargetFramework><UseWPF>true</UseWPF>
<DefineConstants>$($kind -eq 'monitor' ? 'FOLLOWS' : $kind.ToUpper())</DefineConstants>$($kind -eq 'monitor' ? '<ApplicationManifest>monitor.manifest</ApplicationManifest>' : '')<EnableDefaultPageItems>false</EnableDefaultPageItems></PropertyGroup></Project>
"@
    dotnet build $folder -c Release -o "$Bin/net-$kind" -v quiet --nologo
    if ($LASTEXITCODE) { exit 3 }
}

$bad = $texts = $wrong = $looks = 0
$runs = @(, @('wpf-clean', '', 0)) + @(, @('wpf-planted', '', 1))
foreach ($way in 'dock', 'wrap', 'uniform', 'viewbox', 'scroll', 'lists', 'menus', 'tabs', 'watermark', 'trimmed', 'right', 'content', 'turned', 'overlay', 'columns', 'hidden') { $runs += , @('wpf-roomy', $way, ($way -eq 'lists' ? 2 : 0)) }     # in a list everything scrolls, so there is nothing to check
$runs += , @('net-clean', '', 0)
$runs += , @('net-planted', '', 1)
foreach ($way in 'tabs', 'content', 'menus', 'right', 'columns') { $runs += , @('net-roomy', $way, 0) }
$runs += , @('wpf-roomy', 'many', 2)
$runs += , @('wpf-roomy', 'crowd', 0)
# The first of these takes the scale only when it starts, so Windows enlarges it. The others follow.
$runs += , @('wpf-clean', '', 2, '--change')
foreach ($way in 'dock', 'content', 'tabs', 'menus', 'right', 'columns', 'watermark') { $runs += , @('wpf-monitor', $way, 0, '--change') }
foreach ($way in 'dock', 'content', 'tabs', 'right') { $runs += , @('net-monitor', $way, 0, '--change') }
# WPF in a window of Windows Forms, by its own control and as a plain window, and Windows Forms in a WPF window
foreach ($way in 'host', 'child', 'inside') { $runs += , @('hosted-clean', $way, 0) }
foreach ($way in 'host', 'child') { $runs += , @('hosted-planted', $way, 1) }
$sayings = @{ 'wpf-roomy many' = 'it has more elements than rsScaled can look at'; 'wpf-clean --change' = 'the program takes the scale only when it starts' }
foreach ($run in $runs) {
    $name, $way, $want, $change = $run
    $folder = "$Out/$name$way$change"
    New-Item -ItemType Directory -Force $folder | Out-Null
    $press = @(if (-not $way) { '--press', 'More' })
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $output = & "$Bin/rsscaled.exe" --mode real --scales $Scales @press @(if ($change) { $change }) --json "$folder/report.json" --pictures $folder --keep $folder ($name -like 'net-*' ? "$Bin/$name/$name.exe" : "$Bin/$name.exe") @(if ($way) { $way }) @(if ($name -like '*-monitor') { 'follows' }) | Out-String
    $code = $LASTEXITCODE
    $states = (Get-Content "$folder/report.json" -Raw | ConvertFrom-Json).scales.states
    $found = @($states.problems | Where-Object { $_ } | ForEach-Object { "$($_.rule): $($_.text)" } | Sort-Object -Unique)
    $before = @($states.alsoAt100 | Where-Object { $_ } | ForEach-Object { "$($_.rule): $($_.text)" } | Sort-Object -Unique)
    $seen = ($states.textsChecked | Measure-Object -Sum).Sum
    $missed = @(if ($want -eq 1) { ($name -eq 'hosted-planted' ? $planted[0] : $planted) | Where-Object { $_ -notin $found } })
    if ($want -ne 1) { $looks += @($states).Count; $texts += $seen; $wrong += $found.Count }
    $saying = $sayings["$name $way$change"]
    $time = [int]$clock.Elapsed.TotalSeconds
    $good = (-not $saying -or $output.Contains($saying)) -and $code -eq $want -and -not $missed -and ($seen -or $want -eq 2) -and ($want -eq 1 -or -not $before)
    "$($good ? 'ok   ' : 'WRONG') $name $way$change`: $time s, $seen texts, $($found.Count) problems, $($before.Count) at 100% already, exit code $code"
    $missed | ForEach-Object { "      missed: $_" }
    if ($want -ne 1) { $before | ForEach-Object { "      at 100%, $_" } }
    if (-not $good) { $bad++; $output }
}
# A fake scale does not reach the part with WPF, and the report has to say so.
$output = & "$Bin/rsscaled.exe" --mode fake --scales 150 "$Bin/hosted-clean.exe" | Out-String
$good = $LASTEXITCODE -eq 2 -and $output.Contains('only checked at a real scale')
"$($good ? 'ok   ' : 'WRONG') hosted-clean at a fake scale: exit code $LASTEXITCODE"
if (-not $good) { $bad++; $output }
"`nWithout the planted sample: $looks looks, $texts texts, $wrong false alarms"
exit [int]($bad -gt 0)
