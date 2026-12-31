# How often longer texts give a false alarm. samples/growing.cpp has room for them in many ways and nothing wrong, so every
# problem counts.
# growing.ps1 -Bin build\bin -Out out
#requires -Version 7
param([string]$Bin, [string]$Out = 'out', [int]$Percent = 40)

$ways = 'room', 'old', 'memory', 'library', 'sheet', 'languages', 'measured', 'wrapped', 'painted', 'formats', 'lists', 'scroll', 'names', 'ansi', 'system', 'common',
    'russian', 'greek', 'japanese', 'arabic', 'hindi', 'thai'
$texts = $same = $wrong = $broken = 0
foreach ($bits in '', '32') {
    foreach ($way in $ways) {
        $folder = "$Out/$way$bits"
        New-Item -ItemType Directory -Force $folder | Out-Null
        $output = & "$Bin/rsscaled.exe" --mode fake --longer $Percent --scales 125 --json "$folder/report.json" --pictures $folder --keep $folder "$Bin/growing$bits.exe" $way | Out-String
        $code = $LASTEXITCODE
        $longer = @((Get-Content "$folder/report.json" -Raw | ConvertFrom-Json).scales | Where-Object longer)
        $found = @($longer.states.problems | Where-Object { $_ })
        $left = @($longer.states.notLonger | Where-Object { $_ })
        $seen = ($longer.states.textsChecked | Measure-Object -Sum).Sum
        $texts += $seen
        $same += $left.Count
        $wrong += $found.Count
        "$way$bits`: $seen texts, $($found.Count) false alarms, $($left.Count) not longer, exit code $code"
        if ($found -or -not $seen -or $longer.error -or $longer.states.notChecked) { $broken++ }
        if ($code -or $found -or $left) { $output }
    }
}
"`n$($ways.Count) ways to have room, for 64 and for 32 bits, $texts texts, $same of them not longer, $wrong false alarms, $broken without a clean result"
exit [int]($broken -gt 0)
