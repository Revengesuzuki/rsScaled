# rsScaled

```
150%
  start: 1 window, 13 texts checked, 6 problems
    not there at 100%:
      cut-text "Download && restart": 11 px do not fit at the right, ...
        Button id 10 in "Printer settings"
        150-1-cut-text.png
      covered-text "Printing region": 31x18 of it is under Edit
        Static id 12 in "Printer settings"
        150-3-covered-text.png
```

A button that says "Download & restart" at 100% can say "ownload & resta" on a laptop set to 150%. The person who
wrote it has a different screen and never sees it.

rsScaled starts a Windows program at 100% and again at the scales you name. It compares the two and lists what no
longer fits, with the size in pixels and a picture of the same control at both scales.

## What it reports

| Rule | Meaning |
| --- | --- |
| `cut-text` | The letters do not fit in the space the program draws them in, or stick out of the container |
| `covered-text` | Another control lies on top of the text |
| `overlap` | Two buttons, fields or lists lie on each other |
| `outside-container` | More than a quarter of a control is outside its container |
| `window-too-big` | The window is larger than the screen without the taskbar |

Text that the program shortens with "..." itself is a note, not a problem. So is a window that would fit but opened
partly outside the screen. Problems that are already there at 100% have their own list and only count with `--strict`.

It does not guess text sizes from fonts. It sits inside the program while the program draws, and asks Windows how
much room each text needs.

## In a workflow

```yaml
- uses: Revengesuzuki/rsScaled@main
  with:
    program: build/Release/settings.exe
    scales: 125,150
    press: |
      Options
      Advanced
```

The job has to run on `windows-latest`. The action builds rsScaled, sets the screen to 1920x1080, changes the real
display scale, and puts everything back at the end. `press` names buttons, tabs or menu items to press one after the
other, and the windows are checked again after each one. The step fails when something is found. The report and the
pictures are kept as an artifact.

At 1920x1080 the hosted runner offers 100% to 175%. More inputs are described in [action.yml](action.yml).

## At your desk

```
rsscaled --scales 125,150 --pictures out settings.exe
```

Your display settings stay as they are. Only the program under test is told that the scale is different. This is
called a fake run, and the report says so. It is quicker than changing the scale, but it does not reach everything:
menus, and toolbars or lists that use the system font, keep their 100% size. Texts that did not grow are listed as
not checked.

I compared fake and real runs of 19 programs at 150%. Of the texts that grew in the fake run, all but one had the
same size as in the real one. One finding came up only in the fake run. One program crashed in it. When a fake and
a real run disagree, believe the real one.

`--mode real` changes the display scale and refuses to work anywhere but on a runner hosted by GitHub.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Nothing found |
| 1 | At least one problem |
| 2 | Could not check: the program did not start, ended early, or drew no text that rsScaled can see |

`--json FILE` writes the same report for other tools.

## What it cannot see

- Text drawn with DirectWrite: WPF, WinUI, Avalonia, Qt, browsers. Only the size of their windows is checked, and the
  result is 2 unless that finds something. GDI and GDI+ are covered, which means plain Win32, MFC, Windows Forms and
  most programs built on them.
- Programs that are not DPI aware. Windows enlarges them like a picture, so nothing inside moves. Again only the
  window size is checked.
- 32-bit programs and programs that ask for administrator rights.
- Text in lists, trees and edit fields. They scroll, so text that is cut there is normal.
- Windows that need more than pressing a named element to open.

## How often it is wrong

I ran it on 31 programs at a real 150%, among them parts of Windows itself, and looked at every picture. It reported
five problems in four of them. Four were real: the bottom of letters cut off, or a window taller than the screen. One
was wrong, a separator line behind a caption, and the rule for that has been corrected. I did not search these
programs by hand for problems it missed.

I also gave it two programs whose authors had fixed cut text. It found the text in the versions before the fix, and
no longer found it in the fixed ones.

## Building

CMake 3.24 and Visual Studio 2022 or newer, or MinGW-w64.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

This gives `rsscaled.exe` and `rsscaled-probe.dll`, which belong in the same folder. It also builds sample programs
with planted bugs. `tests/samples.ps1` checks that each of those is found and that the clean samples stay clean.

rsScaled loads its DLL into the program it tests and changes how a few Windows functions behave there. Virus scanners
may dislike that. The program and everything it started are closed at the end, so do not run it on something with
unsaved work.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Function hooks come from
[MinHook](https://github.com/TsudaKageyu/minhook) under the BSD 2-Clause license, see [licenses](licenses/MinHook.txt).
