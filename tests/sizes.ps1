# Compares how large controls make themselves at a fake scale and at a real one. Only on a GitHub-hosted runner.
# sizes.ps1 -Bin build\bin
#requires -Version 7
param([string]$Bin)

# Windows draws scroll bars itself, at the scale of the display. The space in a list header, 2 px above and below, comes from there too.
# A month without visual styles takes a font that Windows only makes when somebody signs in.
# At 125% the work area is still so large that Windows gives a maximized window the real one.
$known = 'scroll bars$|list header$|^without them, its own font, month$'
$bad = 0
foreach ($scale in 125, 150, 175) {
    $real = & "$Bin/at-scale.exe" $scale "$Bin/sizes.exe"
    $fake = & "$Bin/at-scale.exe" 100 "$Bin/sizes.exe" ($scale * 96 / 100)
    if ($real.Count -lt 50 -or $real.Count -ne $fake.Count) { "WRONG $scale%: $($real.Count) and $($fake.Count) sizes"; exit 1 }
    $other = 0
    for ($i = 0; $i -lt $real.Count; ++$i) {
        if ($real[$i] -eq $fake[$i]) { continue }
        $name = $real[$i] -replace ': [^:]*$'
        if ($name -match $known -or ($scale -eq 125 -and $name -match 'where a maximized window ends$')) { ++$other; continue }
        "WRONG $scale%, $($real[$i]), at the fake scale $($fake[$i] -replace '.*: ')"
        ++$bad
    }
    "$scale%: $($real.Count) sizes, $other known differences"
}
exit [int]($bad -gt 0)
