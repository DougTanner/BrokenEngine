<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T15:02:45.927Z","dependsOn":[],"tier":2} -->
# ModelViewer Capture Multi-View, Data Directory, and Animation Support

## Context

`.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1` currently
launches `ModelViewer.Debug.exe` hidden in agent mode (`--agent-port`,
`--log-file`, `--app-data-directory`, optional `--scene-path` at lines
206-212), waits for `ModelViewer initial streaming done`, optionally enters
autonomous flight (`-Flight`), posts `VK_F9` once, and returns one PNG from
the viewer's default top-down orbit pose in Rest pose.

Four gaps block automated multi-view inspection of game project models and
rigged animations in an iterative asset-authoring loop:

1. **No `-DataDirectory` forwarding:** `Engine/Source/LaunchOptions.cpp:115-129`
   already parses `--data-directory` and
   `Projects/ModelViewer/Source/Main.cpp:476-486` honors
   `engine::gLaunchOptions.dataDirectory` ahead of `kpcDefaultDataDirectory`,
   but `Invoke-ModelViewerCapture.ps1:6-13,206-212` exposes no `-DataDirectory`
   parameter, so captures always load the compiled default data set instead of
   another game project's packed `Output/Data`.
2. **Single default top-down camera angle:** `Projects/ModelViewer/Source/Graphics/Camera.h:19`
   and `Camera.cpp:14-31` initialize `Camera::mArcBall` to identity (top-down),
   with orbit rotation exposed only via interactive left-drag in
   `Projects/ModelViewer/Source/ModelViewerUi.cpp:700-704`. Capturing 3/4,
   side, and front views deterministically in headless capture mode is not yet
   supported.
3. **No output directory control:** `Projects/ModelViewer/Source/Main.cpp:248-252`
   and `Invoke-ModelViewerCapture.ps1:151-156,194` write PNGs only into
   `<AppDataDirectory>\Screenshots\viewer_1.png` inside a fresh stamped
   app-data directory, with no `-OutputDirectory` option to place named view
   captures directly where an authoring loop inspects them.
4. **No animation-frame capture:** `ModelViewerApplication.h:53-54` and
   `ModelViewerApplication.cpp:312-314,415-419` drive skinned playback through
   `miSelectedAnimation` and `mAnimationTime`, selectable only through the
   ImGui `Animation` combo (`ModelViewerUi.cpp:216-239`), so headless capture
   cannot select a clip or capture specific animation timestamps/frames on a
   rigged model.

## Design

Author's recommendation (preserving existing defaults and single-shot F9
behavior when the new parameters are omitted):

1. **Forward `-DataDirectory` in `Invoke-ModelViewerCapture.ps1`:**
   - Add an optional `[ValidateNotNullOrEmpty()][string] $DataDirectory`
     parameter, canonicalize it with `Get-AgentCanonicalPath`, verify the
     directory exists, and pass `--data-directory` quoted in
     `$viewerArguments`.
2. **Add deterministic multi-angle camera view and animation-frame controls in
   ModelViewer agent mode:**
   - Add viewer-private non-activating window messages (alongside `WM_APP + 1`
     and `WM_APP + 2` in `Projects/ModelViewer/Source/Main.cpp:27-46`) or
     viewer-local agent capture controls in `Projects/ModelViewer/Source/`
     without changing shared `Engine/Source/LaunchOptions.*`:
     - Set the orbit camera (`Camera::mArcBall`) to named deterministic views
       (`top-down`, `three-quarter`, `side`, `front`) relative to the aligned
       model bounds fitted by `Camera::Fit`.
     - Select a packed animation clip by index or name (or Rest pose `-1`) and
       set paused evaluation at a requested normalized time or timestamp in
       seconds (`miSelectedAnimation`, `mAnimationTime`, paused playback so the
       captured frame is deterministic and does not drift across frames).
   - Allow multiple sequential `VK_F9` captures in one viewer launch by
     tracking increasing `sequence` numbers (`ModelViewer screenshot complete
     sequence=<n>`) rather than hardcoding `sequence=1` in
     `Invoke-ModelViewerCapture.ps1:143`.
   - Keep `ModelViewer`'s non-activating, hidden-window contract intact: never
     show, raise, or focus the window, and never steal pointer/keyboard focus.
3. **Add `-Views`, `-OutputDirectory`, and animation-frame parameters to
   `Invoke-ModelViewerCapture.ps1`:**
   - Add optional `-Views` (defaulting to the single default view when omitted;
     supporting combinations such as `top-down`, `three-quarter`, `side`,
     `front`), optional `-OutputDirectory` (writing or copying each captured
     PNG under a clear view/clip/frame filename while still returning its
     `{path, width, height, sha256}` plus view/animation metadata in the
     `captures` array of the JSON result), and optional animation capture
     parameters (`-Animation` / `-AnimationTimes` or normalized fractions) for
     rigged models.
   - Keep existing single-view calls without the new flags backward-free of
     breaking call errors where appropriate, or bump the capture result schema
     version (`broken-engine-model-viewer-capture/v3`) if result object fields
     change, updating `.agents/skills/agent-harness/references/model-viewer.md`
     and any repo callers in the same change (per root `AGENTS.md`: no
     backward compatibility layer).
4. **Synchronize documentation:**
   - Update `Projects/ModelViewer/AGENTS.md` `## Application contracts` for the
     new programmatic orbit-view and animation-frame capture controls.
   - Update `.agents/skills/agent-harness/references/model-viewer.md` for the
     new `Invoke-ModelViewerCapture.ps1` parameters, multi-capture JSON output,
     and error/timeout handling.

## Critical files

- `Projects/ModelViewer/Source/Main.cpp`
- `Projects/ModelViewer/Source/ModelViewerApplication.h`
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp`
- `Projects/ModelViewer/Source/Graphics/Camera.h`
- `Projects/ModelViewer/Source/Graphics/Camera.cpp`
- `Projects/ModelViewer/AGENTS.md`
- `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1`
- `.agents/skills/agent-harness/references/model-viewer.md`

## In scope

- Forwarding `-DataDirectory` to `--data-directory` in
  `Invoke-ModelViewerCapture.ps1`.
- Adding deterministic multi-angle orbit views (`top-down`, `three-quarter`,
  `side`, `front`) and animation clip/time frame selection in ModelViewer agent
  mode and `Invoke-ModelViewerCapture.ps1`.
- Adding `-OutputDirectory` control and multi-capture sequence support to
  `Invoke-ModelViewerCapture.ps1`.
- Updating `Projects/ModelViewer/AGENTS.md` and
  `.agents/skills/agent-harness/references/model-viewer.md` to match.

## Out of scope

- Modifying shared game client/server executables, `Engine/Source/LaunchOptions.*`,
  DataPacker, shaders, `.pack` formats, or `.model.json` schemas.
- Authoring 3D asset-pipeline skills or modifying game project models.
- Adding interactive GUI camera-bookmark widgets unrelated to automated
  capture.

## Risk triggers and invariants

- **Change Workflow Tier 2 trigger:** Scoped tool behavior inside the
  standalone `ModelViewer` client executable and its `/agent-harness` capture
  script; touches no simulation determinism/CRC, network protocol, save/replay,
  serialization/data layout, threading, or server trust boundaries.
- **Hidden non-activating capture invariant:** `windowVisible` must remain
  `false` across every launch and multi-capture sequence; the viewer must never
  raise, focus, or capture physical pointer/keyboard input
  (`Projects/ModelViewer/AGENTS.md` `## Application contracts`).
- **Single-instance mutex and process cleanup:** Preserve the single-instance
  mutex precheck and guaranteed `WM_CLOSE` / exact-PID cleanup on every exit
  path.
- **Data ownership invariant:** Explicit `--data-directory` must not read or
  overwrite `ModelViewerDataDirectory.txt` (`Projects/ModelViewer/AGENTS.md`
  `## Application contracts`).
- **Build and verification exposure:** Requires `/compile` of `ModelViewer`
  `Debug|x64` and live verification through `Invoke-ModelViewerCapture.ps1`.

## Acceptance criteria

1. `ModelViewer` `Debug|x64` builds cleanly through `/compile` with zero
   warnings/errors and passes `/update-vcxproj` checks if files change.
2. Running `Invoke-ModelViewerCapture.ps1` with `-DataDirectory`,
   `-ModelPath`, `-Views top-down,three-quarter,side,front`, and
   `-OutputDirectory` exits `0` with `code: ok`, `windowVisible: false`,
   `exitCode: 0`, empty `crashReports`, and four distinct PNG captures written
   to the requested output directory with matching SHA-256 hashes and
   non-identical pixel views.
3. Running `Invoke-ModelViewerCapture.ps1` on a rigged packed scene with an
   animation clip and multiple sample times exits `0` with `code: ok`,
   `windowVisible: false`, and distinct PNG captures reflecting the requested
   animation poses, while an unknown animation name or invalid data directory
   fails cleanly without hanging or leaking a viewer process.
4. `Projects/ModelViewer/AGENTS.md` and
   `.agents/skills/agent-harness/references/model-viewer.md` accurately
   document the updated capture interface, and `Invoke-StaticChecks.ps1` passes
   with exit `0`.

## Notes

- Existing `Invoke-ModelViewerCapture.ps1` callers live in
  `.agents/skills/agent-harness/references/model-viewer.md`; search for any
  other references under `.agents/` before bumping the JSON schema version.
- Live capture evidence for this Plan is verified by running
  `Invoke-ModelViewerCapture.ps1` on packed scenes (including a rigged scene
  with animations) through `runner` `/agent-harness` after building
  `ModelViewer` `Debug|x64`.
