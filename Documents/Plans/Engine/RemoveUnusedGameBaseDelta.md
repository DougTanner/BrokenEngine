<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:07:10.598Z","dependsOn":[],"tier":2} -->
# Remove an unused delta, unused formatters and GameBase parameters

## Context

Three leftovers around `GameBase`, confirmed from source at `2070584bb`. None
changes behavior, and all go in one small cleanup.

**1. `GameBase::mfLastDeltaTime` is only a yes/no flag.** Its one reader,
`ServerBroadcaster::BuildFrameInputs`
(`Engine/Source/Network/Server/ServerBroadcaster.cpp:28`), tests whether it is
greater than zero, just after `ServerUpdate` sets it
(`Engine/Source/GameBase.cpp:472`). The other four writes are never read:
`GameBase.cpp:393`, `:522`, `:546` and `Engine/Source/File/Replay.cpp:585`. The
comment at `GameBase.h:246-251` tells authors to use the member for timers, but
no timer does.

**2. `RenderInterpolation` takes `GameBase&`.** `UpdateRenderInterpolation` and
`UpdateCamera` (`Engine/Source/RenderInterpolation.h:29`, `:35`) take the game
as a parameter. The game-instantiated objects rule in
`.agents/references/cpp-conventions.md` requires reaching it through
`game::gpGame`.

**3. Two formatters have no user.** `Engine/Source/Engine.h:102-118` formats
`engine::Alignments` and `:120-128` formats `engine::Uuid`. Nothing logs or
formats either type: `FramePostRenderBase::LogDifferences` reports differing
alignments with fixed text (`Engine/Source/Frame/FrameBase.cpp:84-88`), and ids
are logged as `Id<T>` or as their integer value.

## Design

**1. Pass the flag.** Recommended:

- Give the server version of `PrepareActiveSet` a `bool bAdvancing` parameter.
  `ServerUpdate` passes `iFullTicks > 0` at `GameBase.cpp:474`, and
  `PrepareActiveSet` passes it to `ServerBroadcaster::BuildFrameInputs`.
- The client version keeps no parameter, so split the declaration at
  `GameBase.h:308` and the definition's signature at `GameBase.cpp:1065` by
  `BT_SERVER`.
- Delete the member, its comment, all five writes, and the comment at
  `GameBase.cpp:391-392`.
- Keep `iFullTicks = iFinalizedTicks` at `GameBase.cpp:521` and `:545`; the end
  of `ServerUpdate` reads `iFullTicks`.

**2. Use the global.** Remove both parameters, use `game::gpGame` inside the two
functions, and update the calls at `RenderInterpolation.cpp:296`,
`GameBase.cpp:798` and `Main.cpp:336`. Remove the forward declaration at
`RenderInterpolation.h:10`. `gpGame` is already set at the `Main.cpp:336` boot
call, because the `Game` constructor sets it.

**3. Delete both formatters.**

## Critical files

- `Engine/Source/GameBase.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/File/Replay.cpp`
- `Engine/Source/Network/Server/ServerBroadcaster.h`
- `Engine/Source/Network/Server/ServerBroadcaster.cpp`
- `Engine/Source/RenderInterpolation.h`
- `Engine/Source/RenderInterpolation.cpp`
- `Engine/Source/Main.cpp`
- `Engine/Source/Engine.h`

## In scope

- `GameBase.h:246-252` and `:308`.
- `GameBase.cpp:391-393`, `:472-474`, `:522`, `:546`, `:798` and the
  `PrepareActiveSet` definition at `:1065-1081`.
- `Replay.cpp:585`.
- `ServerBroadcaster::BuildFrameInputs`: `ServerBroadcaster.h:20` and
  `ServerBroadcaster.cpp:16-33`.
- `RenderInterpolation.h:10`, `:29`, `:35`, the bodies of
  `UpdateRenderInterpolation` and `UpdateCamera`, and the call at
  `Main.cpp:336`.
- `Engine.h:102-118` and `:120-128`.

## Out of scope

- The formatters at `Engine.h:92-100` and `:130-138`, which are used.
- The cell checks `UpdateRenderInterpolation` and `GameBase::Render` both make
  while observing.
- The `#include "GameBase.h"` in `RenderInterpolation.cpp`, and comments in
  `RenderInterpolation.h` that name `GameBase::Render()` as the caller.
- Any other change to `ServerUpdate`, `ClientUpdate` or `RenderInterpolation`.

## Acceptance criteria

- `mfLastDeltaTime` appears nowhere in the repository.
- `ServerSession::BuildAdvancingFrameInputs` still runs exactly once in each
  non-replay server update with `iFullTicks > 0`, after the frame inputs are
  reset and before the first `PrepareTick`. It does not run when `iFullTicks`
  is 0 or during replay playback.
- No `RenderInterpolation` function takes or names `GameBase`.
- Every formatter under the comment at `Engine.h:90` has a user.
- BrokenEngineSandbox client and server and ModelViewer build. ModelViewer
  includes `Engine.h`.

## Notes

- Risk tier: 2, because function signatures change across files. There is no
  behavior, CRC, save, replay, wire, threading or shader change.
- When the member was written with a tick count above zero, the test was true,
  so `iFullTicks > 0` gives the same answer.
