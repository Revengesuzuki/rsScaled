# rsScaled plan

Working document, last changed 25 December 2026. Next: the 3 January row. Deadline 25 January 2027.

## What it does

Starts a Windows program at several display scales, reads its controls, and reports text that is cut, controls that overlap, and windows that do not fit the screen. Each finding comes with the measured numbers and a picture. A command line tool and a GitHub Action, C++20 and CMake.

## What the experiment showed

Everything below ran on `windows-latest` unless it says otherwise. The code is in `experiment/`.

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

Cut text is found by watching the program draw it. The probe hooks `DrawTextW` and `DrawTextExW`, asks Windows how much room the same call needs, and compares that with the room it was given. Reading the font from outside does not work for Windows Forms: `WM_GETFONT` gives nothing for controls that paint themselves, and the first attempt measured the wrong font because of it. On six Win32 programs under Wine at 150% this gave no false alarm.

Known gaps:

- Only text drawn with GDI `DrawText` is seen. `ExtTextOut`, GDI+ and DirectWrite (WPF, Avalonia, WinUI, Qt) are not.
- Text hidden behind a neighbouring control is missed. One known label was cut that way and was not reported.
- A see-through control repaints its parent's text. That text is skipped, otherwise it is a false alarm.
- "Outside its parent" reported the same 8 px in a fixed and an unfixed version. It is probably a false alarm and needs a look.

## Decisions

1. Two ways to scale. `real` changes the display scale and is allowed only on a CI runner. `fake` uses the hooks, needs no setting, and is what a developer runs at home. Reports say which one was used.
2. A fake run is trusted only for toolkits where it matched the real one in our own tests. Elsewhere the result is "not checked", never "passed".
3. Compare with 100%. A problem that is also there at 100% is listed separately and does not fail the run by default.
4. Exit codes: 0 nothing found, 1 problem found, 2 could not check.
5. A window that is larger than the work area is a problem. A window that would fit but opens partly outside is a note.
6. DPI-unaware programs are stretched by Windows, so their text is not checked. Only the window size against the screen is.
7. Cut text comes from the draw calls, in both modes. Toolkits that do not draw with GDI are "not checked" for cut text until there is a tested way. Window size is checked for all of them.
8. A run can press named elements first (a button, then a tab), through UI Automation, because the first window is often not the interesting one.
9. MinHook (BSD-2-Clause) for the hooks, with its license file kept.

## Schedule

| Until | Work | Done when |
| --- | --- | --- |
| 28 December | Find cut text on real Windows with public before/after versions | Done on 25 December, two bugs in two projects |
| 3 January | CMake project, `real` mode, Win32 rules, text and JSON report | Runs on the sample program with planted bugs and on a clean one |
| 10 January | First working version: `fake` mode for Win32, pictures, GitHub Action | The Action fails on the planted bugs and passes on the clean sample |
| 15 January | GDI+ and `ExtTextOut` text, text behind a neighbour, then WPF and Avalonia if there is a way that holds up | Agrees with the real scale on the samples |
| 20 January | Field test on at least 20 real programs, false alarms counted by hand | The false alarm rate is written down, rules fixed or dropped |
| 23 January | Fixes only after 21 January, then the final version | Every README statement has a test or a run behind it |

## Limits to state in the README

Programs that draw their own interface without UI Automation, 32-bit programs in the first version, programs that need administrator rights, scales above what the runner's screen allows, macOS and Linux.

## Before the repository is made public

Delete the workflow runs of `experiment`, because their logs name other projects. Remove `experiment/`.
