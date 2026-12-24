<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:07:08.633Z","dependsOn":[],"tier":2} -->
# Keep the game window on its own monitor when fullscreen is toggled

## Context

With more than one monitor, toggling fullscreen can move the game to a different
monitor, and the windowed size and position are wrong on any monitor whose
top-left corner is not at (0, 0). Both faults are in `SetupWindow`
(`Engine/Source/Main.cpp:595`) and the `FindMonitor` it calls (`:559`), and were
confirmed from source at `2070584bb`.

**Wrong monitor.** `FindMonitor` (`Main.cpp:556-593`) lists the monitors and
picks one by testing only the window's top-left corner (`:578`):

- The right and bottom edges count as inside, so a corner on a shared edge
  matches both neighbors, and the last match wins (`:584-588`).
- If no monitor matches, the first one listed stays selected.
- A window dragged partly past its monitor's left edge has its corner on the
  neighbor, so the neighbor is chosen even when most of the window is not there.
- A maximized window's `GetWindowRect` corner can lie outside its monitor
  ([source](https://devblogs.microsoft.com/oldnewthing/20150304-00/?p=44543)).

The fullscreen key (`Engine/Source/GameBase.cpp:129-132`) and the graphics menu
toggle (`Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp:135`) both reach this
through the main loop (`Main.cpp:418-426`).

Unmet condition: toggling fullscreen either way keeps the game on the monitor
showing most of the window.

**Wrong inset.** `Main.cpp:617-618` takes 5% of `rcMonitor.right` and
`rcMonitor.bottom`, which are positions, instead of the width and height. With
two 1920-wide monitors side by side, the right one gets twice the intended
horizontal inset. A monitor left of or above the primary has coordinates that
can be negative
([source](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-monitorinfo)),
which gives a zero or negative inset.

Unmet condition: the same proportional inset on every monitor, wherever it sits.

Both faults were found by reading the code; the evidence records no reproducing
run.

## Design

Recommended:

- Once the window exists, get the monitor from `MonitorFromWindow` with
  `MONITOR_DEFAULTTONEAREST` and its rectangle from `GetMonitorInfo`, as the
  agent resize command already does
  (`Engine/Source/Agent/AgentCommandsClientGeneric.cpp:320-323`). For a
  minimized window this uses the rectangle from before it was minimized
  ([source](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-monitorfromwindow)).
- On the first call `sHwnd` is null (`Main.cpp:261` runs before `CreateWindow`
  at `:265`). Select the primary monitor by its origin point, with
  `MonitorFromPoint` at (0, 0) and `MONITOR_DEFAULTTOPRIMARY`. Do not pass a
  null window to `MonitorFromWindow`: no documentation was found that defines
  the result.
- Compute the insets from `right - left` and `bottom - top`, keeping the 5% and
  the rounding to a multiple of 8.

This makes the monitor listing unnecessary. Remove `FindMonitor`, its
declaration, `siMonitorCount`, `sbUseCurrentRectangle` and `sHmonitor`, and make
the monitor information a local of `SetupWindow`, its only remaining user. The
debug list of monitors goes too; `SetupWindow` still logs the chosen window
rectangle.

Two Windows behaviors were not checked against documentation when this Plan was
written. Check them with `/verify-external-claims` before editing:

- `MonitorFromWindow` picks the monitor with the largest overlap with the
  window.
- The right and bottom of `rcMonitor` are exclusive, so `right - left` is the
  width.

## Critical files

- `Engine/Source/Main.cpp`

## In scope

- `Main.cpp:43-44`, `:58` and `:556-593`: `FindMonitor` and its file-level
  state.
- `SetupWindow` (`Main.cpp:595-650`): only the monitor selection at `:606`, the
  uses of `sMonitorInfo`, and the insets at `:617-618`.

## Out of scope

- The order in which fullscreen preferences apply (`WantedFullscreen`), and the
  saved preference.
- Remembering the window's position or size across toggles or launches.
- Agent commands, including the resize command cited above.
- ModelViewer, which creates its own window.

## Acceptance criteria

- BrokenEngineSandbox client builds.
- With one monitor at (0, 0), the windowed and fullscreen rectangles, including
  under `--windowed WxH`, are the same as before. The `Set ... window` log line
  shows them, and the harness `fullscreen` command toggles both ways.
- On a computer with two displays:
  1. Start the game windowed on one display and drag it partly past the edge
     shared with the other, keeping most of it on the first. Toggle fullscreen
     on and off. Both times the game stays on the first display.
  2. Repeat with the displays exchanged, and with the window maximized.
  3. On the display that is not at (0, 0), leave fullscreen. The left and right
     insets are 5% of that display's width and the top and bottom insets 5% of
     its height, each rounded up to a multiple of 8.
- The computer this Plan was written on has one display. If the executing
  session has no second display, it asks the user to run these steps and reports
  them as not verified until the user gives a result.

## Notes

- Risk tier: 2, scoped behavior of client window placement. No simulation, CRC,
  save, wire, threading or shader exposure.
- The comment at `AgentCommandsClientGeneric.cpp:313-314` says its monitor query
  mirrors `SetupWindow`; this change makes that true, so it needs no edit.
