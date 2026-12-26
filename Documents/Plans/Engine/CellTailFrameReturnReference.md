<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T16:39:22.848Z","dependsOn":[],"tier":2} -->
# Return reference from Cell::TailFrame

## Context

`engine::Cell::TailFrame()` (`Engine/Source/GameBase.h:133-140`) currently
returns `const game::Frame*` with a `nullptr` branch when
`iSnapshotCount == 0`. Every client cell in `GameBase::mCells` maintains
`iSnapshotCount > 0` (`Engine/Source/GameBase.h:224`), so that branch is
unreachable for `mCells` entries and forces every caller to carry a dead null
check.

Every client insertion and ring writeback preserves `iSnapshotCount >= 1`:

- `GameBase::CreateCellFrame` (`Engine/Source/GameBase.cpp:864-866`), called by
  `GameBase::CreateNewFrame` (`:921-922`) right after `mCells.try_emplace`,
  seeds `ppSnapshots[0]` with `iSnapshotCount = 1`.
- `ClientSessionRuntime::PublishReadyPendingCells`
  (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:251-273`) inserts into
  `mCells` and either calls `AdoptFullState` (`:265`) or moves a non-null
  `pLocalFrame` (`:239`) into `ppSnapshots[0]` with `iSnapshotCount = 1`
  (`:271-273`).
- `ClientSessionRuntime::AdoptFullState` (`:549-560`) populates `ppSnapshots[0]`
  and sets `iSnapshotCount = 1` for every cell with `iConfirmedTick < 0`
  (including newly inserted cells) and leaves an already-confirmed cell's ring
  untouched (`:589-603`).
- `ComputeRetention` (`Engine/Source/Network/Client/ReconcileReplay.h:57-65`),
  `ComputeOutputLayout`
  (`Engine/Source/Network/Client/ReconcileReplay.cpp:146-198`), and
  `ApplyCoordWriteback` (`:36-46`) keep `iSnapshotCount >= 1` because
  `iConfirmedIndex < iSnapshotCount` and `iReplayStackCount` starts at `1`.
- `ReconcileFastPathCatchUp`
  (`Engine/Source/Network/Client/ReconcileReplayTick.cpp:309,339`) asserts
  `iSnapshotCount > 0` and only grows `iSnapshotCount`.

`GameBase::RenderFrame` (`Engine/Source/GameBase.cpp:655-670`) already relies on
the same invariant, asserting `rCell.iSnapshotCount > 0` and a non-null slot
before returning `game::Frame&`.

All public `TailFrame()` callers read entries from `mCells` and carry redundant
null handling:

- `GameBase::ShouldUseCrosshair` (`Engine/Source/GameBase.cpp:838-842`) checks
  `it->second.TailFrame() != nullptr`.
- `CommandDesyncProbe`
  (`Engine/Source/Agent/Commands/ClientDesyncProbe.cpp:96-100`) throws if
  `TailFrame()` returns `nullptr`.
- `BuildCellState` (`Engine/Source/Agent/Commands/DescribeScene.cpp:53-58`)
  defaults `result["tailTick"]` to `-1` and guards the read on
  `pTailFrame != nullptr`.
- `ReconcileCoord` (`Engine/Source/Network/Client/ReconcileReplay.cpp:207-210`)
  guards `iPreReconcileTailTick` on `pTail != nullptr`.
- `Game::UpdateCameraShake`
  (`Projects/BrokenEngineSandbox/Source/Game.cpp:134-149`) converts
  `TailFrame()` into a nullable pointer and checks `pTailFrame != nullptr`.

This follow-up originated as an `/over-engineering-review` design suggestion.

## Design

Recommended: change `engine::Cell::TailFrame()` to return `const game::Frame&`
and enforce the populated-ring invariant directly inside it, mirroring
`GameBase::RenderFrame`, then simplify every caller and the `describe_scene`
command reference. Returning a reference expresses the `mCells` invariant in the
type system and deletes dead null branches across callers instead of keeping a
nullable return that no live `mCells` entry triggers.

- **`Engine/Source/GameBase.h:133-140`**: change `Cell::TailFrame()` to return
  `const game::Frame&`, asserting `iSnapshotCount > 0` and non-null
  `ppSnapshots[iPhysical]` before dereferencing.
- **`Engine/Source/GameBase.cpp:838-842`**: in `GameBase::ShouldUseCrosshair()`,
  remove the `it->second.TailFrame() != nullptr` check while keeping
  `it != mCells.end()`, `!(mGameFlags & GameFlags::kMainMenu)`, and
  `meUiState == UiState::kNone`.
- **`Engine/Source/Agent/Commands/ClientDesyncProbe.cpp:96-100`**: bind
  `const game::Frame& rCurrentFrame = it->second.TailFrame();` and remove the
  unreachable `nullptr` throw branch.
- **`Engine/Source/Agent/Commands/DescribeScene.cpp:53-58`**: assign
  `result["tailTick"] = rCell.TailFrame().interpolate.iTick;` directly, removing
  the unreachable `-1` default and null check.
- **`Engine/Source/Network/Client/ReconcileReplay.cpp:207-210`**: assign
  `rScratch.iPreReconcileTailTick = rCell.TailFrame().interpolate.iTick;`
  directly without the null guard.
- **`Projects/BrokenEngineSandbox/Source/Game.cpp:134-149`**: in
  `Game::UpdateCameraShake()`, branch on `it != mCells.end()` and bind
  `const Frame& rCurrentFrame = it->second.TailFrame();` directly.
- **Other game projects**: search any other game projects present in the
  executing checkout for `TailFrame(` and apply the same reference-binding
  caller update so every client build compiles cleanly.
- **`.agents/skills/agent-harness/references/command-reference.md:332-336`**:
  update the `describe_scene` `cellStates` description to remove the obsolete
  "whether or not the cell has a snapshot" and ", or -1 with no snapshot" text
  for `tailTick`.

## Critical files

- `Engine/Source/GameBase.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/Agent/Commands/ClientDesyncProbe.cpp`
- `Engine/Source/Agent/Commands/DescribeScene.cpp`
- `Engine/Source/Network/Client/ReconcileReplay.cpp`
- `Projects/BrokenEngineSandbox/Source/Game.cpp`
- `.agents/skills/agent-harness/references/command-reference.md`

## In scope

- `engine::Cell::TailFrame()` in `Engine/Source/GameBase.h:133-140`.
- `GameBase::ShouldUseCrosshair()` in `Engine/Source/GameBase.cpp:838-842`.
- `CommandDesyncProbe()` in
  `Engine/Source/Agent/Commands/ClientDesyncProbe.cpp:96-100`.
- `BuildCellState()` in `Engine/Source/Agent/Commands/DescribeScene.cpp:53-58`.
- `ReconcileCoord()` in
  `Engine/Source/Network/Client/ReconcileReplay.cpp:207-210`.
- `Game::UpdateCameraShake()` in
  `Projects/BrokenEngineSandbox/Source/Game.cpp:134-149`, plus any `TailFrame()`
  call sites in other game projects present in the checkout.
- The `describe_scene` `cellStates`/`tailTick` wording in
  `.agents/skills/agent-harness/references/command-reference.md:332-336`.

## Out of scope

- Changing `Cell` storage layout, ring indexing, retention math, or how
  `mCells` entries are created or reconciled.
- Removing other `iSnapshotCount == 0` / `<= 0` / `> 0` checks outside
  `TailFrame()` and its callers (such as in `Main.cpp`, `ProfileScreens.cpp`,
  `ProfileNetworkScreen.cpp`, `AgentScene.cpp`, `ClientReconciler.cpp`, or
  `HudScreen.cpp`).
- Tightening `ASSERT(rCell.iSnapshotCount >= 0 ...)` in
  `Engine/Source/Network/Client/ReconcileReplay.cpp:45,197`.
- Server-side `Cell` members or behavior (`Cell::TailFrame()` is `BT_CLIENT`
  only).

## Risk and invariants

Tier 2. Trigger: public signature change (`engine::Cell::TailFrame()` return
type in `Engine/Source/GameBase.h`) and invariant enforcement
(`ASSERT(iSnapshotCount > 0)` and non-null tail slot) with mechanical caller
updates across client consumers, plus a doc update in
`.agents/skills/agent-harness/references/command-reference.md` clarifying the
already-true `tailTick` contract.

- No determinism/CRC, wire/protocol, serialization/layout, save/replay,
  threading, or trust-boundary surface changes; `Cell::TailFrame()` is
  client-only (`BT_CLIENT`).
- Every client `Cell` in `GameBase::mCells` must continue to satisfy
  `iSnapshotCount > 0` and non-null tail `ppSnapshots` slot at every
  `TailFrame()` call site; `TailFrame()` must never be called on a standalone
  uninitialized `Cell` outside `mCells`.

## Acceptance criteria

- `engine::Cell::TailFrame()` (`Engine/Source/GameBase.h`) returns
  `const game::Frame&` and asserts `iSnapshotCount > 0` and non-null tail
  `ppSnapshots` slot before dereferencing.
- No `TailFrame()` call site in `Engine/` or any game project in the checkout
  performs a null check on its return value or treats it as a pointer.
- `.agents/skills/agent-harness/references/command-reference.md` reflects that
  `describe_scene` `cellStates[*].tailTick` is always the newest snapshot tick.
- `BrokenEngineSandbox` client (and any other game project client in the
  checkout) builds cleanly with no errors or warnings; `BrokenEngineSandbox`
  server builds cleanly to confirm `BT_CLIENT` gating is preserved.
- By code inspection, no `TailFrame()` caller passes a `Cell` outside `mCells`
  and all client `mCells` insertion/writeback paths maintain
  `iSnapshotCount > 0`.

## Notes

- Line numbers are from commit `4c65769aa1fba3ff04f6130311679262fb337d60`.
- Nothing was built or run when authoring this Plan.
