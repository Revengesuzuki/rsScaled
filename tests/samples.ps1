# Runs the sample programs, each built for 64 and for 32 bits, and compares the result with the bugs that are planted in them.
# samples.ps1 -Bin build\bin -Mode real -Out out
# With -Few only what may depend on the scale of the display, for a fake run under at-scale.exe.
#requires -Version 7
param([string]$Bin, [string]$Mode = 'fake', [int]$Scale = 150, [string]$Out = 'out', [switch]$Few)

$expected = @{
    'sample-clean'   = @()
    'sample-planted' = @(
        'cut-text: Download && restart', 'cut-text: Last check: today at 14:32', 'covered-text: Printing region',
        'overlap: Apply', 'cut-text: Reset everything', 'cut-text: There is no way back', 'cut-text: 14 pages are left', 'cut-text: the help desk', 'cut-text: Ink left: 40 percent',
        "covered-text: How many more`ncopies at the end", 'covered-text: Paper size', 'covered-text: Happy with the paper?', 'window-too-big: More settings',
        "cut-text: Use dark ink`nin the other one", 'covered-text: Office/Printers/Second/Floor', 'cut-text: Toner is new',
        'cut-text: Sent at 14:20', 'cut-text: Save paper',
        'covered-text: Tray 1 is full', 'covered-text: Tray 2 is full', 'covered-text: Tray 3 is full', 'covered-text: Tray 4 is full', 'covered-text: Tray 5 is full',
        'covered-text: Tray 6 is full', 'covered-text: Tray 7 is full', 'covered-text: Tray 8 is full', 'covered-text: Tray 9 is full', 'covered-text: Tray 10 is full',
        'covered-text: 纸盒已满', 'covered-text: Tray 12 is full',
        'cut-text: ')    # an edit field, whose text is not reported
    'forms-clean'    = @()
    'forms-planted'  = @('cut-text: Back up now', 'cut-text: Free space: 212 GB', 'covered-text: Keep old copies', 'cut-text: Starts when the computer has been idle for ten minutes')
}
# The same program with the controls that Windows had before the visual styles
$expected['sample-old-clean'] = $expected['sample-clean']
# That one leaves out a check box, because the old box does not grow at a fake scale.
$expected['sample-old-planted'] = $expected['sample-planted'] | Where-Object { $_ -ne 'cut-text: Save paper' }
# These have nothing wrong after a start. The planted one goes wrong when the scale changes while it runs.
$expected['changing-clean'] = @()
$expected['changing-planted'] = if ($Mode -eq 'real') { @('cut-text: Save changes', 'kept-size: Last copy: yesterday at 22:10', 'kept-size: Copies are removed after one year',
        'cut-text: Copies are removed after one year', 'outside-container: Remove old copies', 'overlap: More', 'overlap: Options') } else { @() }
# These take their texts from their resources, and run with longer texts too.
$expected['translated-clean'] = @()
$expected['translated-planted'] = @('cut-text: &Name of the copy:', 'cut-text: Files are copied when the computer is idle', 'cut-text: Save &changes')
$press = @{ translated = @('More'); changing = @('More', 'Options'); sample = @('More settings', 'Export'); forms = @('Schedule') }
$tool = "$Bin/rsscaled.exe"
$runs = @()

foreach ($name in $expected.Keys | Sort-Object | ForEach-Object { $_, "${_}32" }) {
    # The probe for 32 bits is the same in both modes, so two programs are enough for the slower one.
    if ($Mode -eq 'real' -and $name -like '*32' -and $name -notin 'sample-planted32', 'forms-planted32') { continue }
    if ($Few -and $name -notin 'sample-clean', 'sample-planted') { continue }
    $folder = "$Out/$Mode/$name"
    New-Item -ItemType Directory -Force $folder | Out-Null
    $arguments = @($tool, '--mode', $Mode, '--scales', $Scale, '--settle', 700, '--json', "$folder/report.json", '--pictures', $folder, '--keep', $folder)
    if ($Mode -eq 'real' -and $name -like 'changing-*') { $arguments += '--change' }
    if ($name -like 'translated-*') { $arguments += '--longer', '40' }
    foreach ($p in $press[$name.Split('-')[0]]) { $arguments += '--press', $p }
    $runs += @{ label = $name; folder = $folder; want = $expected[$name -replace '32$']; command = $arguments + "$Bin/$name.exe" }
}

# The clean sample behaves differently when it is watched, or only on its first start.
$first = Join-Path ([IO.Path]::GetTempPath()) "rsscaled-first-$PID"
$third = Join-Path ([IO.Path]::GetTempPath()) "rsscaled-third-$PID"
$cross = 'the control "Toner is new" in the window "Printer settings" looks different while rsScaled looks at the program'
$cases = @(
    @('sample-clean', 'error', 2, 'the window "Printer error" is there only while rsScaled looks at the program'),
    @('sample-clean', 'cross', 2, $cross),
    @('forms-clean', 'cross', 2, 'the control "One disk is full" in the window "Backup settings" looks different while rsScaled looks at the program'),
    @('sample-clean', "once=$first", 0, ''))
if ($Mode -eq 'fake') {
    $cases += @(
        @('sample-clean32', 'error', 2, 'the window "Printer error" is there only while rsScaled looks at the program'),
        @('sample-clean32', 'cross', 2, $cross),
        @('sample-clean', 'late', 0, ''),
        @('sample-clean', "fails=$third", 2, 'the window "Printer error" is there only while rsScaled looks at the program'),
        @('sample-planted', 'mirrored', 1, 'covered-text "Printing region"'),
        @('sample-clean', 'less', 2, 'the window "More settings" is there only without rsScaled'),
        @('forms-unaware', '', 2, 'Backup settings: the program is not DPI aware'),
        @('sample-clean', 'end', 2, 'the program ended by itself with code 7. Without rsScaled it opens a window'),
        @('sample-clean', 'quit', 2, 'the program ended by itself with code 3. Without rsScaled, the program ended by itself with code 3', 'Apply'))
}
if ($Mode -eq 'real') {
    $cases += @(
        @('sample-clean', '', 2, 'no text got longer, the program does not take them from its resources', $null, @('--longer', '40')),
        @('changing-system', '', 2, 'the program takes the scale only when it starts', $null, '--change'),
        @('sample-clean', '', 1, '30 of 30 texts in this window still have the size for 100%', $null, '--change'))     # it does not listen at all
}
foreach ($case in $cases) {
    $name, $argument, $code, $text, $button, $option = $case
    if ($Few -and "$name $argument" -notin 'sample-clean cross', 'forms-unaware ') { continue }
    $pressed = @(if ($button) { '--press', $button })
    $runs += @{ label = "$name $($argument -replace '=.*')".Trim(); code = $code; text = $text
        command = @($tool, '--mode', $Mode, '--scales', $Scale, '--settle', 700) + @($option | Where-Object { $_ }) + $pressed + "$Bin/$name.exe" + @($argument | Where-Object { $_ }) }
}

# A real scale is the same for all, so nothing runs beside it. In a fake run each has a desktop of its own, see aside.cpp.
$run = {
    $program, $arguments = $_.command
    $_.output = & $program @arguments 2>&1 | Out-String
    $_.exit = $LASTEXITCODE
}
if ($Mode -eq 'fake') {
    foreach ($r in $runs) { $r.command = @("$Bin/aside.exe") + $r.command }
    $runs | ForEach-Object -ThrottleLimit 4 -Parallel $run
} else {
    $runs | ForEach-Object $run
}
Remove-Item $first, $third -ErrorAction Ignore

$bad = 0
foreach ($r in $runs) {
    if ($r.folder) {
        $found = @()
        if (Test-Path "$($r.folder)/report.json") {
            $states = (Get-Content "$($r.folder)/report.json" -Raw -Encoding utf8 | ConvertFrom-Json).scales.states
            $found = @($states.problems | Where-Object { $_ } | ForEach-Object { "$($_.rule): $($_.text)" })
            # What a clean sample has at 100% is wrong too.
            if (-not $r.want) { $found += @($states.alsoAt100 | Where-Object { $_ } | ForEach-Object { "at 100%, $($_.rule): $($_.text)" }) }
            # A fake run has to reach every text of these programs.
            $found += @($states.notScaled | Where-Object { $_ } | ForEach-Object { "not scaled: $_" })
            if ($r.label -like 'translated-*') { $found += @($states.notLonger | Where-Object { $_ } | ForEach-Object { "not longer: $_" }) }
            # Every label and button of these programs can be seen being drawn.
            $found += @($states.notSeen | Where-Object { $_ } | ForEach-Object { "not seen: $_" })
        }
        $r.code = [int]($r.want.Count -gt 0)
        $wrong = @($r.want | Where-Object { $_ -notin $found } | ForEach-Object { "missed: $_" }) + @($found | Where-Object { $_ -notin $r.want } | ForEach-Object { "false alarm: $_" })
        $about = ", $($found.Count) problems"
    } else {
        $about = ''
        $wrong = @(if (-not $r.output.Contains($r.text)) { "missed: $($r.text)" }
            if ($r.output.Contains('warning:') -ne ($r.text -match '^the (window|control) ')) { 'the warnings' })
    }
    if ($r.exit -eq $r.code -and !$wrong) {
        "ok    $Mode $($r.label)$about"
    } else {
        $bad++
        "WRONG $Mode $($r.label), exit code $($r.exit) instead of $($r.code)"
        $wrong | ForEach-Object { "      $_" }
        $r.output
    }
}
exit [int]($bad -gt 0)
