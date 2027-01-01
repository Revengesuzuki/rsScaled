# rsScaled plan

Working document, last changed 31 December 2026. Deadline 7 January 2027. It was 25 January before.

## What it does

Starts a Windows program at several display scales, reads its controls, and reports text that is cut, controls that overlap, and windows that do not fit the screen. Each finding comes with the measured numbers and a picture. A command line tool and a GitHub Action, C++20 and CMake.

## What the experiment showed

Everything below ran on `windows-latest` unless it says otherwise. The code was in `experiment/`, see the history.

| Question | Result |
| --- | --- |
| Can the runner change its real scale? | Yes. Desktop is interactive, 1024x768 by default, 1920x1080 works, 150% applied. Windows offers at most 175% at that size. |
| Does the real scale reach every program? | Per-monitor and system-aware programs started after the change both get 144. A program that was already running keeps its old system DPI. DPI-unaware programs are stretched by Windows. |
| Does it find cut text that is there only at a higher scale? | Yes. Two public bugs from two Windows Forms projects: found at a real 150% in the version before the fix, not there at 100%, and gone in the fixed version. Checked against the pixels. |
| Can one process be told a different scale? | Yes, with hooks on the DPI functions. No setting changes. |
| Plain Win32 dialog, fake 150% against real 150% | 62 of 62 control sizes within 2 px, 52 of 52 text sizes identical |
| Two Avalonia windows, same comparison | 183 of 220 and 28 of 56 element sizes within 2 px. One of them ran off the screen only in the fake run, which is a false alarm. |
| One WPF program with the hooks | Crashed at start. It ran at the real scale. |
| UI Automation after the hooks | Answered in every program that started |
| Title bar buttons and the system menu icon | Keep the real scale in a fake run |

Results from Wine are useful for quick checks only. One set of cut-text findings there did not appear on Windows.

Cut text is found by watching the program draw it. The probe hooks `DrawText`, `TextOut`, `ExtTextOut` and the GDI+
`DrawString`, asks how much room the same call needs, and compares that with the room it was given. Reading the font
from outside does not work for Windows Forms: `WM_GETFONT` gives nothing for controls that paint themselves.

Known gaps:

- DirectWrite (WPF, Avalonia, WinUI, Qt) is not seen, see decision 11.
- A see-through control repaints its parent's text. That text is skipped, otherwise it is a false alarm.
- The letters of GDI+ text are known to one or two pixels only, see decision 35.

## Decisions

1. Two ways to scale. `real` changes the display scale and is allowed only on a CI runner. `fake` uses the hooks, needs no setting, and is what a developer runs at home. Reports say which one was used.
2. A fake run is trusted only for text that grew with the scale, and not at all for toolkits where it did not match. Elsewhere the result is "not checked", never "passed".
3. Compare with 100%. A problem that is also there at 100% is listed separately and does not fail the run by default.
4. Exit codes: 0 nothing found, 1 problem found, 2 could not check.
5. The rules, the reports and the snapshot format know nothing about Windows. They are tested on Linux, which saves
   Windows minutes, and `--keep` with `tests/replay.cpp` judges earlier measurements again after a rule has changed.
6. A window that is larger than the work area is a problem. A window that would fit but opens partly outside is a note.
7. DPI-unaware programs are stretched by Windows, so their text is not checked. Only the window size against the screen is.
8. Cut text comes from the draw calls, in both modes. Toolkits that do not draw with GDI are "not checked" for cut text until there is a tested way. Window size is checked for all of them.
9. A run can press named elements first (a button, then a tab), through UI Automation, because the first window is often not the interesting one.
10. MinHook (BSD-2-Clause) for the hooks, fetched by CMake at a fixed commit, with its license in `licenses/`.

11. No DirectWrite. Direct2D has a `DrawText` call with a text and a rectangle, but the toolkits that matter do not use
    it. They do their own line breaking and hand over glyph numbers with positions, so there is no rectangle to compare
    with. A hook would serve only the few programs that call Direct2D themselves.
12. What covers what follows the paint order. Windows paints the topmost sibling first, and a lower one paints over it
    unless it has `WS_CLIPSIBLINGS`. The pixels of the planted bugs agree with this.
13. One lost column of pixels is allowed, one lost row is not. In 368 saved pairs of snapshots the strict rule for rows
    gives six more reports, each of one row. For columns it gave eight more reports that are only rounding.
14. Frames and menus keep their 100% size in a fake run. Windows draws and measures them in the kernel with the scale of
    the display, and no function that could be hooked is asked. Measured at 150%: the title bar is 14 px lower than it
    would be, the menu bar 10 px, the lower frame 3 px. Making the inside of the window smaller by hand would be right
    for windows with a fixed outer size and wrong for dialogs, which Windows sizes from the inside. Text of menus is no
    longer listed as not checked, because Windows makes room for it.
15. A picture that runs into the text of its button is not found. The call that draws the picture gives a rectangle, but
    not which part of it is see-through, and many programs put text on a picture on purpose.
16. Covered text is judged letter by letter. The probe writes down a box for each letter, from the width that Windows
    gives for the text up to it and the outline of the letter. Where that is not certain (scripts that join letters or
    run from right to left, East Asian text, bitmap fonts, tabs, a width that does not add up) it is a box for the line,
    and for GDI+ the whole text. Two rows and two columns have to be hidden, and thin letters count together.
17. 32-bit programs get their own probe and a small program that loads it, because only a 32-bit program knows where
    `LoadLibraryW` is in another one. `rsscaled.exe` stays 64-bit. CMake builds this part as a second project, on its
    own with Visual Studio and by hand with MinGW.
18. Two controls overlap when more than two pixels at 100% lie on each other, and the limit grows with the scale: three
    pixels at 125% and 150%, four at 175%. With a fixed limit, buttons that touch by two pixels at 100% were a new
    problem at 150%.
19. The margins of `DrawTextEx` are blank, and Windows Forms asks for them with most texts. They are measured and left
    out. Before this, 136 of 228 texts in five programs had no letter boxes. Now it is 51, and 49 of those are in one
    program without Windows Forms.
20. No letter boxes for GDI+. The new sample had 16 programs that load it and no wrong report that the boxes would have
    prevented.
21. The line under a shortcut letter is not checked. Windows hides it until somebody presses Alt, and the letter is
    whole without it.
22. `WS_EX_COMPOSITED` on a window or one of its parents turns decision 12 around: the topmost sibling is painted last.
    So something above always covers, and something below never does.
23. A text counts until its window paints that place again. The probe asks for the region before `BeginPaint`, and at
    `EndPaint` it forgets what was drawn there earlier. The old controls of Windows paint without the function that is
    hooked, so a text also goes when another one is drawn over it in the same rectangle.
24. A list that sticks out by its own scroll bar and by nothing else was put there on purpose, by programs that draw
    another scroll bar beside it.
25. A panel with only a vertical scroll bar cannot show what is too wide for it.
26. The labels and buttons in the old look belong to `user32`, and they do not call the exported `DrawText`. A run with
    the debugger showed the way: a label calls `DrawStateW`, which calls back, and the callback calls an inner function
    that all exported `DrawText` functions share. The probe finds this function in the code of `DrawTextExW`, which
    does nothing but call it, and hooks it only if `DrawTextW` calls the same one. A button with one line gives its text
    to `DrawStateW`. That one is exported, so an ordinary hook is enough. On a Windows where the inner function is not
    found, such labels are listed as not checked, as before.
27. A label that is scrolled out of its panel is not painted at all. The report has its own line for these, because
    "nobody saw them being drawn" sounded like a gap in the tool.
28. What sticks out of a container is never in the region that Windows asks to paint. So decision 23 looks only at the
    part of a text that lies inside all containers. Before, a label that was too long for its window kept its old texts.

29. A caption that was seen at 100% and has no visible part at the higher scale is a problem, although nobody saw it being
    drawn. It is `cut-text` when a container cuts all of it off, and `covered-text` when one control hides all of it. If a
    container on the way scrolls, or kept its 100% size in a fake run, nothing is reported.
30. Text in a bitmap belongs to no window until the bitmap is copied to one. So the probe keeps it with the bitmap and hooks
    `BitBlt`. A copy takes the place of all texts that were in that part of the window. The first text after a copy
    begins a new picture, and what was in the bitmap before is forgotten. A program that redraws only a part of its
    bitmap can lose texts this way. I prefer that to reports about texts that are gone. Copies that change the size are
    left out. During `WM_PAINT` everything is as before.
31. The caption of a static control with `SS_ICON` or `SS_BITMAP`, and of a button with `BS_ICON` or `BS_BITMAP`, is not
    counted as a text.
32. A text of nothing but spaces has no letter that could be lost. It is neither judged nor counted.
33. A text that the program draws completely outside its own control is out of sight on purpose, unless the same text was in
    sight at 100% in the same control. Then it is `cut-text`. Not in a control that scrolls, and not when the text is there a
    second time in sight.
34. A window paints before the controls in it, so they cover what it writes itself. That is reported only when the same
    text was free at 100%, and not in a window that scrolls, also when its scroll bar is a control of its own. A control
    that draws the same text once more is see-through and covers nothing. A button in Windows Forms does this too, for
    its round corners, and then paints its face over it. So a push button covers, all but one pixel at its edges.
    Windows Forms gives check boxes and buttons the same style, and I tell them apart by the text, which only a button
    has in the middle. A see-through button would be reported wrongly. No program so far has one on such a text.
35. GDI+ gives the outlines of a text as a path. The probe asks for the path with the layout of the call and takes a box
    around each closed line of it. This replaces the guess from the line height, and the letter boxes that decision 20
    left out. The drawn letters are fitted to the pixels and the outlines are not, so a pixel that the outline only partly
    fills does not count. One lost row can be missed because of that, sometimes two. Compared with the pixels of 204 drawn
    texts in five fonts, the edge was one row too low in 8 and never more. With `StringFormatFlagsLineLimit` the
    height of the lines still counts, because GDI+ leaves out a line that does not fit.
36. With `DT_EDITCONTROL` Windows draws a second or later line only when its whole height fits, also when just the blank
    part under the letters is missing. Measured with three fonts, five sets of flags, and Latin and Chinese text. Windows
    Forms sets this flag for labels and buttons. So the line height counts there, not the letters.
37. `DrawText` breaks Chinese and Japanese text between any two characters, and with `DT_EDITCONTROL` a long word too. The
    probe asks for the height of longer and shorter parts of the text until it has the first letter of each line.
38. A text that is cut off at 100% too is a problem when the part it loses is more than twice as large, and larger by more
    than a scale of 200% and two pixels explain. A row of pixels that is missing at 100% is easy to overlook, and a
    text that is cut in half at 150% is not. This is only for `cut-text`. The other rules also find what is meant to be so.
39. The probe asks GDI+ for the family of a font and does not delete it afterwards. The family belongs to the font. With a
    font from a `PrivateFontCollection`, each deletion brings its end nearer, and then every call with it fails.
40. Decision 29 has one exception less: a container that can scroll matters only when it cuts off a part of the caption.
    Every tab control counts as one that can scroll, so a covered label on a tab page was only listed as not checked.
41. The program is started once more without the probe, takes the same steps, and has to open the same windows. They are
    compared by class and title, without the numbers in the title. The comparison is made where the program without the
    probe sees the same scale: at the last scale of a real run, and at 100% in a fake one. A difference counts only when a
    second and a third pair of starts have it too, with two and three times as long for the windows to settle. It makes the
    result 2, and a problem still makes it 1.
42. Decision 34 leaves out windows that scroll, because a text under a control may come out when somebody scrolls. That is
    not so for a window that had no scroll bars at 100% and got them because it no longer fits the screen. It moves its
    texts and its controls together. For such a window only the rule for text under its own controls is applied.
43. In the same starts the pictures of the windows are compared, pixel by pixel and without the frame. Each window is
    photographed four times with uneven pauses, and up to three times more until two in a row are the same. Pixels that
    were not the same in all of these pictures are left out. A pixel is different when it is the same in all starts with
    the probe, the same in all without it, and not the same in both. A quarter of the pixels in squares of 8x8 has to be
    different, in more than one column of squares, because a cursor is a narrow line. Windows of another size are not
    compared. A window that is in front looks different from one that is not, so only starts that agree in this are
    compared, and the program starts again when none do. For a warning three of each kind have to agree, in at most five
    pairs. In a fake run this needs a display at 100%, because the program without the probe sees the real scale.
    Decision 44 is about other displays.
44. In a fake run on a display that is not at 100%, the program gets one more start in each pair, with the probe and without
    a fake scale. Its pictures are compared with those of the start without the probe. The windows and their titles are
    still compared with the start at a fake 100%, because the fake scale can break a program too.
45. Where the probe has a box for every letter or line, the text needs no more room than all of the boxes together. Before,
    the lowest letter of the whole text counted for the last line, and spaces at the start counted as text. When the probe
    did not find the start of every line, the old size stays.

## Schedule

| Until | Work | State |
| --- | --- | --- |
| 28 December | Find cut text on real Windows with public before/after versions | Done on 25 December |
| 3 January | CMake project, `real` mode, Win32 and Windows Forms rules, text and JSON report, planted and clean samples | Done on 25 December |
| 10 January | `fake` mode for Win32, pictures, GitHub Action, exit codes | Done on 25 December. The action gives 1 on the planted sample and 0 on the clean one. |
| 20 January | Text behind a neighbour, `ExtTextOut` and GDI+ text, "outside its parent", at least 20 real programs | Done on 25 December. Field test at 125%, 150% and 175%. |
| 20 January | Miss rate with planted bugs, common control fonts in a fake run, edit fields | Done on 25 December |
| 20 January | Wrong reports in programs that were not used before, the bugs that were missed | Done on 25 December |
| 20 January | Letter boxes for covered text, 32-bit programs, a shorter README | Done on 25 December |
| 20 January | Wrong reports in a sample chosen by a rule, the last two misses, a CHANGELOG | Done on 25 December |
| 20 January | A sample from another list, the damage of the sixth run repeated | Done on 26 December |
| 20 January | The labels of the old controls, a sample for version 0.7.0 | Done on 26 December |
| 20 January | The captions that nobody saw being drawn | Done on 26 December |
| 20 January | A sample for version 0.7.1 from a list of Scoop buckets | Done on 26 December |
| 20 January | Text of a window under its own controls | Done on 26 December |
| 20 January | The rest of the list as a sample for version 0.7.3, the letters of GDI+ text | Done on 26 December |
| 20 January | A sample of programs with an installer for version 0.7.4, texts that get worse | Done on 26 December |
| 20 January | A sample of Chinese and Japanese programs for version 0.7.5, fonts that a program brings along | Done on 26 December |
| 20 January | A warning when the probe breaks a program, a sample of Delphi and Lazarus programs for version 0.8.0 | Done on 26 December |
| 20 January | A warning when a control breaks without a message | Done on 26 December |
| 20 January | The same on a display that is not at 100%, a shorter test on Windows | Done on 26 December |
| 20 January | Read all of the code, change it on purpose, tests for what nobody noticed | Done on 26 December |
| 20 January | Tests for the two parts of the probe, a shorter test on Windows | Done on 27 December |
| 20 January | Sizes of all common controls at a fake scale, 32-bit programs, the default font of Windows Forms | Done on 27 December |
| 20 January | Read all of the code once more, tests for what starts the program | Done on 31 December |
| 20 January | 12 more programs, corrections to the report about programs that end | Done on 31 December, only in Wine |
| 7 January | The test on Windows for version 0.9.8, the first round of the last review | Done on 31 December |
| 7 January | The second round of the last review, the package on another machine | Done on 31 December, with findings |
| 7 January | What is ready by then, see Versions | |

## What the field test showed

At the real scale on `windows-latest`, every finding looked at. 150%, 31 programs with text that can be checked:

- 5 findings in 4 programs, 4 of them real. The wrong one was a separator line behind a caption. Fixed, and checked
  again on the saved snapshots with `tests/replay.cpp`.
- 125% and 175%, 20 of these programs: 1 and 20 findings. One was wrong, a colon whose empty right side did not fit.
  The space beside the first and last letter no longer counts.
- 7 more programs are not DPI aware, 3 draw nothing that can be seen, 1 is 32-bit, 2 ended by themselves because they
  hand over to another process.
- "Outside its parent, 8 px", which looked like a false alarm in the experiment, is a real bug: the bottom of that label
  is cut off by its panel in the fixed version as well. It is now reported as `cut-text`.
- Cut text is judged by the letters, not by the line box. The line box gave two wrong findings in one program.
- One program crashed because the probe was loaded from a second thread before the first one ran. The first thread
  loads it now.

The program with the colon ran again at 175% with the corrected rule: the wrong finding is gone, the three real ones are
still there.

Fake against real, 18 programs at 150%: of the texts that grew in the fake run all but one have the size of the real run.
Menus do not grow. Such text is left out and listed as not checked. The common controls read their fonts before the probe
is there, so a toolbar, status bar, list or tree gets the scaled font right after it was created. In the sample all
texts then have the size of the real run, and the status bar is 33 px high instead of 36. Version 0.9.4 corrects
the status bar.
One Windows Forms program on .NET Framework crashed in the fake run only. `SystemParametersInfoForDpi` refuses the
font structure from before Windows Vista, which System.Drawing still uses, and the hook passed that refusal on. Fixed,
and the Forms sample has a status bar now, which takes the same path.

## What the planted bugs showed

`tests/plant.cpp` damages a running program, `tests/score.cpp` compares the pixels with the findings. The numbers of the
last run are in the README. The set that the rules were improved with, 20 runs on 16 programs, went from 261 found to
289 of 293. The first two runs led to these changes, the third one had other seeds:

- Text under a lower sibling was missed, and text above one was reported although it could be read (decision 12).
- Edit fields draw glyph numbers, so nothing was known about them. The probe now asks for the font and the first line.
- A line that lost its lower part was only a note when the call allowed "...".

The third run also led to one change, so its number for this rule is not independent: a control that sticks out was
reported from a quarter of its size, now from 3 px at 100%. 272 saved pairs give no further report with this.

Of the twelve bugs that the third run missed, seven had lost one row of pixels and one had lost two columns. These eight
are found now (decision 13). A fourth run with programs that had never been damaged before found 118 of 120. It also gave two wrong
reports, for a control on the blank end of a text with several lines. The probe now writes down a box for each line, and both are
gone. One of the same kind was left from an earlier run: the control touched the lowest 3 px of a line, where only some
letters reach. The samples have this case now, once harmless and once with a hidden "p". In Wine version 0.3.0 reports
both. Version 0.4.0 reports only the second one, there and on Windows (decision 16).

A fifth run repeated 15 of the 16 cases of the fourth with the same seeds and added nine 32-bit programs. The 64-bit
ones gave 103 of 105, with the same two misses, the 32-bit ones 50 of 50, and there was no wrong report in 13 harmless
cases. 648 older pairs of snapshots give the same reports with the new rule.

The two misses were none. Pixel by pixel, one button had lost nothing: the tool had counted the line and the arrow of a
split button as text. The other had lost only the line under its shortcut letter. `plant.cpp` now leaves split buttons
alone and has the program hide the lines and the dotted frame before it looks. With the same seeds nothing is missed.

A sixth run damaged ten programs of the new sample, see below: 41 of 42 found, no wrong report in 27 harmless cases. One
of the ten had nothing that could be damaged. The one miss was no loss either. It was a check box that looks like a
button, whose frame counted as text.

On 26 December the sixth run was repeated with the corrected `plant.cpp` and the same seeds: 42 of 42 found. The 27
harmless cases were not what they seemed. In 18 the program had put its control back at once, most of them in one
Windows Forms program that lays itself out again, so nothing was damaged. `plant.cpp` now compares the places before and
after, and `score.cpp` calls such a case "put back". Nine harmless cases are left. In the fifth run one of the 13 was of
this kind.

A seventh run damaged the ten programs of the third sample, see below. Two of them had nothing that could be damaged. In
the other eight 37 of 40 were found and there was no wrong report in two harmless cases. The three misses:

- A field and a check box that stuck out at the side of a panel with a vertical scroll bar. Every panel that scrolls was
  left out, in both directions (decision 25). With the new rule both are found, in the saved snapshots and in another run.
- A button that lost 21 px of its width. Its text moved over its own icon (decision 15).

Eleven more were labels in a program that draws them in a way the probe does not see. The report had listed them as not
checked, so `score.cpp` no longer counts them.

## What the other programs showed

45 programs that were not used before, at 150% and 175%, version 0.2.0. 27 of them draw text that can be checked, 862
texts in all states and both scales together. Five reports, looked at one by one, none wrong. The rules that came later
give the same five. Of the others, 5 are not DPI aware, 3 draw nothing that can be seen, 1 is 32-bit, and 9 did not start
or ended by themselves.

## Who needs 32 bits

On 25 December I took 600 packages at random from a public list of Windows programs, those with a start menu entry and
a download on GitHub, and read the header of the main program. 429 could be read. 55 of them run as 32-bit programs on a
64-bit Windows, 10 of these are .NET programs that ask for it. Most of the 429 do not draw with GDI. Of those that do,
sorted by the libraries they use, 20 of about 74 have no 64-bit version. That is more than a quarter of the programs
that rsScaled is for, so version 0.4.0 checks them.

20 of 20 programs started with the 32-bit probe at the real scale, eleven of them also at 175%. 14 drew text that can
be checked, 5 are not DPI aware, 1 drew almost nothing that can be seen. The runs without planted bugs
gave three reports, all real. The samples are built for both, and all eight give the expected result at the real and the fake
scale. Nine other 32-bit programs were tried at the fake scale on 27 December, see below.

## New sample: the rule

Written on 25 December 2026 before any of these programs was run.

1. The list and the random order are those of "Who needs 32 bits". The sample starts at package 601, so none of its
   programs has been used to choose or correct a rule. A program that rsScaled has seen in any earlier run is left out.
2. The main program is only read at this point. It has to be a program with windows, it must not ask for administrator
   rights, and it, its manifest or its `.config` file has to say that it is DPI aware. Downloads over 150 MB are left out.
3. Group "GDI+": it imports `gdiplus.dll`, or it is a .NET program that names Windows Forms and not WPF. The first 20.
   Group "GDI": it imports `gdi32.dll` and `comctl32.dll`, MFC or wxWidgets, and not `gdiplus.dll`. The first 12.
   A program that comes with Qt, GTK, Chromium, Electron, Flutter, WebView, Avalonia or WinUI is left out of both.
4. Each runs at the real scale at 100%, 150% and 175%. The first window is checked, and it is checked again after
   pressing the first of "Settings", "Options", "Preferences", "About" that is a text in the program.
5. Every problem is looked at in its picture, also the ones that are there at 100% too. A report is wrong when no part
   of a letter is missing or hidden, the two controls do not lie on each other, or the window fits. If the picture does
   not settle it, it counts as wrong.
6. A program that does not start or draws nothing that can be checked is counted, and nothing takes its place.
7. The first ten programs in this order with five texts or more are then damaged by `tests/plant.cpp` at 150%, with the
   seeds 401 to 410.

### The result

The list ended after 17 programs of the group "GDI+", so that group is smaller than planned. One of them was another
edition of a program from an earlier run and was left out. That leaves 28 programs, 16 with GDI+ and 12 without.

- 15 drew text that can be checked, 5 opened no window, 3 are not DPI aware, 5 drew nothing that can be seen.
- Only three of them had an element with the name to press. The others were checked without it.
- 19 reports were not there at 100%, 4 were. Two of the 19 are wrong, a single pair of buttons at 150% and at 175%.
  They lie on each other by two pixels at 100% too, so "not there at 100%" was false (decision 18). The core test shows
  it. Of 809 saved pairs of snapshots only these two reports change, and the damaged programs give the same score.
- The other 21 are real. The smallest are status bars in which a "p" loses the last row of its tail.
- While looking for the letters of Windows Forms text, a second mistake came up that no program of the sample shows:
  the margins of a text counted as letters. The samples have this case now, and in Wine version 0.4.0
  reports it wrongly (decision 19).

## Third sample: the rule

Written on 25 December 2026 before any of these programs was run.

1. The list is winget's, [microsoft/winget-pkgs](https://github.com/microsoft/winget-pkgs) at commit 98fdc5fa, 17,663
   packages, highest version only. A package is used if it has an x64 or x86 download on GitHub that is a program, a
   zip with a program that needs no setup, or an Inno Setup installer. Its repository must not be in the list of the
   earlier samples (Scoop, Extras) or in any earlier run, and counts once. That leaves 4,557. They are sorted by name
   and shuffled by Python's `random` with the seed 20261227.
2. Nothing is run at this point. Downloads over 150 MB and installers that innoextract cannot open are left out. The
   main program is the one that the package names, or the one whose name is closest to the name of the package. It has
   to be a program with windows, must not ask for administrator rights, and it, its manifest or its `.config` file has
   to say that it is DPI aware.
3. Group "GDI+": it imports `gdiplus.dll`, or it is a .NET program that names Windows Forms and not WPF. The first 20.
   Group "GDI": it imports `gdi32.dll` and `comctl32.dll`, MFC or wxWidgets, and not `gdiplus.dll`. The first 15.
   A program with Qt, GTK, Chromium, Electron, Flutter, WebView, Avalonia or WinUI is left out of both, and so is one
   that imports OpenGL, Direct3D or SDL.
4. A program from an installer is installed without questions, the others run from their folder.
5. The rest is as in "New sample: the rule", points 4 to 6: real scale at 100%, 150% and 175%, the first window, and
   again after pressing the first of "Settings", "Options", "Preferences", "About" that is a text in the program. Every
   problem is looked at in its picture, and what the picture does not settle counts as wrong.
6. The first ten programs in this order with five texts or more are then damaged by `tests/plant.cpp` at 150%, with
   the seeds 501 to 510.

### The result

1,850 packages were read until both groups were full: 1,022 had no program with windows, 360 were installers that
innoextract cannot open, 73 were too big and 52 could not be downloaded. 35 programs, 12 of them 32-bit.

- 20 drew text that can be checked, 13 opened no window, one showed a window without text that can be seen, and one ended
  by itself. Only two had an element with the name to press.
- 85 reports, 84 of them not there at 100%. 67 are wrong, all in three programs:
  - 28 labels lie on an empty background control in a composited window (decision 22).
  - A progress text came up 36 times, and by the time of the picture it was gone. The rule above calls that wrong. A
    later run caught the same text in the picture, and it does lose the last row of its "g" (decision 23).
  - Another text of that program is drawn below the lower edge of its window, at 100% too. The picture cannot show it,
    so it counts as wrong. It is still reported.
  - The scroll bar of a tree was hidden on purpose (decision 24).
  - A label was scrolled out of its panel, and a button below the panel counted as covering it.
- The other 18 are real.

The core tests and the samples show each of these mistakes with the old rules. Of 955 saved pairs of snapshots the new
rules change four, and these are the wrong reports. The three programs ran again with the new probe: the progress text
comes up once, the labels, the scroll bar and the button are gone. On Windows the picture of the new sample with
`WS_EX_COMPOSITED` shows the order that decision 22 says.

## Fourth sample: the rule

Written on 26 December 2026 before any of these programs was run.

1. The list, its order, the way to find the main program and the two groups are those of "Third sample: the rule",
   points 1 to 3. The sample goes on at package 1,851, so none of its programs has been used to choose or correct a
   rule. Again the first 20 of the group "GDI+" and the first 15 of the group "GDI".
2. They run with what comes after version 0.6.0. The labels and buttons of the old controls are new in it, so a wrong
   report about one of them counts like any other.
3. The rest is as in points 4 to 6 there: real scale at 100%, 150% and 175%, the first window, and again after
   pressing the first of "Settings", "Options", "Preferences", "About" that is a text in the program. Every problem is
   looked at in its picture, and what the picture does not settle counts as wrong.
4. The first ten programs in this order with five texts or more are then damaged by `tests/plant.cpp` at 150%, with
   the seeds 601 to 610.
5. A rule may only be changed after all reports of the first run have been counted.

### The result

2,598 packages were read until both groups were full: 1,391 had no program with windows, 515 were installers that
innoextract cannot open, 112 were too big and 49 could not be downloaded. 35 programs, 13 of them 32-bit.

- 21 drew text that can be checked, 512 texts at both scales together. Nine opened no window at 100% or at the higher
  scales, two ended by themselves, and three showed a window without text that can be seen. None had an element with the
  name to press that could be pressed.
- 24 reports, 22 of them not there at 100%. Three are wrong:
  - A label that shows the results of a ping came up twice at 150%, once with the results from before (decision 28). A
    second run gives it once.
  - One program opened its main window at 198 px of width at 150%, although it had 1,440 at 100%, and that is as small as
    Windows allows. Its search field does not fit. The picture is empty, so both reports count as wrong, one for each
    scale. They came again in a second run. I left it: a rule for such windows would also hide programs that get their
    size wrong at a higher scale.
- The other 21 are real. Six of them are texts of old controls, which version 0.6.0 would not have seen.

An eighth run damaged the first ten programs with five texts or more. One had nothing that could be damaged, one put all
of its controls back. In the other eight 56 of 59 were found, and there was no wrong report in twelve harmless cases. The
three others lost no letter through the damage: an icon was cut, a program put "..." at the end, and a label got another
text while the pictures were taken.

## What the old controls showed

Seven programs from earlier runs have labels or buttons in the old look, and nobody saw them. Four of these programs are
not DPI aware, so their text is not checked anyway. The other three ran again: 61, 12 and 2 texts are checked now, and
nothing is left that was not seen. The program with 61 texts has two new reports, both real. With the seed of the seventh
run its labels count too: all nine damages of a label that hid a letter are found. One more report is a label that lost
two pixels, the colon at its end. `score.cpp` calls that a wrong report, because it asks for three.

Another program, whose labels were listed as not seen in the third sample, had scrolled them out of sight (decision 27).

## Captions that nobody saw

Version 0.7.0 still listed one label or button as not seen in eight programs of all runs:

- Two had an icon with a caption, see decision 31.
- In two damaged programs a button was completely out of sight, one part behind the edge of its container and the other
  under its neighbour. Windows paints nothing then. The report had the button as `outside-container`, and as not seen too.
- One draws its whole window into a bitmap from a thread (decision 30). At 150% and at 175% 14 texts are checked now, and
  there is no report. This is the only real program with such texts so far.
- Three draw a picture there: two buttons with an icon and a label with the colours of a palette. For the palette and one
  of the buttons the source code says so, the other one is in a picture. The probe cannot tell this from text that it
  missed, so they stay in the list, and the README says why.

Looking for the second kind in all saved pairs showed something worse. In one program two labels are in sight at 100% and
far below their panel at 175%. Version 0.7.0 only said that they were not checked. Of 923 saved pairs decision 29 adds
reports to two, both of this program. A fake run of another program has three such labels because one of its dialogs does
not grow there. At the real scale they are in sight, which is why a container that kept its size is left out.

The samples have a lost label, an icon with a caption and a text in a bitmap. Version 0.7.0 misses the first and the third
and lists the second.

## Fifth sample: the rule

Written on 26 December 2026 before any of these programs was run. It is for version 0.7.1. Decisions 29 and 30 have only
seen programs that they were made with, or the saved snapshots of earlier runs.

1. The list is [kkzzhizhou/scoop-apps](https://github.com/kkzzhizhou/scoop-apps) at commit aac3f9bb, which collects 18,789
   package files from many Scoop buckets. A package is used if its first file for 64-bit Windows, or else for 32-bit, is a
   download on GitHub with a SHA-256 hash and is a program, an archive that 7-Zip opens, or an Inno Setup installer. Its
   repository must not be in the lists of the earlier samples (Scoop Extras and all of winget) or in any earlier run,
   and counts once, with its highest version. That leaves 3,406. They are sorted by repository and shuffled by Python's
   `random` with the seed 20261228.
2. Nobody checks this list the way winget is checked, so some packages are left out: those whose name or description
   says that they are for attacking, cracking or cheating, those whose repository has fewer than 20 stars, and those
   whose download does not have the hash in the list. While reading the programs, before the first run, I also left out
   one that controls other computers and is known from attacks.
3. The main program is the one that the package starts first, or the one whose name is closest to the name of the
   repository. A program with the name of one from an earlier run, or of one that is already in this sample, is left
   out. The other conditions are those of "Third sample: the rule", point 2.
4. The groups are those of point 3 there: the first 20 of "GDI+" and the first 15 of "GDI". If the list ends before a
   group is full, the group stays smaller.
5. The rest is as in points 4 to 6 there: real scale at 100%, 150% and 175%, the first window, and again after
   pressing the first of "Settings", "Options", "Preferences", "About" that is a text in the program. Every problem is
   looked at in its picture, and what the picture does not settle counts as wrong.
6. The result also says how many texts came from a bitmap (decision 30) and which reports come from decision 29. They are
   counted like all others. The probe marks a text from a bitmap in the saved snapshot for this, and does nothing else
   that version 0.7.1 does not do.
7. The first ten programs in this order with five texts or more are then damaged by `tests/plant.cpp` at 150%, with
   the seeds 701 to 710.
8. A rule may only be changed after all reports of the first run have been counted.

### The result

2,517 packages were read until both groups were full: 1,092 had no program with windows, 220 were for attacking, cracking
or cheating, 151 could not be downloaded, 145 were too big, 54 had another hash and 30 were installers that innoextract
cannot open. Two programs had fewer than 20 stars and three had a name that was there before. 35 programs, 11 of them
32-bit.

- 23 drew text that can be checked, 778 texts at both scales together. Five opened no window, two ended by themselves, one
  is not DPI aware, and four showed a window without text that can be seen. Three had an element with the name to press.
- 81 reports in 14 programs, 78 of them not there at 100%. Four are wrong, two of these at 100% too. They are all of one
  kind: a status bar writes spaces into its empty parts, and they did not fit (decision 32).
- The other 77 are real. The smallest is a status bar in which a "y" loses the last row of its tail.
- Decision 29 gave two reports, both real: a label under a chart, and a text below the edge of its panel. Decision 30 saw
  one text at each scale, the line number of an editor, and gave no report. So it has now been tried on two real programs.
- In one program a group box needs two lines for its caption, and a button lies on the second one. Nothing was reported,
  because only siblings count as covering a text.

The core test and the clean samples show the mistake with the spaces. Of 819 older pairs of snapshots the new rule changes
two, and both reports were about spaces. The two programs ran again with it, and their wrong reports are gone.

A ninth run damaged the first ten programs with five texts or more, with this correction. Four had nothing that could be
damaged. In the other six 33 of 34 were found. Six cases were harmless. `score.cpp` counts two of them as wrong reports,
but these texts are cut off without any damage, and the first run reported them too. The miss was a link: when it became
narrower, a part of it went to a second line, and the control has room for one (decision 33). The core test and the
planted samples have this case now. Of 895 saved pairs the rule changes one, and that is the pair with the damaged link.

## Text under the window's own controls

In the 1,578 saved snapshots 14 programs have a control on letters that its own window wrote. In twelve of them this is on
purpose or no different at 100%:

- Five are lists with their column headers, one is a bar with a field in it, and one is a tab control with its arrows.
- One draws a sample of a font on its dialog, inside a group box.
- Three have the control on the text at 100% as well.
- One draws a tree with a scroll bar of its own, and the numbers in it run under the bar.

The other two are real: the program from the fifth sample, and one whose group box caption gets a second line at 175%,
under a panel. Decision 34 comes from these cases. It adds six reports in three of 895 saved pairs, all in these two
programs, and I looked at each in a picture. The first version of the rule missed the group box from the fifth sample,
because its buttons draw the caption once more. The second version reported a caption that had lost one row of pixels at
most.

The core test shows both mistakes, and both kinds of samples have such a text now. Version 0.7.2 misses it.

## Sixth sample: the rule

Written on 26 December 2026 before any of these programs was run. It is for version 0.7.3. Decision 34 has only seen the
snapshots it was made with.

1. The list, its order, the packages that are left out, the way to find the main program and the two groups are those of
   "Fifth sample: the rule", points 1 to 4. The sample goes on at package 2,518. 889 packages are left, so the groups
   will probably not get full.
2. The programs of the fifth sample count as used, so one with the same name is left out here.
3. The rest is as in points 4 to 6 of "Third sample: the rule": real scale at 100%, 150% and 175%, the first window, and
   again after pressing the first of "Settings", "Options", "Preferences", "About" that is a text in the program. Every
   problem is looked at in its picture, and what the picture does not settle counts as wrong.
4. The result also says which reports come from decision 34: those that `tests/replay.cpp` no longer gives for the same
   snapshots when that rule is switched off. They are counted like all others.
5. The first ten programs in this order with five texts or more are then damaged by `tests/plant.cpp` at 150%, with
   the seeds 801 to 810.
6. A rule may only be changed after all reports of the first run have been counted.

### The result

The list ended after 13 programs, 7 with GDI+ and 6 without, 6 of them 32-bit. Of the 889 packages 413 had no program with
windows, 87 were for attacking, cracking or cheating, 61 were too big, 40 could not be downloaded, 10 had another hash and
8 were installers that innoextract cannot open. Four programs had fewer than 20 stars and two had a name that was there
before.

- 8 drew text that can be checked, 154 texts at both scales together. Three opened no window, one opened none at the higher
  scales, and one is not DPI aware. Only that one had an element with the name to press.
- 6 reports, 4 of them not there at 100%. The two that were are wrong: a check mark, which is a letter of a symbol font
  drawn with GDI+. For such text the lower edge was a guess from the line height, and the check mark ends far above it
  (decision 35).
- The other 4 are real: three windows that do not fit, and a button whose text goes to a second line and loses it.
- None of them comes from decision 34.
- That button lost its second line at 150% too, and nothing was reported. Its letters would have fitted, but the blank
  space under them did not (decision 36). While looking at it I saw that the probe had put both of its Chinese letters on the
  second line (decision 37).

The samples have a case for each of the three. Version 0.7.3 misses two of the planted ones and reports one of the clean
ones.

A tenth run damaged the five programs with five texts or more. Two had nothing that could be damaged. In the other three
17 of 17 were found, and there was no wrong report in one harmless case.

The eight programs ran again with the new probe, with 16 from earlier samples that draw with GDI+ or break lines. The
check mark is gone, the button is reported at both scales, and no other report changed through decisions 35 to 37.

One planted sample was no bug either. The GDI+ label of the Windows Forms sample went to a second line, and both lines fitted.
The test had expected a report, and got one because of the guessed height. The label is lower now, and its second
line is really lost.

## Seventh sample: the rule

Written on 26 December 2026 before any of these programs was run. It is for version 0.7.4. Decisions 35 to 37 have only
been tried on programs that rsScaled had seen before, and decision 34 has not given a report in a new one yet.

1. The list is again winget's at commit 98fdc5fa, but this time the packages that the third and fourth sample could not
   use: an NSIS or MSI installer on GitHub for x64 or x86, highest version only. A repository is left out if it is in
   Scoop Extras, has a package in the list of the third or fifth sample, or was used in any earlier run. It counts once.
   That leaves 2,684. They are sorted by name and shuffled by Python's `random` with the seed 20261229.
2. Nothing is run at this point. Downloads over 150 MB, downloads with another hash than in the list, and installers that
   cannot be unpacked are left out. The main program is the one whose name is closest to the name of the package. It has to
   be a program with windows, must not ask for administrator rights, and it, its manifest or its `.config` file has to say
   that it is DPI aware. A program with the name of one from an earlier run, or of one that is already in this sample, is
   left out.
3. The groups are those of "Third sample: the rule", point 3: the first 20 of "GDI+" and the first 15 of "GDI". If the
   list ends before a group is full, the group stays smaller.
4. No installer runs. 7-Zip unpacks NSIS, and `msiexec /a` unpacks MSI. The program then starts from its folder. One that
   needs what its installer would have set up counts as a program that does not start.
5. The rest is as in points 5 and 6 there: real scale at 100%, 150% and 175%, the first window, and again after pressing
   the first of "Settings", "Options", "Preferences", "About" that is a text in the program. Every problem is looked at in
   its picture, and what the picture does not settle counts as wrong. A program that does not start or draws nothing that
   can be checked is counted, and nothing takes its place.
6. The result also says which reports come from decisions 34 to 37. They are counted like all others.
   - 34: those that `tests/replay.cpp` no longer gives for the same snapshots when that rule is switched off.
   - 35: those about a text that was drawn with GDI+. The probe marks such a text in the saved snapshot for this, and does
     nothing else that version 0.7.4 does not do.
   - 36: those that say that Windows leaves out the whole line.
   - 37: those about a text with a line that starts inside a word, or between two Chinese or Japanese letters.
7. The first ten programs in this order with five texts or more are then damaged by `tests/plant.cpp` at 150%, with
   the seeds 901 to 910.
8. A rule may only be changed after all reports of the first run have been counted.

### The result

All 2,684 packages were read. 1,650 programs came with one of the toolkits that are left out, 372 packages were too
big, 297 had no program with windows, 87 could not be downloaded, 5 had another hash and 2 could not be unpacked. Three
programs had a name that was there before. That leaves 23 programs, 17 with GDI+ and 6 without, 9 of them 32-bit.

- 21 drew text that can be checked, 583 texts in their first windows at both scales together. One opened no window at the
  higher scales, and one showed a window without text that can be seen. Two had an element with the name to press.
- 33 reports in ten programs, none of them there at 100%. All are real. The smallest is a label that loses the last row
  of its letters, so an "e" is open at the bottom.
- Seven come from decision 36, in three programs. In six of them the first line is cut as well.
- None comes from decisions 34, 35 or 37. One program draws with GDI+, 94 texts at both scales together, and none of them
  was reported. No reported text had a line that starts inside a word.

An eleventh run damaged the first ten programs with five texts or more. One had nothing that could be damaged. In the
others 21 of 24 were found. Five cases were harmless. `score.cpp` counts one of them as a wrong report, but this
text is cut off without any damage, and the first run reported it too. The three misses:

- A button loses one row of a "p" at 100%. The damage moved half of its text out of the window, and the report had it in
  the list of what is there at 100% too (decision 38). With the new rule it is found, so the count is 22 of 24.
- A label without text at the edge of the window became narrower. It only has a line around it.
- A field in a rebar was moved past its end. What is in a rebar is not judged, because it may hide a part on purpose.

The core test and the planted sample have a text for decision 38, and version 0.7.4 misses it. I compared both
versions on 228 saved pairs of snapshots, among them all from earlier runs with a text that is cut off at 100%. Five
differ. One is the damaged button. The other four are a single program from earlier runs, in which the last text of a
status bar goes from 7 of 75 missing pixels to 60 of 114. The picture shows it.

## Eighth sample: the rule

Written on 26 December 2026 before any of these programs was run. It is for version 0.7.5. Decision 37 is about Chinese and
Japanese text, and almost no program in the earlier samples had any.

1. The list comes from the search of GitHub on 26 December 2026: repositories with 20 stars or more that are not archived,
   in C#, C++, Visual Basic .NET, Pascal or AutoHotkey, whose name, description or topics have one of these words: 工具,
   软件, 窗口, 桌面, 助手, 軟體, ツール, ソフト. That gives 1,748. From the newest release I take the file for x64, or else
   one that names no processor, or else one for x86: a zip or 7z archive before a program, and a program before an MSI
   package.
   Repositories used in an earlier run are left out, and so are those whose name or description says that they are for
   attacking, cracking or cheating. That leaves 766. They are sorted by name and shuffled by Python's `random` with the
   seed 20261230. A search gives another result every day, so the list cannot be made again. The saved one has the
   SHA-256 hash a65de4ef2643d607caa60f4db93754c2581164ec81bd39f216529f6ac8cbce51.
2. Nothing is run at this point. The main program is found as in "Seventh sample: the rule", point 2, and has to meet the
   same conditions. In addition it has to contain at least three of ten words that menus use in Chinese or Japanese, such
   as 设置 or キャンセル, in UTF-16 or UTF-8. While reading the programs, before the first run, I left out two that fit
   the words of point 1 although they do not use them: one aims in games, and one starts programs past the question of
   Windows for administrator rights.
3. The groups are those of "Third sample: the rule", point 3: the first 20 of "GDI+" and the first 15 of "GDI". If the
   list ends before a group is full, the group stays smaller.
4. NSIS and MSI packages are unpacked and not installed. Inno Setup installs without questions. The others run from
   their folder. The region of the Windows user is set to China first, because some programs choose their language by it.
   The language of Windows stays English.
5. The rest is as in points 5, 7 and 8 of the seventh sample. The name to press is the first of 设置, 选项, 首选项, 关于,
   設定, 選項, オプション and バージョン情報 that is a text in the program, and only if none is, one of the English names. The
   seeds for the damage are 1001 to 1010.
6. The result also says which reports come from decisions 34 to 38. For 34 to 36 it works as in point 6 there. The probe
   marks the texts for 35 and 37 in the saved snapshot, and does nothing else that version 0.7.5 does not do.
   - 37: those about a text with a line that starts inside a word, or between two Chinese or Japanese letters.
   - 38: those that give the number at 100% too.

### The result

All 766 packages were read. 229 programs came with one of the toolkits that are left out, 149 belong to neither group, 63
are not DPI aware, 22 ask for administrator rights, 11 do not have the words, 7 draw with OpenGL or Direct3D, and 4 had
a name that was there before. 156 packages had no program with windows, 51 were too big, 29 could not be unpacked and one
could not be downloaded. Both groups got full: 35 programs, 12 of them 32-bit.

- 23 drew text that can be checked, 807 texts in their first windows at both scales together. About two thirds of what they
  drew has Chinese or Japanese letters. Nine opened no window. One started itself a second time and ended, one opened a
  window only on its first start, and one showed a window without text that can be seen. Two had an element with the name
  to press.
- 13 reports in seven programs, none of them there at 100%. All are real.
- One comes from decision 37. It is the first in a program that was new to the rule: a label breaks its Chinese text
  between two letters at 150%, needs two more lines, and the last one is cut off by the edge of the window.
- None comes from decisions 34, 35, 36 or 38. One program draws with GDI+, 52 texts at both scales together.
- The probe broke that program. It has its own font, and after a few texts it showed an error, and red crosses in place
  of many of its controls. Without rsScaled it does not (decision 39). The report itself had nothing wrong in it, and only the
  picture gave it away. The Windows Forms samples have such a font now, and with version 0.7.5 they end by themselves.
  With the correction the program shows everything, and 46 texts per scale are checked instead of 30.
- I also started the nine programs without a window on their own, without rsScaled. Eight show no window there either. The
  ninth does, and it has one under the corrected version too, with 38 texts at 150%. I did not look for the reason.

A twelfth run damaged the first ten programs with five texts or more, still with version 0.7.5. One had nothing that
could be damaged. In the others 72 of 73 were found, five cases were harmless, one label was listed as not checked, and
one was put back by its program. The miss was a label on a tab page that lay under a field (decision 40). With the new
rule it is found. The core test has such a label, and the old rule misses it. The saved snapshots of all runs have 99 pairs
with a caption that nobody saw being drawn. The new rule changes one of them, and that is the damaged label.

## When the probe breaks a program

Version 0.7.6 said "nothing found" about a sample that shows a message about an error only while the probe is inside. It
listed two windows instead of one, and nothing else gave it away. Decision 41 came out of this.

- The program from the eighth sample that 0.7.5 broke, with the mistake put back into 0.8.0: the warning comes at the real
  and at the fake scale. Its message has the title and nearly the class of the main window, so the windows have to be
  counted. Without the mistake there is no warning.
- The saved snapshots have the windows of programs that were started two or three times. I took two starts at different
  scales above 100%, one as if it had the probe and one as if it had not. 301 of 303 such pairs have the same windows. In
  the other two, one program wrote a random number into a title, and one had not written its title yet.
- With the start at 100%, which is the first one, 12 more programs opened other windows than later. Most of these are
  greetings, licenses and lists of changes that a program shows only once. That is why a second pair of starts has to
  agree.
- A control can also break without a message. Then the windows are the same, and only the picture shows it. See
  "Comparing pictures: the trial".

## Ninth sample: the rule

Written on 26 December 2026 before any of these programs was run. It is for version 0.8.0. Decision 34 is about text that
a window writes itself, and decision 41 has only been tried on one program that rsScaled had seen before. Delphi and
Lazarus draw every `TLabel` on the window or panel around it, so their programs have much more of such text than others.

1. The list comes from the search of GitHub on 26 December 2026 for repositories in Pascal with ten stars or more that
   are not archived, had a change since 2019, and do not name a library, component, framework or bindings in the search.
   The search has 2,773, and I take the first 550 by stars. A repository is left out if it was used in an earlier run,
   if its name is in the title of a program from an earlier run, or if its name or description says that it is for
   attacking, cracking or cheating. It also needs a tag, a project file and a form for Delphi or Lazarus. That leaves
   251. They are sorted by name and shuffled by Python's `random` with the seed 20261231.
2. I ask GitHub for the files of the newest tag in this order. All requests for this list together stay below 300, and I
   stop at the first sign that GitHub slows me down. The download is chosen as in the eighth sample: x64, or else a file
   that names no processor, or else x86, and a zip or 7z archive before a program, and a program before an MSI package.
3. Nothing is run at this point. Downloads over 150 MB and those that cannot be unpacked are left out. The main program is
   the one whose name is closest to the name of the repository. It has to be a program with windows, must not ask for
   administrator rights, and its manifest has to say that it is DPI aware. It has to have a form with a `TLabel` in its
   resources, and it must not be FireMonkey or import OpenGL, Direct3D or SDL. The first 30 are the sample. If the list
   ends before, it stays smaller. While reading the programs, before the first run, I left out one that looks for ways to
   attack other programs and does not say so with the words of point 1.
4. MSI packages are unpacked and not installed. Inno Setup installs without questions. The others run from their folder.
5. The rest is as in points 5, 7 and 8 of the seventh sample. The name to press is the first of "Settings", "Options",
   "Preferences" and "About" that is a caption in a form. The seeds for the damage are 1101 to 1110.
6. The result also says which reports come from decisions 34 to 38, as in the eighth sample. For every warning of
   decision 41 I start the program again by hand, with and without rsScaled, and count it as wrong if the two windows are
   not different because of rsScaled.

### The result

179 of the 251 repositories were asked for files, with 235 requests for the whole list, and GitHub did not slow me down.
101 had a download for Windows, and the sample was full after 94 of them. 20 of the programs I did not take are not DPI
aware, 12 packages had no program with windows, 12 programs had no form with a `TLabel`, seven packages could not be
unpacked, four are FireMonkey, three draw with OpenGL or Direct3D, two ask for administrator rights, two were too big,
one archive had an installer in it, and one was left out by hand. Eleven of the 30 programs are 32-bit.

- 26 drew text that can be checked, 629 texts in their first windows at both scales together. Three opened no window, and
  one showed a window without text that can be seen. Only one had the element with the name to press.
- 34 reports in eight programs, none of them there at 100%. All are real.
- None comes from decisions 34 to 38. At 150% there were 183 texts in 22 programs that a window with controls had written
  itself.
- No program gave a warning of decision 41. The three without a window show none without rsScaled either, and the report
  says so.
- I went through the snapshots for texts under a control of their own window, without the conditions of decision 34. Four
  programs have one at 100% too. In one of these, another label was free at 100% and lies under a field and its arrows at
  150%. Version 0.8.0 said nothing about it, because the window had got scroll bars. Decision 42 comes from this. The core test shows it,
  and the new version reports the label. In the picture the field covers it.
- 55 of the 1,087 saved pairs of earlier runs have a window with scroll bars, controls and text of its own. The new rule
  changes none of them.

A run with version 0.8.0 damaged the first ten programs with five texts or more. Six had nothing that could be damaged.
In the others all four cases that hid something were found, one was harmless, and 25 were put back by the program at once.
Windows from Lazarus arrange their controls again after every change, so this run says little.

## Comparing pictures: the trial

Written on 26 December 2026 before any of these pictures was taken. The question is whether rsScaled can see that a
control breaks without a message, by comparing the pictures of the same window with and without the probe at the same scale.

1. The samples can now draw one control as a red cross while the probe is inside. Version 0.8.1 says "nothing found"
   about both.
2. Every program is started four times at 150%, in turns with and without the probe. The pictures of all its windows are
   kept, also after pressing the same name as in its earlier run.
3. The programs of the ninth sample are for finding the rule and its limits. The programs of the seventh and eighth sample
   test it, and the rule does not change after I have seen them.
4. A warning is wrong if the program is not broken. A window that looks different on every start is no excuse.
5. The program that version 0.7.5 broke, with the mistake put back, has to give a warning.
6. If more than one program of the test gets a wrong warning, the comparison is not added, and the README keeps the limit.

### The first result

In the programs of the ninth sample the pictures with and without the probe were the same to the pixel, but for a few that
change on every start. The largest difference that came twice was a cursor of 21 pixels. In both samples the red cross was
found. So the rule was: squares of 8x8 pixels in which a quarter of the pixels is the same in both starts of a kind and
different in the other kind, in more than one column of squares.

47 of the 58 programs of the test opened a window, and three got a wrong warning. A progress bar runs from side to side, a cat
moves its paws, and the picture of one window was taken before the program had painted its lowest rows. That is more than
one, so this rule is not added.

### The second trial

Written on 26 December 2026 after the first result and before any program was run with the new rule.

1. A picture now counts when two in a row, half a second apart, are the same. After six the pixels that still change are left
   out. A difference has to come in three pairs of starts instead of two.
2. The three programs with the wrong warnings run three times each. They must not get one.
3. The test is the fifth and the sixth sample, 48 programs that had no part in this. The rest is as in points 4 to 6 above:
   if more than one program gets a wrong warning, the comparison is not added.

Two of the three programs were quiet in all three runs. The one with the progress bar got a warning in two of them, but not
about its look: without the probe its title was already another one. Version 0.8.1 compares titles in the same way, so this
is a wrong warning there too. Now the second and the third pair of starts wait two and three times as long for the windows
to settle. The program runs three times again before the test.

### The second result

The program with the progress bar was quiet in all three runs. Of the 48 programs of the test 32 opened a window, and none
got a warning, neither about its title nor about its look. So decision 43 is added.

- The program that version 0.7.5 broke, with the mistake put back, gets the warning about its message, as before. The
  picture of its main window is not compared, because the message is in front of it. In the first pictures 139,424 pixels
  of that window were different, and none with the mistake taken out.
- The samples have four new cases: the red cross in Win32, built for 64 and 32 bits, and in Windows Forms, and a program
  that needs two seconds longer to start while the probe is inside. Version 0.8.1 says "nothing found" about the first
  three and gives a wrong warning for the last one.
- The full test on Windows then showed a mistake that no program of the trial had: a wrong warning for the clean sample. One
  of its controls is drawn by a timer. Asking Windows for a picture erases the window, and the control stays empty until
  the timer runs again. With pauses of half a second and a timer of 100 ms, the pictures of one start were always taken at
  the same moment of it. Now there are at least four pictures with uneven pauses, and what differs between them is left
  out. For the same pictures this rule can only give fewer warnings than the one of the trial, so I did not run the 48
  programs again.
- When nothing is different, the comparison costs about a second for each step in two of the starts. When something is, up to
  four more starts follow.

## A display that is not at 100%: the trial

Written on 26 December 2026 before the first run. In a fake run on such a display version 0.9.0 does not compare how the
windows look, because the program without the probe sees the scale of the display. It could be compared there if the program
starts once more with the probe and without a fake scale.

1. In Wine at 144 DPI version 0.9.0 says "nothing found" about the sample with the red cross. With the extra start there
   is a warning, and none for the clean sample.
2. The same samples run on Windows in fake mode with the display at 150%.
3. The 32 programs of the fifth and sixth sample that open a window run in fake mode with the display at 150%, once each.
   They were also the test for decision 43, but that rule has become stricter since then.
4. A warning is wrong if the program is not broken. If more than one of the programs gets a wrong warning, the extra
   start is not added, and the README keeps the limit.

### The result

None of the 32 programs got a warning. Two of them are not DPI aware, so their look is never compared. On Windows the red
cross was found in both kinds of samples, and the clean Windows Forms sample got no warning. So decision 44 is added.

The first full test on Windows missed the red cross in the Win32 sample at 150%, which had been found an hour before. When
a window was in front in one start and not in the other, version 0.9.0 did not compare it, and "nothing to compare" counted
as "looks the same". I did not see what was in front in that run, but the core test shows the mistake. Now such a window
is no longer taken for the same, and the program starts again (decision 43).

This lets the comparison see windows that it left out before, so the 32 programs ran a second time, on a display at 100%.
Again none got a warning. The look of 29 was compared. In one of them another window was in front in the first pair, and
version 0.9.0 would not have compared it. The red cross was found in three of three runs at 150%.

## The time of the test on Windows

The test had grown from 12 to 19 minutes. I measured one run of the clean sample, 35 seconds: 17 are waiting until the
windows have settled, 8 are pictures, 5 are the probe waiting for the last text, and 3 are presses.

- The samples settle at once, so they run with `--settle 700` like the cases with arguments. The package is still tried
  with the usual time.
- In a fake run the planted samples and the cases about messages run three at a time. The clean samples and the red
  crosses still run alone, because their look has to be compared.
- With this the 33 runs from before and three new ones on a display at 150% took 15 and 16 minutes in two tests. Compiling
  the files of one project side by side made no difference with two processors, so that is not in.

On 27 December two more things made it shorter. `tests/aside.cpp` gives each fake run a desktop of its own, so nothing is in
front of its windows and the look can be compared in several runs at once. Four run at a time. The 22 fake runs take 3
minutes instead of 7 and a half, and the four on a display at 150% take 1 instead of 2. The whole test went from 18 to 13
minutes, with the two new tests in it. The runs at the real scale take 6 of these. They share the display, so they stay one
after the other.

## Changing the code on purpose

On 26 December 2026 I read all of the code and changed the parts that know nothing about Windows in one place at a time: a
`<` to `<=`, a `+` to `-`, a number by one, or a line left out. The core test did not notice 275 of 924 such changes. Most
of these were in the options, the reports and the exact limits of the rules. With the new tests it is 48 of 937, before
the last two tests. Those that I looked at change nothing that can be seen from outside, or a limit that no screen reaches.

Reading showed two mistakes, and the core test has both now:

- In a fake run the size of a window that Windows stretches was multiplied by the scale, although the display had
  already done a part of that. On a display at 150% a window of 1000x600 counted as 2250x1350. The same happened to the
  taskbar. The snapshot knows the scale of the display now, and `tests/replay.cpp` takes it as its last argument.
- The caption of the other control in a message was cut to 40 bytes, and then a part of its last letter was taken away,
  also when nothing had been cut.

The full test on Windows then showed a third one. A program that ends at once can do so before the probe has said that it
is there, and then the report did not say what the program does without rsScaled. In Wine, with eight at a time, that
happened in 15 of 24 runs, and with the correction in none.

For the probe I did the same in Wine with the start window of three samples, and with every second change up to the
GDI+ part. 150 changes made no difference there. Many were about text that is centred, at the right or at the bottom, because
no sample had such a text in a control larger than it. The second window of the samples has ten of them now, written with `DrawText`,
`TextOut` and GDI+. In the clean one a panel lies on the empty part of the control, in the planted one on the text.

On 27 December I did the rest, the fake scale and the end of the file that listens to the drawing. The samples in Wine
did not notice 139 of 152 changes to the fake scale. No sample asks for the scale with `GetDeviceCaps`, passes the shorter
structures or draws with the functions for ANSI text, and Wine asks for the scale itself where Windows does not. So both
parts have a test of their own now, and `ctest` runs both on Windows:

- `tests/fake_tests.cpp` tells itself that the display has another scale, asks Windows in every way that the probe answers,
  and opens dialogs and controls in every way it knows. In Wine it does not notice 41 of the 152.
- `tests/draw_tests.cpp` draws in the ways the probe listens to and compares what it noted with the pixels in the window.
  On Windows the height has to be exact, except for GDI+ and for fonts without outlines. In Wine, where it has to be less
  strict, it does not notice 478 of 978 changes to the whole file. 185 of these are in the part for GDI+, which Wine has
  in a version of its own.

What is left are mostly calls that ask for a lock, arguments that nobody reads, and limits that no text reaches.

The part for GDI+ came later the same day. `draw_tests.cpp` had only two texts for it in Wine. It draws them at each place
in a room and at a point now, with a width or a height missing, on one line that is too long, on two lines, cut in six
ways, moved, enlarged, turned, and with whole lines only. 61 of these changes make no difference in Wine now. I looked at
each one. They are start values that are replaced, settings that do not change what is measured, memory that is given back,
a pixel or less, limits that no text reaches, and texts from right to left, which are only tested on Windows.

The new test found one mistake. A text that is centered around a point or ends there, in a strip with a fixed height, had
only the space behind the point as its room, so half of it or all of it was noted as outside. The same went for a width
without a height.

The second test showed that a text of several lines got too much height, and that spaces and wide advances counted as text.
That is decision 45. Version 0.9.2 says that a label of the clean sample is cut off, which is whole. The saved snapshots of
ten field runs have 4228 texts with letter boxes. Decision 45 makes 269 of them smaller, and no report changes.

The first test only corrected me. I took the status bar without visual styles for 3 px too high at a fake 150%, but at a real
150% it has the same 36 px. The one with visual styles had 33 instead of 36. On a runner I created status bars at four real
scales, and at 100% with the fonts of the other scales:

| Scale | Font, with the space inside | Real height, without styles | With visual styles | Version 0.9.3 with styles |
|---|---|---|---|---|
| 100% | 15 px, 3 px | 22 | 23 | |
| 125% | 20 px, 5 px | 29 | 29 | 27 |
| 150% | 25 px, 7 px | 36 | 36 | 33 |
| 175% | 30 px, 9 px | 43 | 43 | 38 |

So the height is that of the font, the space inside it once more, and two borders of 2 px. A control with visual styles only
is a pixel higher at 100%. It takes the height for a new font by itself, except for the font of 125%, where it stays at 23.
The probe multiplied the old height by the scale instead. Now it lets the control find its height, and asks for more when
that is lower than the font needs. `fake_tests.cpp` has the numbers of the table.

The other way round one difference is left. On a display at 150% a status bar with visual styles has 28 px at a fake 100%
instead of 23, because it does not go below a height that belongs to the scale of the display.

Chinese text and a font made of pixels are in the second window of the samples now. GDI+ text from right to left is only in
`draw_tests.cpp`, because Wine ignores the direction.

## Controls and 32-bit programs at a fake scale: the rule

Written on 27 December 2026, before the run.

1. `tests/sizes.cpp` creates each kind of common control, with visual styles and without, with the font it has by itself and
   with the font for messages, and prints how large it makes itself. It runs at a real 125%, 150% and 175%, and at 100% with
   the same three as fake scales. Each size that differs is a mistake of the fake scale, unless the size belongs to the
   frame of a window, which the README leaves out already.
2. The programs are the 32-bit ones of the ninth and the eighth sample, in the order of their lists. A program counts as
   32-bit if its main file is built for that and, for .NET, asks for it. It must have drawn text in its run for the sample.
   The first six of the ninth sample and the first four of the eighth are taken, without looking at them before.
3. Each runs once at a real 150% and once at a fake 150% on a display at 100%, both with its start window only. `agree.cpp`
   compares the two. I look at every window with another size, every text with another size and every problem or warning
   that only one of the two runs has.
4. The fake scale is wrong where a text has grown to another size than in the real run, and where a problem, a warning or an
   early end is only there. Frames and menus do not count.

### What it showed

Controls. 102 sizes at three scales, in version 0.9.4. All of the older controls are right except for scroll bars, which
Windows draws itself, and a month with the font it has by itself. That font is made when somebody signs in, so it did not
grow on the runner. Of those with visual styles the status bar, the toolbar, the tabs, the rows of lists and trees, the
height of combo boxes and the plain button are right. These were too small:

| Control | Real 125%, 150%, 175% | Fake |
|---|---|---|
| Check box and option, width with a text | 88, 105, 120 | 85, 98, 113 |
| Arrow of a combo box | 19, 24, 28 | 15 |
| Button of a date picker | 42, 52, 60 | 34 |
| Split button, width | 114, 138, 161 | 106, 118, 133 |
| Month | 260x205, 309x250, 351x295 | 225x160 |
| Slider | 15x24, 17x29, 17x29 | 11x19 |
| Header of a list | 26, 31, 38 | 24, 29, 34 |

I listened to what these controls ask for. They open their theme with `OpenThemeData`, which gives the pictures for the scale
of the window, and they call `GetSystemMetricsForDpi` with that scale, which they learn inside Windows. The probe answers
both for the other scale now, the second only for the controls themselves, because a program may mean the scale it names.
Then everything in the table is right except for the header. It has 2 px above and below its text at 100%, and I found no
call that decides about them. The texts in a list are not judged, so this changes no report.

The planted sample has a check box now whose text only fits beside a box that did not grow. Version 0.9.4 misses it at a fake
150%, and the new one gives the same as the real scale: 5 of 87 px. `tests/sizes.ps1` compares all sizes in every full test.

32-bit programs. The first list gave its six, the second had only three, so nine ran. In seven the windows inside
the frame agree within 2 px. All texts that grew have the same size in both runs. The differences:

- Five texts of a menu bar, and the frames of three windows. Both are known.
- One program shows only a message from Windows at its start. It kept its size, the report says so, and the result is 2.
- One finding came up only at the real scale: a field lay on a text by 24 px. The form is as large as the screen, and its
  right part starts 33 px further to the left there, where frame and scroll bars take more room.
- The window of a .NET program is 1029 px wide instead of 928, and so is everything in it that fills it. Version 0.9.1 had
  the same difference. Its texts agree and neither run has a finding. The reason is in the next section.

The README. I took the package of version 0.9.4 into an empty folder and gave it the commands of the README, with the samples
renamed to `settings.exe`: 64 and 32 bits, two scales, pictures, names to press, JSON, `--strict`, a name that is not there,
a control that breaks, a program that ends, one that is missing, one that is not DPI aware, a wrong option, and the real
scale. The exit codes, the warnings and the names of the pictures are as described. Building and `ctest` worked with Visual
Studio 2026 and CMake 4.5. Only the size of the screen was wrong when the program did not start. The workflow example with
`@main` was not part of this.

## The font that Windows Forms has by itself

The form with 1029 px takes its size from its font (`AutoScaleMode.Font`) and names none, so .NET asks Windows for
`DEFAULT_GUI_FONT`. The probe multiplied the 11 px of that font by 1.5, which gives 17 with rounding. Windows takes 8 points
at every scale, and 8 points are 16 px at 150%. The letters of one are 9 px wide on average, those of the other 10. The form
grew by 10/6 instead of 9/6.

A small form of my own with the same settings gave the same two numbers. Version 0.9.5, version 0.9.6 and the real scale:

| | 125% | 150% | 175% |
|---|---|---|---|
| Width of the form, 620 px at 100% | 823, 823, 823 | 1029, 928, 928 | 1131, 1131, 1131 |
| Its label, 96 px at 100% | 121, 121, 121 | 153, 144, 144 | 175, 175, 175 |

The program from the list has the real size at all three scales too. The clean sample has a label now with this font and room
for exactly 8 points. Version 0.9.5 calls it cut off at a fake 150%, by 19 of 409 px on Windows. The label asks for the font
from a system aware thread, for the reason below.

I asked for all seven fonts of `GetStockObject` at four real scales and with every kind of DPI awareness:

- Only `DEFAULT_GUI_FONT` changes: 11, 13, 16 and 19 px at 100%, 125%, 150% and 175%. The other six keep their size.
- It changes only for a thread that is system aware. One that is not aware always gets 11 px, and the probe starts from
  that now, so the scale of the display no longer matters.
- One that is per-monitor aware gets 11 px at all four scales. The runner changes the scale without signing in again, and I
  believe that Windows made this font when somebody signed in. Then it has 16 px for people who sign in at 150%. I cannot
  try that on a runner, so the probe goes on giving such a program the larger one.

Tests for the changes of version 0.9.5. I changed its new lines one after the other, in Wine and on Windows:

- 26 of 32 changes to the part that tells the common controls from the program stayed unnoticed. `fake_tests.cpp` has a
  library with the name of the common controls now, which asks for sizes at a scale it names, and code that belongs to no
  file, as .NET makes it. Seven are left, and none of them changes an answer.
- `sizes.exe` notices when `OpenThemeData` is not replaced, and `fake_tests.cpp` compares the box of a check box with the theme.
- No test notices when the probe stops giving the common controls their font after they were created. They ask for it
  themselves now, at the scale that the probe answers. I left that part in for versions of Windows that I cannot try.

The example of the README with `uses: Revengesuzuki/rsScaled@main` ran in a workflow of this repository. The clean sample, at
125% and 150% and with two names to press, gave exit code 0. The planted one gave 1 and a failed step. Both left a report.

## The samples once more, and forms of a newer .NET: the rule

Written on 27 December 2026, before the run.

1. The lists are those of the third, the fifth, the sixth, the seventh, the eighth and the ninth sample. From each I take
   every program that drew text that can be checked, or had a report, at 150% in the run for its sample. These are 125 of 171.
   At 150% they had 82 different reports, when numbers in the texts do not count.
2. Each runs once at a fake 150% on a display at 100%, up to four at a time, with the name to press that it had then.
   When its reports differ from those of its sample, it runs once more at a real 150%.
3. I look at the picture of every report that was not there in the run for the sample. It counts as wrong when a person who
   looks at the program at 150% sees nothing cut off, covered or outside. A report that is gone counts when the picture still
   shows the problem.
4. A small form made with .NET 8 and .NET 10, system aware and per-monitor aware, runs at 125%, 150% and 175%, fake and real.
   When a control or a text inside the frame has another size, that is a mistake of the fake scale. Without one there is
   nothing to change.

### What it showed

The form. .NET 8 and .NET 10 take the font for messages, and all of its texts and controls have the real size, with these
exceptions: the header of a list, which was known, the older default font in a per-monitor aware program, which was known too,
and a check box of .NET 8 in a system aware program. That one is 119 px wide instead of 122 at 125%, and 170 instead of 167 at
175%. With .NET 10 it is right. I do not know the reason. The theme gives the same size for its box at the fake and the real
scale, so that is not it.

The samples. 114 of the 125 programs could still be downloaded and ran. They had 73 different reports in the runs for their
samples and 47 at a fake 150% with the code from before this round. 22 programs differ and ran at a real 150% too. 16 wrong
reports of the older versions are gone at both scales: spaces in status bars, a check mark, labels under controls that do not
cover them, and a progress text for every number. The rest of the differences, and what came of them:

- Four windows were reported as too big, and they are not at the real scale. These programs ask Windows for the work area and
  fill it. On the display it is 1032 px high, and at 150% the taskbar would leave 1008. The rules reckoned with that, but the
  program was not told. Now the probe answers `SPI_GETWORKAREA`, `GetMonitorInfo` and the sizes of a maximized window for the
  other scale, and the rules take the work area from the snapshot as it is.
- Eleven reports were there only at the fake scale. Eight came from one program that deletes the font it has from
  `GetStockObject`. Windows ignores that for its own fonts. The probe gave the program a font of its own there, so it was
  gone, and the program went on with a size that was never set. The probe leaves this font alone now. Two reports are right:
  a number that does not fit its small window, and a status bar whose first part is 4 px wide at 100% too.
- The last of the eleven is wrong. The program draws its menu bar itself, with letters that grow, and the bar keeps its size.
- Nine programs lost reports at the fake scale. Two of them, one made with Lazarus, ask for their fonts with
  `SystemParametersInfoA`, which the probe did not answer, so their texts did not grow. In one of these and in two more
  programs with MFC the status bar was 34 px high instead of 25. MFC sizes it by itself and adds the least height that the
  probe had set. The probe leaves such a bar alone now. The others stay as they are. In two the title bar and the frame leave
  less room at the real scale, and two are per-monitor aware and have the old default font. Both is known. One of these two
  is one of the MFC programs. One program showed another window. In the last, a text that fits itself to its button grows by
  a sixth, which is too little to be judged.

Each correction has a test that failed before. Seven programs then had 51 new reports, all wrong: they draw their menu bars
themselves, and the letters in them grow now, but the bars keep their size. So text of which the larger part is above the
inside of a main window is not judged any more, like the text of other menus.

With these corrections the 114 programs have 47 different reports at a fake 150%, and 46 of them are right. The wrong one is
the menu bar above. 18 programs could not be downloaded in the first run and had one of their own. The rule about menu bars
came after both, and I left their 51 reports out by hand, by the same sum as in the rule. I looked at the pictures of all
reports that were not there in the runs for the samples, and at those of 13 programs that had been there.

The 22 programs that also ran at the real scale have 30 reports at the fake one. 27 of them are there at the real scale too.
16 reports are there only at the real scale: nine in two per-monitor aware programs with the old default font, five in two
programs where title bar and frame take more room, the text that grows too little, and the other window.

`tests/sizes.ps1` compares the work area, the maximized sizes and the fonts for ANSI text at the fake and the real scale now.

Changes on purpose. The new tests run with controls that keep an old font, with letters of 110 px, and with a window of which
only a part is painted again. In Wine `fake_tests.cpp` does not notice 19 of 58 changes to the fonts of the controls, and
`draw_tests.cpp` 40 of 100 changes to the box around the letters and 16 of 89 to what is painted again. The large letters
showed a mistake: a "&" that marks a shortcut letter, or one that is drawn, counted for the ends and the height of a text
when the places of its letters are not known. Of 142 changes to the parts for the work area, the ANSI functions, the stock
font and the status bar, 25 stay unnoticed in Wine. Six of them would show on a second screen, and four on Windows, where the
borders are not the same.

## Windows without a size, maximized windows, menu bars and the theme

Written on 27 December 2026, after two short runs on Windows with 35 of the programs above and a form made with .NET 8 and 10.

- A main window without a size gets 3/4 of the width of the work area. For the height Windows first takes off 28 px, the
  height of a minimized window at 100%: 753 px of 1032, 744 of 1020, 735 of 1008 and 726 of 996. The 28 px stay the same at a
  real 125%, 150% and 175%. On the runner the scale is changed without signing in again, so on other computers they may
  grow. The probe names this size when the program names none and there is one monitor. I wrote here that Windows ignores the
  place that the program names then. That was wrong, see "The first run on Windows for version 0.9.8".
- Windows asks a window before it is maximized and offers the size of the screen. The probe answers with the work area for
  the other scale in the default window procedures. At 150% and 175% Windows takes it. At 125% the taskbar grows by 12 px,
  the borders below the window have 8 px each, and the size still covers the real work area. Then Windows uses the real one.
  I also tried to change the size in `WM_WINDOWPOSCHANGING`. For a window that is created maximized this did nothing.
- When text goes into a bitmap that is smaller than the window, its place is not known. If the window has a menu bar with
  items that the program draws itself, and the text has exactly the place of one of them, it belongs there.
- The check box of .NET 8. `OpenThemeDataForDpi` answers with the parts for the asked scale only while Windows has them
  loaded, which it does for the scale of the display and for a while after a change. Otherwise it takes others. So the box
  has 13 px at a fake 125% on a display at 100%, and 16 px in the same run a moment after a real 125%. .NET 10 seemed to be
  right only because its form ran after a real one. `tests/sizes.ps1` runs right after the real scale, so it does not show
  this.

The 35 programs have the same reports as with version 0.9.7, without those about menu bars. The window of one of them that
opens maximized had the new size.

Changes on purpose to `src/rules.cpp`: `core_tests.cpp` did not notice 47 of 654. Seventeen of these were gaps, among them a
label in a panel that sticks out of a page, a label that is lost beside a button that sticks out, and the place of a
stretched window. They have tests now. Of the 30 that are left, most change nothing, like `return 0` for `return false`. Of 117
changes to the new parts of the probe, 18 stay unnoticed in Wine.

## Reading the code once more

Written on 31 December 2026. Nothing under "Next" could be done in Wine or on Linux: one point needs another
repository, one is not worth it, and two depend on what Windows does. So I read all of `src` again, compared the README with the program, and added nothing.

The reading gave 14 mistakes. For each of them a test or a run failed before the correction:

1. A DC that counts from the right (`LAYOUT_RTL`) gave rectangles with the left side on the right, which the rules take for empty.
   The texts counted as checked. The letters of a text are not turned around in such a window, so their places are only used when
   the text begins with a letter and ends with a letter or a number. `sample-planted.exe mirrored` is a test for this.
   `DrawState` lends the callback a bitmap for a disabled text, and that lies at the other end too.
2. The same with the top and the bottom when y points upwards.
3. `DrawText` with `DT_TABSTOP` has the width of the tabs in the bits of four other flags. A width of 4 looked like `DT_CALCRECT`.
4. `ExtTextOutA` with its own advances.
5. A buffer as large as the window with a moved origin.
6. `GetDpiForWindow` goes by the window and not by the thread, and gives 0 for no window.
7. `GetDpiForMonitor` gives the scale only for `MDT_EFFECTIVE_DPI`.
8. `CW_USEDEFAULT` with `WS_EX_MDICHILD` and without `WS_CHILD`. This came with the sizes of windows above.
9. A finding that was there at 100% too in one step hid the same finding as a problem in a later step.
10. Line breaks and control characters of a program in the messages of the text report.
11. A message was cut off after 511 bytes, also in the middle of a letter.
12. No word about pictures that could not be written.
13. "There is no element with this name" was also the answer when the search took more than 10 seconds.
14. The reason why a program could not be put into a job was asked for too late. `program_tests.cpp` has
    tests for these two. It makes the search slow and has Windows refuse the job.

The README had one mistake: at a fake scale the size of WPF, Qt and similar windows is not checked either. The commands, the
warnings, the exit codes and the names of the pictures in it are those of the program.

Of 20 changes on purpose to the new lines, 3 stay unnoticed in Wine: the ends of a Hebrew text, whose letters have about the same
space on both sides, the advances of bytes with a multi-byte code page, and the scale of a window of another program.

All of this ran only in Wine at first. On Windows it passes too, see "The first run on Windows for version 0.9.8".

I read the parts about windows from right to left and about the sizes of windows a second time on the same day. That gave one
more mistake and three limits:

- A program that draws its own scroll bar pushes the one of the list out of sight. When that one is on the left, the list was
  reported as sticking out. The test failed before.
- A window that answers `WM_GETMINMAXINFO` itself, without the default window procedure, gets the real work area when it is
  maximized. Many programs do this to set a least size. It is in the README now.
- In a mirrored window, Wine gives the places of the items of a menu bar as if it were not mirrored, and the rule for menu bars
  fitted that. Windows gives the true places. The rule follows Windows now, and Wine is left out of this test.
- GDI+ text in a mirrored window is not tested. Wine draws it at another height than in a normal window.

## Tenth sample, only in Wine: the rule

Written on 31 December 2026 before any of these programs was run. It is for version 0.9.8 as it is on the branch, because the
test on Windows cannot run. Wine draws and measures some things differently, so nothing here counts for the table in the README.

1. The list is the page of all programs on [PortableApps.com](https://portableapps.com/apps) on 31 December 2026, 529 of them.
   A program is left out if the page or its package does not call it open source, if a program with its name is in Scoop Extras,
   or if one is in the list of the fifth sample or in winget with a download on GitHub. The earlier samples came from there or
   from GitHub. I also left out by hand those that an earlier run had under another name.
2. Nothing is run at this point. Downloads over 70 MB are left out. The main program has to be a program with windows, must not
   ask for administrator rights, and its manifest has to say that it is DPI aware. The toolkits that are left out are those of
   "Third sample: the rule", point 3, and Gecko.
3. That gives 12 programs, and all of them run. Ten are 32-bit. Nothing takes the place of a program that does not start.
4. Each runs in Wine 9.0 at a fake 125%, 150% and 175% on a display at 100%, and at a fake 150% on a display at 150%, where Wine
   itself gives the real sizes. The first window is checked. In a run of its own the window is checked again after the first of
   "Settings", "Options" and "Preferences", and in another one after "About". Wine has no UI Automation, so `--press` gets a
   substitute for these runs that looks for a menu item or a button that begins with the name. It is not in this repository.
5. Every problem is looked at in its picture. It counts as wrong when no part of a letter is missing or hidden, the two controls
   do not lie on each other, or the window fits, and also when the picture does not settle it. The same report at two scales
   counts twice, as before. A warning that rsScaled disturbs the program is checked by starting it by hand.
6. A wrong report, a crash or a missed text gets a test that fails before it is corrected. What Windows may do differently is
   marked "not verified on Windows" here.
7. A rule may only be changed after all reports of the first run have been counted.

### The result

Eight of the 12 programs drew text that can be checked in their first window. One more showed only its start picture, with one
text. Two opened no window, and one needs a DLL that Wine does not have. All three did the same without rsScaled. In three of the
nine the first window was a message, because Wine has no sound device or because the program asked for something first.

- 16 reports in two programs, 11 on the display at 100% and five on the one at 150%. None was there at 100%, and none is wrong.
  Nobody got a warning that rsScaled disturbs the program.
- Six of the 16 are about two empty fields that are too low for their font, so a picture cannot settle them. I put a text into both on the
  display at 150%, and the lower ends of its letters were missing. The labels beside them are cut off in the same way.
- Three are about one row of a link. I made the link higher on the display at 150%, and the row appeared. That was in Wine without the
  font Tahoma. With it the link fits, and rsScaled reports nothing.
- The fake 150% on the display at 100% and the run on the display at 150% gave the same reports.
- "Options" opened a window in one program, and "About" in three. They had no reports.
- I looked at the windows of six programs on the display at 150% for something that rsScaled had missed, and saw nothing.

This is a small sample. Few of these programs have many texts in their first window, and only three have more than four.

The runs showed two mistakes in what the report says about a program that ends. Both have a test that failed before:

- After a step from `--press`, the start without rsScaled did not take the step. So the report said that the program opens a
  window without rsScaled. `sample-clean.exe quit` in `tests/samples.ps1` is the test. In Wine I ran the same start by hand,
  with a substitute for UI Automation. On Windows the test passes.
- An exit code of -1 was called a crash, because it is above 0xC0000000 without its sign. The limit is 0xF0000000 now, and
  `program_tests.cpp` has four codes. On Windows the test passes.

Beyond the rule I gave the program with the start picture a `--settle` of 9000, and its next window was checked. The README says
that now.

`draw_tests.cpp` needs the font Tahoma. In Wine that is a package of its own, `fonts-wine` on Ubuntu.

## The first run on Windows for version 0.9.8

On 31 December 2026. Five of the six test programs failed, for these reasons:

- A window with a place but no size. Windows keeps the place. The size goes from there to the right and lower end that the
  window would have at a place of Windows' own choice, which is a little further away for each new window. The probe took the
  program's place away. Now it leaves such a window alone, so it is as high as with the taskbar of the display.
- The menu bar of a mirrored window that a program draws itself, as described above.
- Two tests were wrong. One compared windows that Windows puts a little further to the right each time. The other did not wait
  until Windows had ended a program.

With these corrections the test passes: the test programs, the package away from the build folder, the sizes of controls at
three scales, and the samples at the real scale, at a fake one, and on a display at 150%.

## First round of the last review

On 31 December 2026: all of `src`, the action, both workflows, and the README against the program. For the parts of the probe
that watch the drawing and fake the scale I relied on the two readings above and looked only at what they load. The question was
what happens with broken or hostile input, and whether rsScaled can hurt a file or a computer. Seven corrections, all in the
CHANGELOG for version 0.9.8:

- `--json notes.txt` replaced the file, whatever was in it. The same went for `100-0.tsv` in the folder for `--keep`.
- `readSnapshot` took windows without a parent, in each other or in themselves. 48,000 pairs of damaged snapshots, made at
  random from nine real ones, were read with the address and undefined behaviour checks of GCC. Before the correction this
  crashed at once. After it, about 9,200 pairs were still readable and were judged, without a finding.
- Rectangles as large as an `int` allows made sums overflow.
- Batch files, exceptions, and the two ways to a library in the wrong folder.

What I looked at and left as it is:

- A program that is named without its path. Windows chooses which one that is, and may take one from the current folder. The user
  names the program, so the README says how Windows looks for it. The other program that rsScaled starts, `rsscaled-load32.exe`,
  has its full path. The action starts `cmake` by name. I took it for safe here, and changed it in version 0.9.11, see below.
- Pictures replace pictures of the same name.
- The display changes only on a GitHub-hosted runner. rsScaled ends only programs that it started. It writes to no registry key, and
  deletes only its own two files in the folder for temporary files.
- Both workflows can only read the repository, and use no secrets. A pull request runs only the test on Linux.
  `actions/checkout@v4` and `upload-artifact@v4` ask for Node.js 20, and GitHub runs them with 24 and a warning.

## Second round of the last review

On 31 December 2026: all of the source once more, this time with `draw_watch.cpp` and `fake_scale.cpp` from the first line to the
last, then the action, both workflows and the commands in the README. The question was the same as in the first round. It had
findings, so it does not count either. They are in the CHANGELOG for version 0.9.9. How each one was shown:

- `DrawText` with lines that are 0 units high: `probe_tests.cpp` drew with random numbers, and the probe divided by zero in Wine.
  Windows says 0 too when the text is turned by a quarter.
- Wrong lengths: 25 calls, each in a process of its own, once without the probe and once with it. Windows survives 12 of them. In
  Wine the old probe broke four that work without it. On Windows a first correction still broke two.
- Pictures of a program that hangs: `PrintWindow` did not return on Windows within ten seconds. In Wine it returns.
- The file for `--json` that the program under test writes itself: replaced on Windows before the correction.
- Names of classes in the report, failed calls to `BeginPaint` and functions that cannot be replaced: a test each, which failed
  before.
- A call to GDI+ with a place that is no number took all of the memory in Wine. I did not see what the old probe does on Windows.

What I suspected and could not show:

- A window that answers after the probe has stopped waiting could write into memory that has another use by then. For the two messages
  with a place for the answer, neither Windows nor Wine did that.
- Windows writes the font for icon titles in full, whatever size it is told. So the fake answer may do the same.
- A copy of GDI+ that a program loads by its full path is not found by name on Windows, so its texts are not seen. This stays as
  it is and is in the README.

The random calls are a test now, 20 times 150 of them. What Windows survives has to work with the probe.

## Third round of the last review

On 31 December 2026: all of the source again, the action, both workflows and the commands in the README, with a closer look at what
version 0.9.9 had changed. It had findings, so it does not count. They are in the CHANGELOG for version 0.9.10. How each one was shown:

- Commands for the runner: the code of the runner looks for `##[` anywhere in a line, and leaves out spaces before `::`. The core test
  puts both into every text that a program can choose. 20,000 made-up pairs of snapshots showed the same.
- The last error: `probe_tests.cpp` writes down the last error and the current position after 9 kinds of calls, with three fonts, into a
  window and a bitmap, once without the probe. In Wine one of 96 lines was different before the correction.
- `DrawStateW` with -1: the test for wrong lengths has it now, and one more kind of number for the other calls. In Wine the old probe broke it.
- The number that got too large: the made-up snapshots again, with a compiler that watches for it.
- Long titles: a core test, which failed before.

What I suspected and could not show: with two copies of GDI+ in one program, the probe replaced a function in one and could ask the other
about the font. In Wine both names lead to the same copy. It takes the same one for both now.

## The action builds in another folder

On 31 December 2026, version 0.9.11. The step that builds rsScaled ran in the folder of the repository that uses the action. It goes to
the runner's folder for temporary files first now. The workflow `ci` puts files called `cmake`, `cmake.exe`, `cmake.cmd` and `cmake.ps1`
into the folder before it tries the action. Each leaves a mark when it runs, and none may be there afterwards. The path of the
program and the name of the report count from the folder of the repository as before, and the workflow looks for that too.

On Windows Server 2025 the step was not affected before either. In that folder PowerShell started the `cmake.exe` of the runner by name,
and none of the four files left a mark. The change stays, because the build does not depend on that any more.

## Fourth round of the last review

On 31 December 2026: all of `src`, the action, both workflows and the README against the program, first by reading. It had findings, so it
does not count. Then a program of my own that behaves badly, in Wine and in 12 ways: 30,000 texts in one go, windows that are made, moved
into each other and destroyed all the time, titles with commands for the runner, wrong answers to questions about its text, a
snapshot that it overwrites itself, 3,000 windows in each other, 60 large ones, one of 30000x30000 pixels, and a few more.

- 60 windows took 4 GB in Wine, and the one large window ended the X server, because rsScaled kept each picture up to seven
  times. `program_tests.cpp` measures the memory now. It failed before the correction with 1.3 and 2.2 GB, and 0.4 GB are left.
- The comparison of two areas could get too large for an `int` in `main.cpp`. No window of Windows is that large, so this is
  corrected without a test. It is in version 0.9.11.

What gave no finding: 40,000 made-up pairs of snapshots with the address and undefined behaviour checks of GCC, of which about 10,000
were readable, together with made-up windows, pictures and options, and a look at every line of the report for commands. 80
more seeds of the random calls in Wine. The last error after 224 calls with and without a fake scale in Wine. A snapshot with 20,000 texts
is judged in three seconds.

What I looked at and left as it is:

- The program with 3,000 windows in each other did not finish within 95 seconds in Wine. Windows does not allow that many.
- `--pictures` saves one picture for each problem, however many there are.

## The package on another machine

Since version 0.9.9 the workflow `ci` has a job that does not build rsScaled. It fetches the package from the other job, looks at its
list of files, and runs it on two programs of Windows. Beside `rsscaled.exe` lies a harmless `dwmapi.dll` that leaves an empty file when it is
loaded. An ordinary program in the same folder loads it, `rsscaled.exe` does not. The source is in `tests/planted`, and it is
in no package.

## The action in another repository

On 31 December 2026: [rsScaled-example](https://github.com/Revengesuzuki/rsScaled-example) builds a small settings window twice, once with a
label that does not grow. The action ran there with version 0.9.9 at the real scale, at 125% and 150%. It gave 0 for the good
program and 1 for the other, with the label at both scales. The same with version 0.9.11.

## Fifth round of the last review

On 31 December 2026: all of `src`, the action, both workflows and the README, with a closer look at what versions 0.9.11 and 0.9.12 had
changed. It had findings, so it does not count. They are in the CHANGELOG for version 0.9.13. How each one was shown, first with the old
program and then with the new one:

- Stopped in the middle: `tests/stop.cpp` sends Ctrl+Break. On Windows the display stayed at 144 DPI and one file was left. In Wine the
  handler of a program is not called, so this is tested on Windows only.
- Memory: 4,000 buttons on one place, `tests/rude.cpp stack`. On Windows the old program took 9.5 GB, in Wine it was ended by the system.
- Pictures that grow while they are taken: `program_tests.cpp`, 995 MB in Wine before and 439 MB after.
- `--pictures` over notes with the name of a picture, line breaks in options: by hand in Wine, and in `tests/harmless.ps1` now.
- The probe asked for the class of a window for every pair of windows, with a regular expression each time. 9,900 buttons took minutes.

## Sixth round, the code of version 1.0.0

On 31 December 2026: `measure`, `judgeChange`, `keptSizes`, the reports and the action, all that `--change` brought. Two findings, both in the
CHANGELOG for 1.0.1. They wait in the branch `sixth-review` until 1.0.0 is out, because its package is built from the code before them.
The test for the first one is `changing()` in `core_tests.cpp`: a text that lost 5 of 100 px after a start and 50 after the change was
left out, on the way there and on the way back.

How often `--change` is wrong: `tests/following.ps1` runs `samples/following.cpp`, which follows the scale in 14 ways that programs use, and has
nothing wrong. New places counted from 100%, from the places of before, or measured from the texts; owner-drawn buttons; the first kind
of per-monitor awareness; wrapped and mirrored texts; a scrolled panel; tabs, lists and a toolbar; texts painted with GDI and GDI+; a program that
follows a second later; one that throws its controls away; a dialog that Windows lays out. On Windows Server 2025 at 125%, 150% and 175%,
there and back: 84 looks, 468 texts, no false alarm. It did find an edit field that was a few pixels under a scroll bar after a start, which was
a mistake in the sample.

These are 14 small programs that I wrote myself, so this says little about large ones. Programs of others are still not tried.

Two more corrections on the same day, both for false alarms that the samples for 2.0.0 brought up:

- **A button in a mirrored window.** The places of its text were 55 px too far to the right. Windows draws all buttons of a thread into one bitmap, which is
  as wide as the widest of them, and a mirrored one counts from its own right edge. The probe took that edge for the one of the button. A test in
  `draw_tests.cpp` has a bitmap that is 55 px wider than its window and gave the same 55 px before the correction.
- **A property sheet at a fake scale.** The newer controls make the font of the pages for the scale of the window, which they learn inside Windows, so the
  pages stayed as large as at 100% and their texts did not. A list of the calls on Windows Server 2025 showed that. The older controls ask `GetDeviceCaps` and were right.
  The probe replaces `PropertySheet` now to know when this font is made, also when a program loads the controls later, as MFC does.
  `fake_tests.cpp` has two sheets for both versions of the controls at 120, 144 and 168 DPI.

## What rsScaled does to a computer

`tests/harmless.ps1` runs in the job `harmless` of the workflow `ci`, on a machine that did not build the package. It compares the files,
their contents and their rights in the project, its `.git` folder, the home folder and the folder for temporary files, and the settings
of the user, before and after. It looks at the programs that rsScaled starts and at its network connections, puts programs and libraries
with well-known names into the current folder, tries folders that are read only, links, files that exist, texts with commands for a
runner, and 14 programs that behave badly.

What it showed on 31 December 2026, on Windows Server 2025 with the package of version 0.9.13:

- Project, `.git` folder and home folder as before, no file and no key with the name of rsScaled, no network connection while it ran.
  It started the program under test and `rsscaled-load32.exe`, nothing else. No planted program or library ran.
- Where rsScaled does not take the machine for a runner, as at a desk, the settings of the display, the desktop and the console are as
  before. On a runner it changes the screen. The size and the scale are the first ones again afterwards, but Windows keeps entries about
  the display under `GraphicsDrivers\ScaleFactors` and `Control Panel\Desktop\PerMonitorSettings`. rsScaled leaves them alone.
- All 14 programs that behave badly came to an end, in 59 seconds at most, with less than 1 GB and with no program left.
- Stopped with Ctrl+Break the scale, the size, the console and the folder for temporary files are as before. Ended by force, the program
  under test is gone too, but the scale stays, and so can a file in the folder for temporary files. Nothing can prevent that from inside.

With the code for 3.0.0 (run 111 of `ci`) a WPF program is looked at too. For it the project, the `.git` folder and the home folder were as before, with no key or file of rsScaled
and no network connection. One line of that run was wrong: `wsl.exe` seemed to be started by rsScaled. Its code starts two programs, the one under test and `rsscaled-load32.exe`, and
Windows gives the number of a program that has ended to the next one. The test asked only for the number. It looks at the time now, and names what another program
started with the same number. Run 114 is green and shows that this happens: another program got the number of `rsscaled.exe` 70 seconds after its end and started something. For
`wsl.exe` in run 111 the time was not written down, so there it is the likely reason and not a proven one. The branches `sixth-review` and `longer-texts` have the
same test now. Run 115 for the first and run 116 for the second are green in all jobs.

Not tried: other versions of Windows, a cancelled workflow, a full disk, and the actions of GitHub that `action.yml` uses.

## Versions

Decided by the owner on 31 December 2026: no jump from 0.x to 3.0.0. Each of 1.0.0, 2.0.0 and 3.0.0 comes with one large new thing that
people who use rsScaled notice. Corrections get a small number. Each needs the tests, a review without a finding, and `harmless` with the
new code. When the time is not enough, the rest stays undone.

**1.0.0: the scale changes while the program runs.** Until now rsScaled only starts programs at a scale. People also move a window from the
laptop to a monitor, or dock the laptop, and Windows then tells the running program its new scale with `WM_DPICHANGED`. Programs forget
parts of that: a font grows and its button does not, a dialog that opens later takes the scale from the start of the program. A start at
150% shows none of this. With `--change` rsScaled starts the program at 100%, changes the display, looks, presses the names, changes the
display back and looks again. Only what a start at the same scale does not show counts. It needs a real display that changes, so it
works on a runner and not at a desk.

How it is tried: `samples/changing.cpp` follows the scale while it runs, with a window, a second one and a dialog that Windows lays out
itself. The clean one gives nothing at 150%. The planted one forgets the size of a button, the font of a label, and the scale for a window
that opens later. A start at 150% finds none of the three, `--change` finds all of them, and what they do to the way back. The old samples do
not listen to the message at all, and 30 of 30 texts kept their size. I have not run it on programs of others, so I do not know how
often it is wrong there.

**2.0.0: longer texts, as after a translation.** Chosen on 31 December 2026 from the three candidates below. Reasons:

- It finds what nothing in rsScaled finds now, with the rules that have been measured. The texts grow instead of the scale.
- It works at a desk with real sizes, because the display stays at 100%. `--change` and the real scale need a runner.
- Microsoft describes the test under [pseudolocalization](https://learn.microsoft.com/globalization/methodology/pseudolocalization) and names 40% for English. Its
  tools change the resources before the build. Here the finished program is enough.

How it works: the probe gives out another copy when the program loads a dialog or a block of strings. `src/longer.cpp` makes that copy and knows nothing
about Windows, so its reader is tested with damaged data on Linux. The probe writes down each text before and after. The snapshot is
read with the texts of before, so every control has the same name in both starts. `samples/translated.cpp` has three planted places without
room. Only what comes from the resources grows. To lengthen a text when a control gets it would reach more programs, and be wrong for all that measure
their text first and then make the control as large as that.

It is in the branch `longer-texts` and stays there until 1.0.0 is out.

What the runs on Windows Server 2025 showed on 31 December 2026:

- Run 100 of `ci` with `windows` and `action`: all three planted places are found and the clean sample has nothing, built for 64 bits at a real and a fake
  scale and for 32 bits at a fake one. Pressing by name works with longer names too. In the job `harmless` the project, the `.git` folder and the
  home folder were as before, with no file and no key of rsScaled, no network connection, and no program that should not start. One line was wrong because of the
  test: it ran `sample-clean32` with `--change`, a sample that does not follow a change on purpose, and expected nothing to be found. The line uses
  `changing-clean32` now.
- **The strings were never longer on Windows.** That run did not show it, because no test asked which texts stayed as they were. Only dialogs got longer.
  `LoadString` finds its text there without the functions that the probe had replaced, and in Wine it uses them. The probe replaces `LoadString`
  itself now, and `samples.ps1` fails when a text of `translated` stays as it is.

How often it is wrong: `tests/growing.ps1` runs `samples/growing.cpp`, whose texts have room to grow in 22 ways, and which has nothing wrong. Dialogs of both forms,
one that the program copies itself, a property sheet, controls as large as their texts, texts that wrap, are painted, scroll, are put
together from two or filled in, lists, tabs and toolbars, `LoadStringA`, a library for a language, and Russian, Greek, Japanese, Arabic, Hindi and
Thai. For 64 and for 32 bits, with 40%: 290 texts, no false alarm (run 103). It brought up:

- A program that loads one library for each language after the other got the texts of the first one for all. The probe knew a text by its place in memory,
  and the next library often gets the same place. It goes by the contents now.
- Texts of Windows got longer when a program opened a library of Windows only as a file.
- Japanese texts with a digit were taken for names that nobody translates.
- A text that a program puts together from two was listed as not longer.

MFC, 64 and 32 bits, static: `samples/mfc.cpp` has a dialog and a property sheet, with texts from `CString::LoadString`, `CString::Format` and
`AfxFormatString1`. All got longer, the one with room had nothing, and the one without room was found. MFC as a library of its own gives the same (run 117 of `ci`).
Run 106 of `ci` was green in all jobs, `harmless` too. Another look at the code of `--longer` from start to end found nothing.

**Programs of others.** On 31 December 2026, in Wine 9 on a machine that nobody else sees, so no log names them. Nine programs for 64 bits that take their
texts from their resources, six of them small ones that come with Wine: 166 texts, 21 reported. I looked at the picture of each, and all 21 are cut off. Eleven more
gave 2 with the reason, that no text got longer. Not tried: programs of others on Windows itself, those for 32 bits, and what they show only after a click, because
`--press` does not work in Wine.

The samples are small programs that I wrote myself. Two things that the count found were older than `--longer`
and are corrected in 1.0.1, see the sixth round.

**3.0.0: programs that draw their texts themselves, first WPF.** Chosen on 31 December 2026 after a trial, which is in the branch `self-drawn` as
`tests/elements.cpp`, `samples/wpf.cs` and `tests/qt_trial.py`. For these programs rsScaled knows nothing but the size of the window, so the result is always 2.
A hook for DirectWrite would reach few of them, because most draw with a library of their own. UI Automation reaches all, from outside, and
`--press` uses it already. What it told at 100% and at 150%:

| | WPF | Qt |
| --- | --- | --- |
| Place of a text | yes | yes |
| Text wider than its button, check box or label | yes, it gives the size of the whole text: 144 px in a button of 60 | no, only the size of the control |
| Text cut off by its cell in a grid | only the size of the whole text, not that it is cut | - |
| Text without enough height of its own | no | only the height of the control |
| Text under another control, or past the edge of the window | yes | yes, by the size of the control |

What is to be done: turn the elements into the windows and texts of a snapshot, so that the same rules judge them, and compare with 100% as before.
Where the size of the text is not known, as in Qt, the report has to say that cut text is not checked, and the result stays 2. For
a text cut off by a cell of a grid the picture may tell: the letters end before the place that UI Automation gives. Not tried.
WPF makes everything larger by the same factor, 1.5 for each number in the trial. So its windows go wrong less often than those of Win32, mostly
when the screen is too small. When this finds nothing that somebody would want to know, the pages of windows with tabs are the
next choice: smaller, and safe.

How it works since 31 December 2026: `src/inside.cpp` asks UI Automation for all elements of a window at once, for 20 seconds at most, and leaves out
what somebody typed. `src/elements.cpp` makes windows and texts of a snapshot from them and knows nothing about Windows. Only for WPF and only at a real scale, because a
fake one does not reach these programs. `--keep` writes the elements into the file, so `replay` can judge them again.

First run of `samples/backup.cs` on Windows Server 2025 (run 102, 125%, 150% and 175%): a window that is as large as the screen allows, which has less room for
the same things at 150%. The planted one has a column with a rest of the width, and buttons that lie on a column that is too tall. rsScaled found the button that is
cut off, the labels under a field and under a text, the check box under the buttons, and the texts below the window. In the clean one it found a text without room at 150%,
and that was a mistake in the sample. So WPF windows do go wrong at another scale, mostly when their size comes from the screen.
How often it is wrong: `tests/wpf.ps1` runs `samples/roomy.cs`, which has nothing wrong. At 125%, 150% and 175% on Windows Server 2025 (run 111 of `ci`):
WPF of .NET Framework laid out in 18 ways, six windows with the newest .NET of the machine, and seven that follow the scale of the display, with `--change`. 159 looks and no
false alarm. The texts are 22,725, but 21,000 of them come from two windows that are only there to be large. The planted bugs are found with both kinds of .NET.

Corrected on the way, all before a release:

- The texts on the page of a tab were called cut off at 100%, because UI Automation puts the page into the tab, which is only as large as its caption.
- A window with more than 5,000 elements lost its scroll bars, which come last, so everything that scrolls was called cut off. And nothing said that a part was left out.
  Now the scroll viewer itself is asked whether it scrolls, the report says that not all was checked, and the result is 2. That also covers a viewer that hides its bars.
- What is in lists, trees and tables is not read any more, because nothing in it is judged.

A window with 8,000 texts takes 77 seconds for four starts and the looks without rsScaled. For Qt and the others that draw themselves the report says now that text that is cut off was not checked,
and the result stays 2.

Corrected after another review on the same day, whose first finding was that WPF inside a window of Windows Forms or Win32 was left out without a word, with 0 as the result:

- Such a part is looked at now, and where that cannot be done, at a fake scale or for a browser, the report says so and the result is 2. `samples/hosted.cs` has WPF
  in Windows Forms with its own control and as a plain window, and Windows Forms in WPF. The planted one keeps its width at every scale and is found.
- The places that UI Automation gives are rounded sums, and the rules took them for outlines of letters. `tests/rounding.cpp` makes windows by chance, makes everything larger by the same
  factor and rounds. Before the corrections 12,000 looks gave 3,377 false alarms, after them 44. These windows have far more controls that lie on each other
  or stick out than real ones. The test runs with the others and fails above 120.
- A control that says it scrolls but is no scroll viewer, and a page that touches its tab.

Run 120 of `ci` has all of this and is green in every job, `harmless` and the action too: 204 looks, 23,022 texts, no false alarm, also with the newest .NET that follows a change of the scale.

In lists, trees and tables nothing is checked, because they scroll. A text that is too wide for its own place in a grid is only seen when it reaches the next one. A text
that a program draws without an element is not seen at all. A program that takes the scale only when it starts, as most with WPF do, gives 2 with `--change`.

Review of `src/elements.cpp`, `src/inside.cpp` and what the rules make of them: the round on 31 December 2026 found the points above. One round over the corrected code
found nothing, and the next one found the points above, so the count started again. After the last correction two rounds found nothing. The first gave 6,000 windows with elements by chance,
damaged ones too, to the code with the sanitizers of GCC: no error, and the file of `--keep` gives the same as the look itself. In 13,800 windows a button kept its width while its
text grew, and all were reported. The second read each rule once more with the elements in mind. Both were on the same day and by the same reader as the corrections.

These are samples of my own. Not tried: programs of others. That needs Windows, and the logs of the machines that cost nothing are public.

The candidates as they were written down first:

- Longer texts, as after a translation. The rules would be the same, and the texts would grow instead of the scale.
- Looking at every page of a window with tabs without naming them. Pressing other things by itself is out of the question, because
  nobody knows what a button does.
- DirectWrite, the largest gap in the list of limits.

## The last round

On 1 January 2027 the owner decided: all known faults are corrected together in 3.1.0, nothing new is added, and what another look
at the code finds may become 3.2.0. Then the project is finished.

The 3.1 list had no fault of the code in it that can be corrected, only trials and two limits, see below. Nobody had opened an issue.
Reading the code from start to end once more gave the points in the CHANGELOG. The tests for them are in `core_tests.cpp` (`otherMonitors`,
`scaleSeen`, `optionLimits`), `program_tests.cpp` (names), `samples.ps1` (`fails=`) and in the workflow `ci` (the folder for temporary files,
a second copy of the action, a word that is neither true nor false).

Version 3.0.0 says "nothing found" about the sample `fails=`, which opens a window with an error only while rsScaled looks. 3.1.0 gives the warning and 2.

The workflow `field` is deleted. It printed the names of the programs it ran, their reports and their pictures, and everything that a workflow
writes in a public repository can be read by anybody. The sections above that tell of field runs are about runs from before the repository was public.

## What stays as it is

These are limits and not faults, or they need something that is not there:

1. WPF, `--change` and `--longer` on programs of others on Windows itself. That needs a Windows machine whose log nobody else can read. In Wine
   `--longer` is tried, see Versions.
2. The boxes of check boxes and the other parts of the theme can have the wrong size at a fake scale that the display does
   not have. Nothing in the program can change that. A table with the real sizes would have to be kept for every version of Windows.
3. A maximized window at a fake 125% is 12 px too high. Windows does not take the smaller size there.
4. DirectWrite, Qt, browsers, menus, and pages that nobody names with `--press`. Each would be something new.
5. Not tried: a desk with two monitors, other versions of Windows, ARM, a cancelled workflow, a full disk.

## Limits to state in the README

Programs that draw their own interface, except WPF at the real scale, programs that need administrator rights, scales above what the runner's screen allows, macOS and Linux.

## The repository is public

Since 31 December 2026. Runners of GitHub for public repositories cost nothing, and only those are used.
