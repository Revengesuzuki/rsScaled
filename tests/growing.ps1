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
        $all = (Get-Content "$folder/report.json" -Raw | ConvertFrom-Json).scales
        $longer = @($all | Where-Object longer)
        $found = @($longer.states.problems | Where-Object { $_ })
        $left = @($longer.states.notLonger | Where-Object { $_ })
        $seen = ($longer.states.textsChecked | Measure-Object -Sum).Sum
        $texts += $seen
        $same += $left.Count
        $wrong += $found.Count
        "$way$bits`: $seen texts, $($found.Count) false alarms, $($left.Count) not longer, exit code $code"
        if ($code -or $found -or -not $seen -or $longer.error -or $longer.states.notChecked) { $broken++ }
        if ($code -or $found -or $left) { $output }
        # What is wrong at 100% already does not count above, but it is just as wrong.
        if ($all.states.alsoAt100 | Where-Object { $_ }) { $broken++; Get-Content "$folder/100-0.tsv" | Where-Object { $_ -match '^(drawn|window)' } }
    }
}
# With MFC, where the machine has it. The planted one has no room.
foreach ($name in 'mfc-clean', 'mfc-clean32', 'mfc-planted', 'mfc-planted32', 'mfc-clean-dll', 'mfc-clean-dll32', 'mfc-planted-dll', 'mfc-planted-dll32') {
    foreach ($way in '', 'sheet') {
        if (-not (Test-Path "$Bin/$name.exe")) { "$name was not built"; continue }
        $output = & "$Bin/rsscaled.exe" --mode fake --longer $Percent --scales 125 --json "$Out/$name.json" --pictures $Out "$Bin/$name.exe" @(if ($way) { $way }) | Out-String
        $code = $LASTEXITCODE
        $scales = (Get-Content "$Out/$name.json" -Raw | ConvertFrom-Json).scales
        $longer = @($scales | Where-Object longer)
        $found = @($longer.states.problems | Where-Object { $_ } | ForEach-Object { "$($_.rule): $($_.text)" })
        $left = @($longer.states.notLonger | Where-Object { $_ })
        $hidden = @($scales.states.notInView | Where-Object { $_ })        # a page that is too small
        $good = -not $hidden -and ($name -like '*planted*' ? $code -eq 1 -and 'cut-text: Name of the printer:' -in $found -and 'cut-text: The printer is ready' -in $found : $code -eq 0 -and -not $found)
        "$($good ? 'ok   ' : 'WRONG') $name $way`: $($found.Count) problems, $($left.Count) not longer, exit code $code"
        if (-not $good) { $broken++; $output }      # the buttons of the sheet itself belong to Windows and stay as they are
    }
}
# Windows lays out a property sheet by itself. This shows whether it does the same at the real scale. Only on a runner.
if ($env:GITHUB_ACTIONS) { & "$Bin/rsscaled.exe" --mode real --scales 125,150 "$Bin/growing.exe" sheet | Out-String; & "$Bin/rsscaled.exe" --mode real --scales 125,150 "$Bin/mfc-clean.exe" sheet | Out-String }
"`n$($ways.Count) ways to have room, for 64 and for 32 bits, $texts texts, $same of them not longer, $wrong false alarms, $broken without a clean result"
exit [int]($broken -gt 0)
