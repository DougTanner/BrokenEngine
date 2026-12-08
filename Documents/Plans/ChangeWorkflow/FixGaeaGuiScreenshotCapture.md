<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:40:07.628Z","dependsOn":[],"tier":2} -->
# Fix Gaea GUI Screenshot Capture in Invoke-Gaea.ps1

## Context

Running `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1 -Mode Gui` to
inspect a `.terrain` file in Gaea 2 or Gaea 3 currently reports `status: pass`
and `code: ok` while producing unusable screenshots:

- On Gaea 3 (`3.0.0.2820`), `-Mode Gui` captured a `2575x1455` PNG that is 100%
  pure black (`0/4160` sampled non-black pixels) with `mainWindowTitle: ""`,
  even though the Gaea 3 log recorded zero node cook errors after opening the
  `.terrain` file.
- On Gaea 2 (`2.3.1.0`), `-Mode Gui` captured a `2575x1455` PNG showing an
  un-cooked flat grey viewport plane with black WPF chrome.

Two defects in `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1` cause
this:

1. **Premature fixed settle (`Invoke-Gaea.ps1:649-681`)**: the window-discovery
   loop breaks as soon as `FindLargestVisibleWindow` returns any visible window
   at least `400x300`, sleeps a fixed `$settleMs = [Math]::Min(5000,
   $remainingMs)` (5 seconds), and captures a single frame. Neither Gaea 2 nor
   Gaea 3 finishes loading and cooking a full island `.terrain` graph within 5
   seconds of its first visible window appearing.
2. **Unchecked `PrintWindow` capture (`Invoke-Gaea.ps1:325-365`)**:
   `Save-WindowScreenshot` calls `[GaeaWindowNative]::PrintWindow($Hwnd, $hdc,
   2)` (`PW_RENDERFULLCONTENT`) at lines `345-354` and falls back to
   `$g.CopyFromScreen(...)` only when `PrintWindow` returns `$false`. When
   `PrintWindow` returns `$true` on a hardware-accelerated DirectX/WPF window
   whose swapchain surface is not read back (or not yet rendered), the script
   writes an all-black PNG and never triggers the fallback or a capture error.

## Design

First verify on live Gaea 2 and Gaea 3 GUI launches whether `PrintWindow`
(`PW_RENDERFULLCONTENT`) still returns an all-black bitmap for Gaea 3 after the
main window title populates and the viewport finishes rendering, or whether
screen capture (`CopyFromScreen` of the visible foreground window bounds) is
required for Gaea 3's swapchain.

Author's recommendation:

- **Readiness wait before capture (`Invoke-Gaea.ps1:649-681`)**: replace the
  one-shot 5-second sleep with a bounded readiness loop (capped by
  `-TimeoutSeconds`) that waits for the main window to finish initializing
  (non-empty `MainWindowTitle` when Gaea sets one, or main window visible plus
  viewport content non-black) and lets the graph cook settle before taking the
  final screenshot. Keep the existing default timeout behavior and ensure the
  loop still exits promptly if the process exits early.
- **Hardware-accelerated capture fallback (`Invoke-Gaea.ps1:325-365`)**: after
  `PrintWindow`, sample the captured `Bitmap` to detect an all-black (or
  uniformly blank) frame. When `PrintWindow` produces an all-black image, fall
  back to bringing the target window to the foreground (or capturing its
  on-screen client/window rect via `CopyFromScreen`) and re-sampling. If the
  final frame is still blank after the timeout, return `gui.capture-failed`
  (or `gui.timeout`) instead of silently reporting `status: pass`, `code: ok`.
- **Keep `-Mode Gui` contract compatible**: preserve the
  `broken-engine-gaea-run/v1` JSON envelope, `Temp/` output confinement, and
  PID-scoped teardown unless `-KeepOpen` is passed. Update
  `.agents/skills/gaea2-shared/references/wrapper-contract.md` and
  `.agents/skills/gaea-run/SKILL.md` only if a new CLI flag or envelope field
  is added.

## Critical files

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1`
  (`Ensure-WindowCaptureType`, `Save-WindowScreenshot`, and the `-Mode Gui`
  launch/wait/capture block at lines `252-365` and `621-710`)
- `.agents/skills/gaea2-shared/references/wrapper-contract.md` (`## Run wrapper
  contract`, only if CLI flags or envelope fields change)
- `.agents/skills/gaea-run/SKILL.md` (only if invocation examples or flags
  change)

## In scope

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1`:
  `Ensure-WindowCaptureType`, `Save-WindowScreenshot`, and the `-Mode Gui`
  window-readiness, settle, capture, and blank-frame detection logic.
- Updating `.agents/skills/gaea2-shared/references/wrapper-contract.md` and
  `.agents/skills/gaea-run/SKILL.md` if `-Mode Gui` parameters or envelope
  fields change.

## Out of scope

- `-Mode Swarm` and `-Mode Compare` in `Invoke-Gaea.ps1`.
- Gaea `.terrain` graph files, `DataPacker/`, and engine C++ or shader code.
- Gaea 3 Swarm headless export (`beta-export-disabled` is an upstream Gaea 3
  Public Beta limitation).

## Acceptance criteria

1. Running `Invoke-Gaea.ps1 -Mode Gui -Version 2` on a real `.terrain` file
   (such as `Engine/Data/Islands/Island.terrain`) under `Temp/` returns
   `status: pass`, `code: ok` and writes a non-black PNG showing the loaded
   Gaea 2 GUI with a cooked viewport rather than an un-cooked flat grey plane.
2. Running `Invoke-Gaea.ps1 -Mode Gui -Version 3` on a Gaea 3 `.terrain` file
   under `Temp/` returns `status: pass`, `code: ok` and writes a non-black PNG
   showing the rendered Gaea 3 GUI window (not an all-black image).
3. If the window fails to produce a non-blank capture within `-TimeoutSeconds`,
   `Invoke-Gaea.ps1` does not silently report `status: pass` / `code: ok`, and
   still tears down only the spawned Gaea PID unless `-KeepOpen` is set.
4. Existing `Temp/` confinement and PID-scoped teardown guarantees remain
   intact.

## Notes

- **Risk tier**: Tier 2 — scoped tool behavior change in one subsystem
  (`.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1` `-Mode Gui` capture).
  No determinism/CRC, wire/protocol, serialization/data layout, save/replay,
  threading, trust-boundary, or build/bootstrap coordination exposure.
- **Verification**: live `/gaea-run` (`Invoke-Gaea.ps1 -Mode Gui`) runs against
  both Gaea 2 and Gaea 3 installations, inspecting the captured PNGs under
  `Temp/` and verifying PID cleanup.
