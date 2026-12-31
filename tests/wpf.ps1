# Runs the WPF samples at the real scale and shows what rsScaled says. Only for a machine that is thrown away.
# wpf.ps1 -Bin build\bin -Out out
#requires -Version 7
param([string]$Bin, [string]$Out = 'out', [string]$Scales = '125,150,175')

foreach ($name in 'wpf-clean', 'wpf-planted') {
    New-Item -ItemType Directory -Force "$Out/$name" | Out-Null
    & "$Bin/rsscaled.exe" --mode real --scales $Scales --press More --json "$Out/$name/report.json" --pictures "$Out/$name" --keep "$Out/$name" "$Bin/$name.exe"
    "exit code $LASTEXITCODE`n"
}
exit 0
