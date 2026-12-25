# rsScaled

![The same settings window at 100% and at 150%. At 150% one line loses the lower half of its letters and a field covers the end of the label "Printing region".](docs/settings-150.png)

On the left is a window as its author sees it, on a screen set to 100%. On the right is what somebody with a laptop
set to 150% gets.

rsScaled starts a Windows program at 100% and again at the scales you name. It compares the two and lists what no
longer fits, with the size in pixels and a picture of the same control at both scales. For the window above, which is
one of the sample programs in this repository, it says:

```
cut-text "Last check: today at 14:32": 8 of 18 px are cut off at the bottom
  Static id 11 in "Printer settings"
  150-2-cut-text.png
covered-text "Printing region": 30x17 of it is under Edit
  Static id 12 in "Printer settings"
  150-3-covered-text.png
```

## What it reports

| Rule | Meaning |
| --- | --- |
| `cut-text` | The letters do not fit in the space the program draws them in, or stick out of the container. For an edit field only the height counts |
| `covered-text` | Another control lies on top of the text |
| `overlap` | Two buttons, fields or lists lie on each other |
| `outside-container` | A button, field or list sticks out of its container by more than 3 px (at 100%) |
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
pictures are kept as an artifact. So far the action has only run inside this repository.

At 1920x1080 the hosted runner offers 100% to 175%. I have not tried rsScaled above 175%. More inputs are described in [action.yml](action.yml).

## At your desk

```
rsscaled --scales 125,150 --pictures out settings.exe
```

Your display settings stay as they are. Only the program under test is told that the scale is different. This is
called a fake run, and the report says so. It is quicker than changing the scale, but it does not reach everything:
the frames and menus of windows keep their 100% size. The inside of a window can be up to 27 px higher than it would
really be at 150%, so something that just reaches the bottom edge may be missed. Other texts that did not grow are
listed as not checked.

I compared fake and real runs of 18 programs at 150%. Of the texts that grew in the fake run, all but one had the
same size as in the real one. One finding came up only in the fake run. When a fake and a real run disagree, believe
the real one.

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
- Text in lists and trees, and the width of text in edit fields. They scroll, so text that is cut there is normal.
- A picture that runs into the text of the same button.
- A single column of pixels at the left or right end of a text. That much is allowed for rounding.
- Windows that need more than pressing a named element to open.

## How often it is wrong

I ran it on real programs at the real scale, among them parts of Windows itself, and looked at every picture.

| Scale | Programs | Problems reported | Of these wrong |
| --- | --- | --- | --- |
| 125% | 20 | 1 | 0 |
| 150% | 31 | 5 | 1 |
| 175% | 20 | 20 | 1 |

The real ones were cut letters, labels that lost their second word, and windows taller than the screen. The two wrong
ones were a separator line behind a caption and a colon with empty space after it. Both rules have been corrected, and
the program with the colon passes that check now.

Later I took 27 other programs with version 0.2.0, none of them used before. It reported one problem at 150% and four
at 175%: three windows larger than the screen, one of them at both scales, and a cut word. None was wrong.

## How much it misses

`tests/plant.cpp` breaks the layout of a running program on purpose. While rsScaled looks at the program at 150%, it
makes controls smaller or moves them, by 3 px up to about half of their size. Then it compares the pixels, because a
control can lose some space without losing a letter.

| What was done | First set | Second set |
| --- | --- | --- |
| Control too narrow | 54 of 56 found | 27 of 27 found |
| Control too low | 63 of 65 | 32 of 34 |
| Edit field too low | 2 of 2 | |
| Neighbour moved over the text | 38 of 38 | 14 of 14 |
| Text moved past the edge | 71 of 71 | 35 of 35 |
| Field or button moved past the edge | 52 of 52 | 9 of 9 |
| Field or button moved over another | 9 of 9 | 1 of 1 |

The first set is 20 runs on 16 programs. I improved the rules with it, from 261 found to 289 of 293, so its numbers
are better than they should be. The second set is 15 runs on 14 other programs, after that work was done.

In the first set two buttons with a picture that runs into their text were missed, and a text that the program had
shortened with "..." is only a note. The other three misses in both sets are buttons whose text touches the frame.

In 37 cases no letter was hidden. rsScaled was wrong about two of them, both in the second set: a control lay on the
blank end of a text with several lines. It now looks at every line, and these two are gone. A control that only
touches the space below the letters of such a line is still reported. All of these programs draw their text with GDI
or GDI+. What rsScaled cannot see is not counted here.

I also gave it two programs whose authors had fixed cut text. It found the text in the versions before the fix, and
no longer found it in the fixed ones.

## Getting it

The [releases](../../releases) have a finished `rsscaled.exe` for 64-bit Windows. Building it yourself needs CMake 3.24
and Visual Studio 2022 or newer, or MinGW-w64.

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
