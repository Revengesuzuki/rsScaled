# How often a change of the scale gives a false alarm. samples/following.cpp follows the change in many ways and has nothing
# wrong, so every problem counts. Only for a machine that is thrown away, because the scale of the display changes.
# following.ps1 -Bin build\bin -Out out
#requires -Version 7
param([string]$Bin, [string]$Out = 'out', [string]$Scales = '125,150,175')

$ways = 'plain', 'relative', 'measured', 'owner', 'first', 'wrapped', 'mirrored', 'scroll', 'common', 'painted', 'gdiplus', 'late', 'again', 'dialog'
$looks = $texts = $wrong = $broken = 0
foreach ($way in $ways) {
    $folder = "$Out/$way"
    New-Item -ItemType Directory -Force $folder | Out-Null
    $output = & "$Bin/rsscaled.exe" --mode real --change --scales $Scales --json "$folder/report.json" --pictures $folder --keep $folder "$Bin/following.exe" $way | Out-String
    $code = $LASTEXITCODE
    $all = (Get-Content "$folder/report.json" -Raw | ConvertFrom-Json).scales
    $changed = @($all | Where-Object changed)
    $started = @(($all | Where-Object { -not $_.changed }).states.problems | Where-Object { $_ })
    $found = @($changed.states.problems | Where-Object { $_ })
    $seen = ($changed.states.textsChecked | Measure-Object -Sum).Sum
    $looks += @($changed.states).Count
    $texts += $seen
    $wrong += $found.Count
    "$way`: $(@($changed.states).Count) looks after a change, $seen texts, $($found.Count) false alarms, $($started.Count) after a start, exit code $code"
    if ($code) { $broken++; $output }
}
"`n$($ways.Count) ways to follow, $looks looks after a change, $texts texts, $wrong false alarms, $broken ways without a clean result"
exit [int]($broken -gt 0)
