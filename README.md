<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/banner-light.webp"><img width="100%" src="docs/images/art/banner-dark.webp" alt="rsScaled. A window squeezed in the middle by a tape measure."></picture>

![The same settings window at 100% and at 150%. At 150% one line loses the lower half of its letters and a field covers the end of the label "Printing region".](docs/settings-150.png)

On the left is a window as its author sees it, on a screen set to 100%. On the right is what somebody with a laptop
set to 150% gets.

rsScaled is a command line tool and a GitHub Action. It starts a Windows program at 100% and again at the scales you
name, and lists what no longer fits, with a picture of the same control at both scales. In a workflow it can also change
the scale while the program runs. For the window above, which is one of the sample programs in this repository, it says:

```
cut-text "Last check: today at 14:32": 8 of 18 px are cut off at the bottom
  Static id 11 in "Printer settings"
  150-2-cut-text.png
covered-text "Printing region": 30x17 of it is under Edit
  Static id 12 in "Printer settings"
  150-3-covered-text.png
```

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/how-light.webp"><img width="100%" src="docs/images/art/how-dark.webp" alt="Three steps. Your window at 100%. rsScaled starts it again at the scales you name. It lists what no longer fits."></picture>

## What it reports

| Rule | Meaning |
| --- | --- |
| `cut-text` | The letters do not fit in the space the program draws them in, or stick out of the container. For an edit field only the height counts |
| `covered-text` | Another control lies on top of the text |
| `overlap` | Two buttons, fields or lists lie on each other by more than 2 px (at 100%) |
| `outside-container` | A button, field or list sticks out of its container by more than 3 px (at 100%) |
| `window-too-big` | The window is larger than the screen it is on, without the taskbar |
| `kept-size` | Only with `change`, see below: texts still have the size of before the scale changed |

Text that the program shortens with "..." itself is a note, not a problem. So is a window that would fit but opened
partly outside the screen.

Only what is not there at 100% counts as a problem. Text that is cut at 100% too, and a window that is too big even
then, have a list of their own and count with `--strict`. If a text loses more than twice as large a part of itself as at
100%, it is a problem, and the report gives both numbers. What the other rules find at 100% is left out, because controls
often touch on purpose.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## At your desk

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/use-light.webp"><img align="right" width="110" src="docs/images/art/use-dark.webp" alt=""></picture>

The [releases](../../releases) have a finished build for 64-bit Windows, with the SHA-256 of each file in `SHA256SUMS.txt`. Keep
its files in one folder. It checks 64-bit and 32-bit programs. It calls functions that Windows has since Windows 10 version
1703. I ran it on the Windows Server 2025 of GitHub's runners and in Wine. Other versions of Windows, computers with an ARM
processor and desks with more than one monitor are not tried.

```
rsscaled --scales 125,150 --pictures out settings.exe
```

Give the program with its path. With a name alone Windows looks beside `rsscaled.exe` first, then in the current folder, in
its own folders and in `PATH`, and starts the first program of that name. Batch files are refused.

Your display settings stay as they are. Only the program under test is told that the scale is different, which the
report calls a fake scale. This does not reach everything:

- The frames, menus and scroll bars of windows keep the size they have on your display. On a display at 100% the inside of a
  window can be up to 27 px higher than it would really be at 150%, and a scroll bar leaves 9 px more beside it. So something
  that just reaches the edge may be missed. On a display at 150% one of my sample windows was 38 px too wide.
- The text of menus is not checked for that reason.
- A maximized window at a fake 125% is 12 px higher than it would really be. In a program that sets a least size for its window
  it can be too high at every fake scale, by 24 px at 150%.
- A window for which the program names a place but no size can be up to 18 px too high at a fake 150%.
- In a program without visual styles the boxes of check boxes keep their size too. With visual styles they can have another
  size than at the real scale, because Windows has not loaded its pictures for a scale that the display does not have. At a
  fake 125% a box had 13 px instead of 16.
- The old default font of Windows, `DEFAULT_GUI_FONT`, grows at every fake scale. In a program that is per-monitor aware
  Windows leaves it as it is for 100% when the scale of the display changes, as in a workflow.
- Other texts that did not grow are listed as not checked.

I compared fake and real scales in 18 programs at 150%. All but one of the texts that grew had the same size in both.
One finding came up only at the fake scale. In nine 32-bit programs all of the texts that grew had the same size, and one
finding came up only at the real scale. When the two disagree, believe the real one, which you get in a workflow.

The program and everything it started are closed at the end, also when you stop rsScaled with Ctrl+C, so do not run rsScaled
on something with unsaved work. It runs as it does when you start it yourself, with your files and your settings.
It loads a DLL into the program and changes how a few Windows functions behave there. Virus scanners may dislike that.

A program can also break because of the DLL. So rsScaled starts it once more without it, presses the same names, and
compares the windows, their titles and how they look. If a window is there only with the DLL or only without it, or a part
of it looks different, at least four more starts have to show the same before the report says so:

```
warning: the window "Printer error" is there only while rsScaled looks at the program
warning: the control "Toner is new" in the window "Printer settings" looks different while rsScaled looks at the program, see disturbed-1.png
```

The look is always compared without a fake scale, because the program without the DLL cannot be told one. If your display is
not set to 100%, the program starts once more for this. A control that only looks wrong at a fake scale is not noticed.

## Longer texts

A translation needs more room than the English text. With `--longer 40` rsScaled starts the program once more at 100% with
40% more letters in its texts, and says what no longer fits. The letters come from the text itself. This is what it says about a sample that has
room for the English texts and no more:

```
100%, texts 40% longer
  start: 1 window, 6 texts checked, 3 problems
    only with longer texts:
      cut-text "Files are copied when the computer is idle": 11 of 25 px are cut off at the bottom
        Static id 103 in "Backup"
        longer-2-cut-text.png
```

The program gets longer texts when it asks Windows for a dialog or a string from its resources, the place where a translator
changes them. That works for plain Win32 and for MFC. No file is changed. How much to add is your decision. Microsoft [recommends 40%](https://learn.microsoft.com/globalization/methodology/pseudolocalization)
for English and says that one or two words often grow more.

It does not reach texts in the code of a program, texts from files of its own or from a table of messages, and the texts of Windows Forms and other .NET programs, which
keep them elsewhere. The report lists them, and when no text of a window got longer the result is 2. Menus stay as they are, because
Windows makes room for them. Names of files, addresses, lists with `|` and forms of a date are left alone as well. If the program uses
another string for something else than showing it, it may behave differently with longer texts.

How often is this wrong? My own samples have room for longer texts in 22 ways, among them texts measured by the program, a library for each language,
and seven languages other than English, and there was no false alarm in 290 texts. I also tried it on nine programs of others, in Wine and not on Windows. It
reported 21 of 166 texts, and the pictures show that all 21 are cut off. Eleven more programs gave 2, because their texts
do not come from their own resources.

## In a workflow

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/action-light.webp"><img align="right" width="110" src="docs/images/art/action-dark.webp" alt=""></picture>

```yaml
- uses: Revengesuzuki/rsScaled@v3.1.0
  with:
    program: build/Release/settings.exe
    scales: 125,150
    press: |
      Options
      Advanced
```

The job has to run on `windows-latest`, and this step comes after the one that builds your program. The action builds rsScaled, sets the screen to 1920x1080, changes the real
display scale, and puts everything back at the end, also when it is stopped with Ctrl+C. At that size the runner offers 100% to 175%. I have not tried more.

`change: true` looks at something that no start can show: what happens when the scale changes while the program runs. That is what a
program goes through when its window moves from a laptop to a monitor, or the laptop is docked. rsScaled starts it at 100%, changes the
scale of the display, looks, presses the names, changes the scale back and looks once more. What a start at the same scale shows too
is left out, so the report has only what the program forgot:

```
150%, changed while the program runs
  start: 1 window, 7 texts checked, 2 problems
    only after the change:
      cut-text "Save changes": 12 of 106 px are cut off at the left and right
        Button id 15 in "Backup"
      kept-size "Last copy: yesterday at 22:10": 1 of 7 texts in this window still have the size for 100%
        Static id 11 in "Backup"
```

A program that takes the scale only when it starts is enlarged by Windows then. There is nothing to find in its windows, and the result is 2
with the reason. This part is not compared with a start without rsScaled. On the command line this is `--change`, and it needs `--mode real`.

`press` names buttons, tabs or menu items to press one after the other, and the windows are checked again after each
one. When a label and a button have the same name, the button is pressed. The step fails when something is found or could not be
checked. The report and the pictures are kept as an artifact. When a workflow uses the action more than once, each use needs
another name for it, which is the input `report`. `longer: 40` tries longer texts too. More inputs are
described in [action.yml](action.yml). It also runs in a repository of its own,
[rsScaled-example](https://github.com/Revengesuzuki/rsScaled-example), on a program that is good and on one with a planted bug.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Nothing found |
| 1 | At least one problem |
| 2 | Could not check: the program did not start or ended early, a window has no text that rsScaled can see, there is no element with a name given to `press`, the program opens other windows or looks different without rsScaled, or an option is wrong |

`--json FILE` writes the report for other tools. A file of that name is replaced only when it is empty or an earlier report of
rsScaled, otherwise nothing is started and the result is 2. The same goes for the files of `--keep`, with a note in the
report. `--pictures` replaces PNG pictures with the same names, like `150-1-cut-text.png`, so give it a folder of its own. Other files
and symbolic links stay as they are. It saves at most 500 pictures for each scale.

## What it cannot see

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/limits-light.webp"><img align="right" width="110" src="docs/images/art/limits-dark.webp" alt=""></picture>

rsScaled sits inside the program while the program draws, and asks Windows how much room each text needs. That works
for GDI and GDI+, which means plain Win32, MFC, Windows Forms and most programs built on them. It does not work for:

- Text drawn with DirectWrite: WinUI, Avalonia, Qt, browsers. Only the size of their windows is checked, and only at the
  real scale. The report says that text that is cut off was not checked, and the result is 2 unless the size is a problem. The same
  goes for a browser or another thing of this kind that is only a part of a window. WPF is different, see below.
- Programs that are not DPI aware. Windows enlarges them like a picture, so nothing inside moves. Again only the
  window size is checked.
- Programs that ask for administrator rights.
- The main window of a program that first shows a picture or a message for longer than 1.5 seconds. Then only that is checked. For
  a picture that goes away by itself, give a larger `--settle`.
- Programs that start themselves a second time and end. The report only says that they ended, with and without rsScaled.
- Text for which Windows says that a line is 0 units high. That happens when a program turns its text by a quarter, or counts in
  units larger than a letter.
- Text drawn by a copy of GDI+ that the program loads from its own folder.
- That a text is gone from a picture that the program keeps in memory and copies to its window. Until the program writes
  something else into that picture, the report may still count the old text.
- Text in lists and trees, and the width of text in edit fields. They scroll, so text that is cut there is normal.
- A picture that runs into the text of the same button.
- Text drawn with GDI+ in a window that runs from right to left. It is checked, but I have not tested whether its place is right.
- Text that a window or a group box writes itself, when one of its own controls lies on it at 100% too, or when the
  window scrolls at 100% too. Many programs do that on purpose.
- Text that is scrolled out of a panel. The report lists it as not checked.
- Buttons on which the program draws a picture itself. Their caption is only a name for screen readers, but rsScaled
  cannot know that, so the report lists it as not checked. The same goes for a label that is used as a drawing area.
- A single column of pixels at the left or right end of a text. That much is allowed for rounding. In text drawn with GDI+
  it can also miss one or two rows at the bottom.
- The line under a letter that marks a shortcut key. It may be cut off while the letter is whole.
- Windows that need more than pressing a named element to open.
- A change of the scale at your desk. `--change` needs a display that may be changed, so it works only on a runner of GitHub. It changes
  the scale of one display. A window that moves between two displays gets the same message from Windows, but I have not tried that.
- Windows that have more than 50 million pixels together, about six screens of 3840x2160. The rules look at all of them, but the
  windows at the back get no picture and are not compared with a start without rsScaled. The same goes for windows that are left
  after 30 seconds of taking pictures.
- More than 20 controls that lie on the same one. The report lists the first 20. A program with more than 20,000 windows or texts is
  not checked.
- A control that breaks because of rsScaled without a message, if it is smaller than about 16 pixels, if it moves all the
  time, or if the window has another size on every start. Only the picture shows that.

### WPF

WPF draws its texts itself too, but it tells screen readers how large they are, and rsScaled asks for the same. It finds texts that are cut off by their
button or by the edge of the window, and texts that lie under something else. This works only at the real scale, so on a runner. At your desk the
result stays 2. It does not see:

- What is in lists, trees, tables and boxes with a choice.
- A text that is wider than its cell in a grid, as long as it does not reach the next one.
- A text that has too little height of its own.
- Text that a program draws without a control for it, as in a chart.
- What comes after the first 5,000 elements of a window. The report says so then, and the result is 2.

With `--change` only programs that follow the scale of each display are checked, as elsewhere. Most WPF programs take it only when they start. WPF that is
a part of a window of Windows Forms or Win32 is looked at too.

How often this is wrong I know only from my own samples: 18 ways to lay out a window, some of them with a newer .NET and with `--change` too, and no false alarm. I have
not tried it on programs of others.

### Not reported

A control that lies on the blank end of a line, or beside the lower part of a "p", hides nothing and is not reported.
Where rsScaled cannot tell the places of the letters it still is: in bitmap fonts, in scripts that join their letters, and in a
window that runs from right to left when the text begins with a number or ends with a sign.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## How often it is wrong

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/measured-light.webp"><img align="right" width="110" src="docs/images/art/measured-dark.webp" alt=""></picture>

I ran it on real programs at the real scale, among them parts of Windows itself, and looked at every picture.

| Programs | Scales | Problems reported | Of these wrong |
| --- | --- | --- | --- |
| 31, while the rules were made | 125%, 150%, 175% | 26 | 2 |
| 27 others | 150%, 175% | 5 | 0 |
| 14 built for 32 bits | 150%, 175% | 3 | 0 |
| 28 chosen by a rule | 150%, 175% | 23 | 2 |
| 35 chosen by a rule from another list | 150%, 175% | 85 | 67 |
| 35 others from that list, by the same rule | 150%, 175% | 24 | 3 |
| 35 from a third list, by a similar rule | 150%, 175% | 81 | 4 |
| 13, the rest of that list | 150%, 175% | 6 | 2 |
| 23 with an installer, by a similar rule | 150%, 175% | 33 | 0 |
| 35 for Chinese or Japanese users, by a similar rule | 150%, 175% | 13 | 0 |
| 30 made with Delphi or Lazarus, by a similar rule | 150%, 175% | 34 | 0 |

For the last eight rows I wrote down how to choose the programs and what counts as wrong before I ran any of them, see
[PLAN.md](PLAN.md). In these samples 15, 20, 21, 23, 8, 21, 23 and 26 programs draw text that rsScaled can check. Most of
the others opened no window, are not DPI aware, or draw in a way it does not see.

A program for Chinese or Japanese users brings its own font, and version 0.7.5 broke it: some of its controls showed an
error instead of their text. Version 0.7.6 leaves the font alone, and the same program shows all of its texts. Version
0.8.0 would have said that something is wrong. It gave no such warning for the 27 programs in the last row that opened a
window. In one of these it missed a label under a field, which version 0.8.1 reports.

Since version 0.9.0 rsScaled also warns when a program only looks different without it. The first way I tried this gave
wrong warnings in three of 47 programs, for a moving progress bar, a moving picture and a window that was not painted yet.
The way it works now gave none in those three, and none in 32 programs from the fifth and sixth of these samples. The
same 32 ran twice with version 0.9.1 at a fake scale, once on a display set to 150%, and none got a warning.

The 67 wrong reports come from three programs. In one, version 0.5.0 took 28 labels for covered, because it did not know
a window style that turns the order of painting around. In another it reported a progress text again for every number
that text had shown, 36 times. The two rows below it show what came of the corrections in programs that had no part in
them.

The three wrong reports in the first of these come from two programs. One was a label reported twice, for the text it
showed and for the one before. The other program opened with a window as small as Windows allows at the higher scales,
where its search field does not fit.

The four in the row for the third list come from the status bars of two programs, which write spaces into their empty
parts. Version 0.7.1 said that these spaces were cut off. The two in the row below are one check mark at two scales. It is
drawn as a letter with GDI+, and version 0.7.3 only guessed how far down it reaches.

Version 0.7.4 no longer gives the wrong reports in this table, with two exceptions: that search field, and a text that its
program draws below the edge of the window.

These runs were at the real scale. On 27 December 2026 I ran 114 programs from the last eight rows again, at a fake 150%.
Version 0.9.7 reported 47 problems in them. One of these was wrong, and version 0.9.8 no longer reports it. 22 of the
programs also ran at the real scale. They have 30 of the problems, and 27 came up there too. 16 others came up only there,
so a fake scale finds less.

## How much it misses

`tests/plant.cpp` breaks the layout of a running program on purpose. While rsScaled looks at the program at 150%, it
makes controls smaller or moves them, by 3 px up to about half of their size. Then it compares the pixels, because a
control can lose some space without losing a letter. These are the last nine runs, with 87 programs. For 66 of them it
was the first time.

| What was done | Found |
| --- | --- |
| Control too narrow | 75 of 80 |
| Control too low | 83 of 84 |
| Edit field too low | 3 of 3 |
| Neighbour moved over the text | 54 of 54 |
| Text moved past the edge | 108 of 108 |
| Field or button moved past the edge | 86 of 87 |
| Field or button moved over another | 27 of 27 |

Of the seven it missed, one is a button whose text ran into its own icon. In another button only the icon lost pixels. A
third text was shortened with "..." by its program, which is a note and not a problem, and the fourth was replaced by a
shorter one while I looked. The fifth was a link that went to a second line, below the end of its control. Version 0.7.2
reports it. The sixth was a control without a text, a line at the edge of the window. The last was a field in a rebar, a bar
that may hide a part of what is in it, so rsScaled does not judge that. Four of the others were found only after a rule
had been corrected because of them.

In 54 more cases the damage hid no letter. rsScaled reported three of these texts, and all had been cut off before the
damage. What the report lists as not checked is not counted here, 20 cases in these runs.

I also gave it two programs whose authors had fixed cut text. It found the text in the versions before the fix, and
no longer found it in the fixed ones.

What changed in each version is in [CHANGELOG.md](CHANGELOG.md).

## Building it

You need Visual Studio 2026 and CMake 4.2 or newer. I have not tried older versions of Visual Studio.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

The programs are in `build/bin`, together with samples that have planted bugs. `tests/samples.ps1` checks that each of
those bugs is found and that the clean samples stay clean.

MinGW-w64 works too, I use it with CMake 3.28. The part for 32-bit programs is then a second build with the 32-bit
compiler and `-DRSSCALED_BIN` set to the `bin` folder of the first one.

## License

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/license-light.webp"><img align="right" width="110" src="docs/images/art/license-dark.webp" alt=""></picture>

GPL-3.0-or-later, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Function hooks come from
[MinHook](https://github.com/TsudaKageyu/minhook) under the BSD 2-Clause license, see [licenses](licenses/MinHook.txt).
