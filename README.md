# rsScaled

![The same settings window at 100% and at 150%. At 150% one line loses the lower half of its letters and a field covers the end of the label "Printing region".](docs/settings-150.png)

On the left is a window as its author sees it, on a screen set to 100%. On the right is what somebody with a laptop
set to 150% gets.

rsScaled is a command line tool and a GitHub Action. It starts a Windows program at 100% and again at the scales you
name, and lists what no longer fits, with a picture of the same control at both scales. For the window above, which is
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

## At your desk

The [releases](../../releases) have a finished build for 64-bit Windows. Keep its files in one folder. It checks 64-bit
and 32-bit programs.

```
rsscaled --scales 125,150 --pictures out settings.exe
```

Your display settings stay as they are. Only the program under test is told that the scale is different, which the
report calls a fake scale. This does not reach everything:

- The frames and menus of windows keep their 100% size. The inside of a window can be up to 27 px higher than it would
  really be at 150%, so something that just reaches the bottom edge may be missed.
- Other texts that did not grow are listed as not checked.

I compared fake and real scales in 18 programs at 150%. All but one of the texts that grew had the same size in both.
One finding came up only at the fake scale. When the two disagree, believe the real one, which you get in a workflow.

The program and everything it started are closed at the end, so do not run rsScaled on something with unsaved work.
It loads a DLL into the program and changes how a few Windows functions behave there. Virus scanners may dislike that.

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
display scale, and puts everything back at the end. At that size the runner offers 100% to 175%. I have not tried more.

`press` names buttons, tabs or menu items to press one after the other, and the windows are checked again after each
one. The step fails when something is found. The report and the pictures are kept as an artifact. More inputs are
described in [action.yml](action.yml). So far the action has only run inside this repository.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Nothing found |
| 1 | At least one problem |
| 2 | Could not check: the program did not start, ended early, or drew no text that rsScaled can see |

`--json FILE` writes the report for other tools.

## What it cannot see

rsScaled sits inside the program while the program draws, and asks Windows how much room each text needs. That works
for GDI and GDI+, which means plain Win32, MFC, Windows Forms and most programs built on them. It does not work for:

- Text drawn with DirectWrite: WPF, WinUI, Avalonia, Qt, browsers. Only the size of their windows is checked, and the
  result is 2 unless that finds something.
- Programs that are not DPI aware. Windows enlarges them like a picture, so nothing inside moves. Again only the
  window size is checked.
- Programs that ask for administrator rights.
- Text in lists and trees, and the width of text in edit fields. They scroll, so text that is cut there is normal.
- A picture that runs into the text of the same button.
- A single column of pixels at the left or right end of a text. That much is allowed for rounding.
- Windows that need more than pressing a named element to open.

A control that lies on the blank end of a line, or beside the lower part of a "p", hides nothing and is not reported.
For text drawn with GDI+ the places of the letters are not known, so there it is.

## How often it is wrong

I ran it on real programs at the real scale, among them parts of Windows itself, and looked at every picture.

| Scale | Programs | Problems reported | Of these wrong |
| --- | --- | --- | --- |
| 125% | 20 | 1 | 0 |
| 150% | 31 | 5 | 1 |
| 175% | 20 | 20 | 1 |

Most of them were cut letters, labels that lost their second word, and windows taller than the screen. The two wrong
ones led to better rules. After that, 27 other programs gave five reports, and none was wrong. Last I tried 20 programs built for
32 bits. All of them started, 14 drew text that can be checked, and of three reports none was wrong.

## How much it misses

`tests/plant.cpp` breaks the layout of a running program on purpose. While rsScaled looks at the program at 150%, it
makes controls smaller or moves them, by 3 px up to about half of their size. Then it compares the pixels, because a
control can lose some space without losing a letter. This is the last run, with 18 programs, five of them 32-bit:

| What was done | Found |
| --- | --- |
| Control too narrow | 40 of 40 |
| Control too low | 34 of 36 |
| Edit field too low | 1 of 1 |
| Neighbour moved over the text | 24 of 24 |
| Text moved past the edge | 37 of 37 |
| Field or button moved past the edge | 16 of 16 |
| Field or button moved over another | 1 of 1 |

The two misses are buttons whose text touches the frame. In 13 more cases no letter was hidden, and rsScaled reported
none of them. I had used 13 of these programs before and corrected two wrong reports with them. Text that rsScaled
cannot see is not counted here.

I also gave it two programs whose authors had fixed cut text. It found the text in the versions before the fix, and
no longer found it in the fixed ones.

## Building it

You need CMake 3.24 and Visual Studio 2022 or newer.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

The programs are in `build/bin`, together with samples that have planted bugs. `tests/samples.ps1` checks that each of
those bugs is found and that the clean samples stay clean.

MinGW-w64 works too. The part for 32-bit programs is then a second build with the 32-bit compiler and
`-DRSSCALED_BIN` set to the `bin` folder of the first one.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Function hooks come from
[MinHook](https://github.com/TsudaKageyu/minhook) under the BSD 2-Clause license, see [licenses](licenses/MinHook.txt).
