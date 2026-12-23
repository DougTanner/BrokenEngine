<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:32:13.379Z","dependsOn":[],"tier":2} -->
# Share one minimized-window lifecycle between the capture commands

## Context

`Engine/Source/Agent/AgentCommandsClientGeneric.cpp` implements the same window
handling twice. `screenshot` and `dump_render_target` use
`BeginCaptureAndDefer` with `CaptureCommandState` (`:25-157`);
`renderdoc_capture` uses its own copy in `CommandRenderDocCapture` with
`RenderDocCaptureState` (`:52-77`, `:246-327`). Both copies:

- refuse a non-minimized window whose swapchain recreation is deferred, with the
  same error text;
- restore a minimized window without activating it, then wait until it is no
  longer iconic and `ExtentSettled()` is true before starting the capture;
- minimize it again after the capture and wait until it is iconic;
- minimize it again in the state's destructor when the deferred poll is
  discarded or times out.

The phase enums differ only in the name of the middle phase, and comments at
`:64` and `:250` say the second copy mirrors the first. The reuse rule in
`.agents/references/cpp-conventions.md` allows no near-copy outside a deliberate
client/server or collection mirror, and both copies are client code. A change to
window recovery or discard cleanup must be made twice.

This is structural duplication only; no runtime failure is known.

## Design

Recommended: keep one file-local type that owns the window handle, the
restore-minimized flag, the phase, the transitions listed above, and the
destructor cleanup. Both deferred polls use it and keep only what differs:

- `screenshot` and `dump_render_target`: the capture token, queueing the
  request, holding the result until the window is minimized again, and
  rethrowing an `error` result.
- `renderdoc_capture`: the baseline count read immediately before the trigger,
  the single- or multi-frame trigger, the count check, and collecting paths.

A small state type is preferred over routing RenderDoc through
`BeginCaptureAndDefer`, because token results and RenderDoc capture counts
complete differently.

Preserve the current timing: an already-visible window starts its capture when
the command runs, and a restored window starts it in the same poll that finds
the extent settled.

Risk trigger: Tier 2, one tool subsystem's window state transitions are
restructured, with command behavior unchanged. Client main thread only: no
determinism, CRC, serialization, wire, or threading exposure.

## Critical files

- `Engine/Source/Agent/AgentCommandsClientGeneric.cpp`

## In scope

- `CaptureCommandPhase`, `CaptureCommandState`, `RenderDocCapturePhase`, and
  `RenderDocCaptureState`.
- `BeginCaptureAndDefer`, and the window checks, state setup, and deferred poll
  in `CommandRenderDocCapture`.
- Comments in those regions that describe one copy as mirroring the other.

## Out of scope

- Parameter parsing, result schemas, and error texts of the three commands.
- `resize`, `fullscreen`, and `window_state`, and `AgentCommandServer`.
- Splitting the file or moving code out of it. This change makes the file
  smaller, but its size is not a goal.

## Acceptance criteria

- One implementation of restore, settle, re-minimize, and discard cleanup
  remains, used by all three commands; the diff settles this.
- On a live client, `screenshot`, `dump_render_target`, and, with a
  `--renderdoc` launch, `renderdoc_capture` each succeed from a minimized window
  and leave it minimized, and succeed from a visible window and leave it
  visible. The supplied evidence records no setup; `window_state` sets the
  starting state.
- When a capture started from a minimized window is discarded before it
  finishes, such as by closing its connection, the window ends minimized.
