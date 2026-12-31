# Programs that draw their texts themselves, at the real scale: finds the bugs planted in samples/backup.cs, and counts the false alarms in
# samples/roomy.cs, which has nothing wrong. Only for a machine that is thrown away, because the scale of the display changes.
# wpf.ps1 -Bin build\bin -Out out
#requires -Version 7
param([string]$Bin, [string]$Out = 'out', [string]$Scales = '125,150,175')

$planted = 'cut-text: Look for other computers', 'covered-text: Name of the computer in the office:', 'covered-text: Who may read them:', 'covered-text: Tell me when it is done',
    'cut-text: The disk has room for 40 more copies'
$bad = $texts = $wrong = $looks = 0
$runs = @(, @('wpf-clean', '', 0)) + @(, @('wpf-planted', '', 1))
foreach ($way in 'dock', 'wrap', 'uniform', 'viewbox', 'scroll', 'lists', 'menus', 'tabs', 'watermark', 'trimmed', 'right', 'content', 'turned', 'overlay', 'columns') { $runs += , @('wpf-roomy', $way, ($way -eq 'lists' ? 2 : 0)) }     # in a list everything scrolls, so there is nothing to check
foreach ($run in $runs) {
    $name, $way, $want = $run
    $folder = "$Out/$name$way"
    New-Item -ItemType Directory -Force $folder | Out-Null
    $press = @(if (-not $way) { '--press', 'More' })
    $output = & "$Bin/rsscaled.exe" --mode real --scales $Scales @press --json "$folder/report.json" --pictures $folder --keep $folder "$Bin/$name.exe" @(if ($way) { $way }) | Out-String
    $code = $LASTEXITCODE
    $states = (Get-Content "$folder/report.json" -Raw | ConvertFrom-Json).scales.states
    $found = @($states.problems | Where-Object { $_ } | ForEach-Object { "$($_.rule): $($_.text)" } | Sort-Object -Unique)
    $before = @($states.alsoAt100 | Where-Object { $_ } | ForEach-Object { "$($_.rule): $($_.text)" } | Sort-Object -Unique)
    $seen = ($states.textsChecked | Measure-Object -Sum).Sum
    $missed = @(if ($want -eq 1) { $planted | Where-Object { $_ -notin $found } })
    if ($want -ne 1) { $looks += @($states).Count; $texts += $seen; $wrong += $found.Count }
    $good = $code -eq $want -and -not $missed -and ($seen -or $want -eq 2) -and ($want -eq 1 -or -not $before)
    "$($good ? 'ok   ' : 'WRONG') $name $way`: $seen texts, $($found.Count) problems, $($before.Count) at 100% already, exit code $code"
    $missed | ForEach-Object { "      missed: $_" }
    if ($want -ne 1) { $before | ForEach-Object { "      at 100%, $_" } }
    if (-not $good) { $bad++; $output }
}
"`nWithout the planted sample: $looks looks, $texts texts, $wrong false alarms"
exit [int]($bad -gt 0)
