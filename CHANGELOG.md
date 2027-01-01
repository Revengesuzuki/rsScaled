# Changes

## 3.1.0, January 2027

Corrections only, from another review of the whole code:

- When one of the repeated starts for the comparison without rsScaled failed, everything that the other starts had shown was
  dropped, and the result could be 0 for a program that behaves differently with rsScaled. Such a start is left out now, and
  the report says so.
- On a display with a scale that somebody typed in, like 110%, the comparison of how the windows look was left out without a word.
- A window on a second monitor was measured against the first one, so a large window on a large second monitor was reported
  as too big. Tried with made-up snapshots, not at a desk with two monitors.
- `--press` gave up when a label or a group box had the name of the button beside it. It presses the button now. And it
  looks for a name for 20 seconds instead of 10, because the first search in a .NET program took longer on a busy machine.
- When nothing could be written into the folder for temporary files, rsScaled waited for a minute and said that the
  program did not answer. It says the reason now, at once.
- `--json`, `--pictures` and `--keep` with an empty value were ignored, so a workflow with a variable that is not set got no
  report and no message. An empty value is an error now.
- After a very long time without a restart Windows gives windows numbers that 64-bit and 32-bit programs see differently. Then the
  pictures of a 32-bit program were missing.
- The action: two versions of it in one job both ran the program of the first. A workflow that sets `CMAKE_GENERATOR` or flags of the
  compiler for its own build changed the build of the action too. `strict` and `change` took every word but `true` for `false`.
  It uses `actions/upload-artifact@v6`, because GitHub warned about the older one.
- Small things in the texts: "1 text checked" instead of "1 texts checked", the time in "no window within 1500 ms" was cut to whole
  seconds, and `kept-size` says the name of the element in WPF.
- The workflow `field`, which ran programs of others, is gone. Its log would name them, and the logs of this repository are public.

## 3.0.0, January 2027

- rsScaled looks into WPF windows at a real scale. It asks UI Automation for their texts, buttons and fields, and reports what is cut off by its button,
  lies under something else or is past the edge of the window. Until now it knew only the size of such a window, and the result was always 2.
  With more than 5,000 elements in a window the report says that not all of them were checked, and the result is 2.
- That also works for WPF that is a part of a window of Windows Forms or Win32.
- For Qt and other programs that draw their texts themselves the report says that text that is cut off was not checked. A browser or something else
  of this kind that is only a part of a window is named too, and the result is 2. Until now nothing was said about it.
- Fewer false alarms from rounding. A control may stick out of its container by one pixel more than before at the scales above 100%, and of several containers the
  one that cuts off the most of a text counts.

## 2.0.0, January 2027

- rsScaled can try longer texts, as a translation makes them. `--longer 40`, or `longer: 40` in the action, starts the program once more at 100%
  with 40% more letters in the texts that it takes from its resources, and reports what fits only with the texts it has now. It
  works at your desk too, and no file is changed. Texts that a program has in its code stay as they are, and the report lists them.
- The JSON report says for each start how much `longer` the texts were, and which texts were `notLonger`.

Corrections from another review of what 1.0.0 brought:

- `change` left out a text that was cut off a little at a start and much more after the change. It counts now when it has lost more than
  twice as large a part of itself as after a start, as with the other scales.
- A text on a button in a window that runs from right to left was reported as cut off, at 100% too, when the window has a wider button or
  check box. Windows draws all of them into one bitmap that is as wide as the widest, and rsScaled counted from the wrong edge.
- At a fake scale the pages of a property sheet were too small for their texts with the newer controls.
- The samples build for 32 bits with MinGW again.

## 1.0.0, 31 December 2026

- rsScaled can change the scale while the program runs, as when a window moves from a laptop to a monitor. `--change`, or `change: true`
  in the action, starts the program at 100%, changes the scale of the display, looks at the windows, presses the names, changes the scale
  back and looks once more. It reports what a start at that scale does not show, and with the new rule `kept-size` texts that did not
  follow. Only at the real scale, so only on a runner of GitHub.
- The package has a file with the SHA-256 of all others.
- The JSON report says for each scale whether it was `changed` while the program ran.

## 0.9.13, 31 December 2026

Corrections from the fifth review of the whole code, and from a test of what rsScaled does to a computer:

- When rsScaled was stopped with Ctrl+C or Ctrl+Break, a runner kept the scale it had at that moment, and a file stayed in
  the folder for temporary files. It puts everything back now and ends the program under test. If it is ended by force, it cannot do
  that.
- A program with thousands of controls on one place made it take up to 9.5 GB of memory. For each control the report lists 20 others at
  most that it overlaps, and judging a window with 10,000 controls takes seconds.
- `--pictures` replaced any file with the name of one of its pictures. It replaces only PNG pictures now. It does not write through a
  symbolic link any more, and neither does `--json`.
- An option or a file name with a line break could give commands to a runner in an error message. The action refuses a name for
  the report with a line break.
- Two buttons that overlap at 100% too are not reported as new when others lie on the same place.
- There are limits now for programs that make rsScaled wait or fill the disk: 30 seconds for the pictures of all windows, 500
  pictures for each scale, 20,000 windows or texts, and no picture when it needs a large part of the memory that is free.
- The code page of the console is the same as before when rsScaled ends.

## 0.9.12, 31 December 2026

A correction from the fourth review of the whole code:

- rsScaled kept up to seven pictures of every window of the program at once. With 60 windows of 1200x900 pixels that took 1.3 GB of
  memory in Wine, and more with larger ones. It keeps two of each now, and takes none of windows that have more than 50 million pixels
  together.

## 0.9.11, 31 December 2026

- The action builds rsScaled from the runner's folder for temporary files, and no longer from the folder of the repository that uses
  it. The files of that repository have no effect on the build any more. The path of the program and the name of the report still count
  from the folder of the repository.

## 0.9.10, 31 December 2026

Corrections from the third review of the whole code:

- On a runner the program under test could still give commands with its own texts. A runner takes `##[...]` for a command anywhere in
  a line, and `::` also when there are spaces before it. The text report writes `# #[` and `: :` there now. The JSON file has the
  text as it is.
- When a program drew something between a call that failed and the question why it failed, the answer could be lost, because the
  probe had asked Windows something in between. Now a program finds the same last error with and without rsScaled.
- A program that calls `DrawStateW` with a length of -1 for a text without an end could crash. Windows refuses that length.
- A warning about a window or a control with a very long text was cut off before it said what the difference is.
- For texts that are tens of thousands of pixels wide, the comparison with 100% could come out wrong, because a number got too large.
- When a program has two copies of GDI+, rsScaled asks the one that draws. Not seen in any program.

## 0.9.9, 31 December 2026

Corrections from the second review of the whole code:

- A program that draws text with `DrawText` while Windows says that a line is 0 units high could crash while rsScaled looked at it.
  This happens when the text is turned by a quarter, or when the program counts in units larger than a letter.
- A program that gives a wrong length for a text to a function that refuses it could crash too, because rsScaled read the text
  anyway. The same goes for a place that is no number in a call to GDI+.
- When a program stopped answering while rsScaled took its picture, rsScaled waited until the program ended. It gives up after 10
  seconds now.
- `--json` left a file alone that is not from rsScaled, but only when it was there at the start. When the program under test wrote
  a file of that name, it was replaced.
- The name of a window class and the reason why a program ended went into the report as they were. A program could use them to
  send commands to the console or to the runner.
- After a call to `BeginPaint` that failed, texts drawn into a bitmap were lost, or counted for the wrong window.
- When a Windows function could not be replaced, some of the others called an address of 0. Not seen in any program.

## 0.9.8, 31 December 2026

- A window for which the program names no size was too high at a fake scale, by 18 px at 150%, because Windows made it for
  the taskbar of the display. A maximized window was too high too, by 24 px. So text at the lower edge that is cut off at
  the real scale could be missed. Both have the real size now, with two exceptions: a maximized window at 125% stays 12 px too high, and a window for which
  the program names a place but no size stays as it was.
- A menu bar that a program draws in memory first could be reported as cut off at a fake scale. Its place is known now, and
  it is left out like the other menu bars.
- In a window that runs from right to left, as in programs for Arabic or Hebrew, most texts were counted as checked but never
  were. In my sample program rsScaled found 4 of 15 problems when I turned its window around, and one that was not there. It
  finds 14 now, and the last one does not arise in the turned window. The same goes for programs that let the y axis point upwards.
- A text with tabs of a width that the program chose was not seen, or measured with tabs of another width.
- The width of a text that a program draws with `ExtTextOutA` and its own spacing between the letters was wrong.
- A text in a buffer as large as the window was noted at the wrong place when the program had moved the origin of the buffer.
- When a text was cut off at 100% too, and only at the higher scale after a step from `--press`, the second problem was left
  out of the report.
- At a fake scale a document window inside the main window of a program could open as large as three quarters of the screen.
  Programs also got a wrong scale for windows that are not DPI aware, for windows that do not exist, and when they asked how fine
  the pixels of the monitor are.
- A list whose own scroll bar is on the left and pushed out of sight, because the program draws another one, was reported as sticking
  out of its container.
- When a program ended after a step from `--press`, the report said that it opens a window without rsScaled, as if rsScaled had
  ended it. The start without rsScaled takes the same steps now.
- A program that ends with a small negative number like -1 was said to have crashed.
- `--json` and `--keep` replaced any file with the name they were given. Now they leave a file alone that is not from rsScaled.
- A batch file is refused. Windows gives it to `cmd.exe`, which reads the arguments by other rules and could run a part of them.
- `rsscaled.exe` takes the libraries it needs from Windows only, and no longer one that lies in its own folder. The DLL in the
  program under test does the same with what it loads by name.
- A window that is its own parent in a damaged file from `--keep` made `replay`, a tool for the developer, run forever or crash.
- When memory runs out, rsScaled ends with 2, closes the program and gives a runner its display scale back.
- The report says when it could not write the pictures. A line break in the name of a control no longer breaks a line of the
  report, and a very long class name no longer makes the JSON file invalid.

## 0.9.7, 27 December 2026

- A program that asks Windows for the work area and fills it was reported as too big at a fake scale, because it was told the
  size of the taskbar at the scale of the display. It gets the taskbar of the other scale now.
- Programs that ask with the functions for ANSI text, like those made with Lazarus, got the fonts of the display's scale at a
  fake one. Their texts were listed as not checked. They grow now.
- When a program deleted the font it had from `DEFAULT_GUI_FONT`, which Windows allows, it had no such font afterwards at a
  fake scale, and its texts could get any size.
- The status bar of an MFC program was too high at a fake scale, so a cut text in it was missed.
- A menu bar that a program draws itself is no longer checked, because it keeps its size at a fake scale.
- In a text whose letters rsScaled cannot place one by one, the "&" of a shortcut letter counted as a letter. It could make
  the noted text a pixel higher than what is drawn.

## 0.9.6, 27 December 2026

- At a fake 150% the font that Windows Forms uses by itself was 17 px high instead of 16. A form that takes its size from
  that font was 1029 px wide instead of 928, and text could be reported as cut off although it fits at the real scale. The
  same goes for every program that asks Windows for `DEFAULT_GUI_FONT`.

## 0.9.5, 27 December 2026

- At a fake scale the box of a check box or an option kept its size, so the text beside it had more room than at a real
  scale, and a cut one could be missed. The arrow of a combo box, the date picker, the month, the split button and the
  slider were too small as well. This goes for programs with visual styles. All of them have the real size now.
- When a program does not start, the report no longer gives the size of the screen as 0x0.

## 0.9.4, 27 December 2026

- At a fake scale a status bar with visual styles was lower than at a real one: 33 px instead of 36 at 150%, and 38 instead
  of 43 at 175%. It has the real height now.
- Text that a program draws with GDI+ around a point, centered or to the left of it, in a strip with a fixed height, was
  noted as partly outside its room, as if it were cut off. The same goes for a fixed width without a height.

## 0.9.3, 27 December 2026

- A text of several lines was reported as cut off at the bottom when only the empty part under its last line was missing,
  and another line had a letter like "p" that reaches below the line.
- Spaces at the start of a text no longer count as a part that can be cut off. The same goes for the space behind the last
  letter when a program says itself where each letter goes.

## 0.9.2, 26 December 2026

- In a fake run on a display that is not set to 100%, the size of a program that is not DPI aware was multiplied by the
  scale twice, and so was the taskbar. A window that fits could be reported as too big.
- When a caption ends in a letter outside ASCII, like "Café", the message about the control beside it had half of that
  letter, and the JSON report was not valid UTF-8.
- When a program ended right after its start, the report did not always say what it does without rsScaled.

## 0.9.1, 26 December 2026

- At a fake scale the look of the windows is also compared on a display that is not set to 100%. The program starts once
  more for this, with rsScaled and at the scale of the display.
- When another window was in front in one start, the look was not compared at all, and a broken control could be missed.
  Now the program starts again.

## 0.9.0, 26 December 2026

- A control that breaks because of rsScaled without a message, like the red cross of Windows Forms, gives a warning, and
  with `--pictures` a picture that shows it with and without rsScaled. The result is 2 unless a problem was found. At a
  fake scale this needs a display that is set to 100%.
- A program that is slow to start no longer gets a warning because its title is still another one. A difference has to show
  in three pairs of starts now, each with more time than the one before.

## 0.8.1, 26 December 2026

- A text that a window writes itself is also reported under one of the window's own controls when the window got its
  scroll bars only at the higher scale, because it no longer fits the screen. Before, every window with a scroll bar was
  left out. Delphi programs with a large window do this.

## 0.8.0, 26 December 2026

- rsScaled starts the program once more without looking inside. If a window opens only with rsScaled or only without it,
  for example a message about an error, the report has a warning and the result is 2 unless a problem was found. Before,
  only the pictures could show that rsScaled had broken a program.
- When the program ends early or opens no window, the report says whether it does the same without rsScaled.
- A window that is too big at 100% too is no longer a problem at the higher scale when its program makes up a new class
  name on every start, as Avalonia and WPF do.

## 0.7.6, 26 December 2026

- Programs that bring their own font and draw it with GDI+ no longer break while rsScaled looks at them. With 0.7.4 and
  0.7.5 their font stopped working after a few texts, and the program showed an error or ended.
- A label that lies completely under another control is also reported when it is on a page of a tab control.

## 0.7.5, 26 December 2026

- A text that is cut off a little at 100% and much more at the higher scale is reported as a problem, with both numbers.
  Before, it was only in the list of what is there at 100% too, which does not count without `--strict`.

## 0.7.4, 26 December 2026

- The letters of text drawn with GDI+ are measured. Before, their height was a guess, and a check mark drawn as a letter
  was reported as cut off at the bottom.
- A second or later line that a Windows Forms label or button has no room for is reported, also when only the blank space
  under its letters does not fit. Windows leaves out the whole line then.
- The places of the letters are right in text that is broken inside a word or between Chinese or Japanese characters.
  Before, the whole text counted as part of its last line.

## 0.7.3, 26 December 2026

- A text that a window or a group box writes itself is reported when one of its own controls lies on it at the higher
  scale and none did at 100%. Before, only controls beside the window counted as covering its text.

## 0.7.2, 26 December 2026

- A text of nothing but spaces is no longer reported as cut off or covered, and it does not count as a checked text.
  Status bars write such texts into their empty parts.
- A line that was in sight at 100% and lies completely outside its control at the higher scale is reported. This happens
  to links that need a second line. Before, rsScaled took it for a line that is out of sight on purpose.

## 0.7.1, 26 December 2026

- A label that is in sight at 100% and lies completely outside its container or under another control at the higher
  scale is reported. Before, it was only listed as not checked, because Windows does not paint such a label.
- Text that a program draws into a bitmap and copies to its window is checked, also when that happens outside
  `WM_PAINT`. Media players do this.
- The caption of an icon or a bitmap is no longer listed as not checked. It is only a name for screen readers.

## 0.7.0, 26 December 2026

- Labels, buttons, check boxes and group boxes in the old Windows look are checked. Before, the report listed them as
  not checked.
- A label that sticks out of its container and changes its text is reported once, for the text it shows. Before, the text
  that had been there was reported too.
- Labels that are scrolled out of their panel have their own line in the report, and `notInView` in the JSON file.

## 0.6.0, 26 December 2026

- Text in windows with the style `WS_EX_COMPOSITED` is judged in the right order. Before, a label on top of an empty
  background control was reported as covered.
- A text that the program has painted over is forgotten. Before, a label that shows progress was reported once for each
  text it had shown.
- A label that is scrolled out of its panel is no longer reported as covered by what lies below the panel.
- A list whose own scroll bar is pushed exactly out of sight is no longer reported as sticking out.
- In a panel that scrolls only up and down, text and fields that are too wide for it are reported.

## 0.5.0, 25 December 2026

- Two buttons that touch by two pixels at 100% are no longer reported as a new overlap at 150% and 175%.
- The blank margin that Windows Forms adds beside a text no longer counts as a part of the text. A control on that
  margin, or on the blank space between its letters, is not reported.
- With `--strict` the problems that are there at 100% get a picture too.
- The README says which rules look at 100%, and has a measurement with programs chosen by a rule that was written first.

## 0.4.0, 25 December 2026

- 32-bit programs are checked. Before, they were refused.
- A control is only reported as covering a text when it hides a part of a letter. Before, touching the empty space
  beside the lower part of a "p" was enough. This does not apply to text drawn with GDI+.

## 0.3.0, 25 December 2026

- Reports a text that lost a single row of pixels, and one whose neighbour covers two columns of it.
- Looks at every line of a text with several lines, so a control on the blank end of a line is no longer reported.
- Menus are no longer listed as not checked at a fake scale. Windows makes room for them itself.

## 0.2.0, 25 December 2026

- Finds edit fields that are too low for their text.
- Finds text that is covered by a control further down in the order, and no longer reports text that is painted over
  the control above it.
- Reports a button, field or list that sticks out of its container by a few pixels. Before, it took a quarter of its
  size.
- Reports a line that lost its lower part when the program allows "...".
- At a fake scale, toolbars, status bars, lists and trees get the font of the higher scale.

## 0.1.0, 25 December 2026

- Finds cut and covered text, overlapping controls and windows that are too big for the screen, by comparing a program
  at 100% with higher display scales.
- Works for programs that draw text with GDI or GDI+: plain Win32, MFC, Windows Forms.
- `real` mode for runners hosted by GitHub, `fake` mode for your own computer.
- Text and JSON reports, a picture for every problem, and a GitHub Action.
