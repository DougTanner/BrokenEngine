<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T19:06:28.689Z","dependsOn":[],"tier":2} -->
# Enforce saved iNextGlobalId upper bound in ReadGridSave

## Context

`engine::ReadGridSave` (`Engine/Source/File/GridSave.cpp:71-78`) reads
`rStagedGrid.iNextGlobalId` from a server grid save and rejects only
`rStagedGrid.iNextGlobalId <= 0`:

- `Engine/Source/File/GridSave.cpp:75-77` admits any positive `int64_t` up to
  `INT64_MAX`, then `engine::AdoptGridSave`
  (`Engine/Source/File/GridSave.cpp:144`) assigns it to
  `game::gpGame->miNextGlobalId`.
- Subsequent server spawns allocate global IDs with post-increment on signed
  `int64_t`, such as `ServerFleetManager::AddFleetMember`
  (`Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetManager.cpp:146`,
  `gpGame->miNextGlobalId++`).
- A corrupt or crafted save carrying `iNextGlobalId == INT64_MAX` (or near it)
  therefore passes `ReadGridSave` and overflows signed `int64_t` (undefined
  behavior, wrapping negative) on the next spawn allocation.
- `Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetSerialization.cpp:311,370`
  validates individual fleet-member and ship-row global IDs against
  `[1, iNextGlobalId)`, but neither `ReadGridSave` nor `BrokenEngineSandbox`
  caps `iNextGlobalId` itself.
- By contrast, `ReadGridSave` (`Engine/Source/File/GridSave.cpp:101`) already
  caps saved frame clocks against the shared constant
  `engine::TimeStep::kiMaximumSavedTick` (`Engine/Source/Frame/TimeStep.h:50`)
  so post-load arithmetic cannot overflow `int64_t`.

This follow-up originated as an `/over-engineering-review` design suggestion
approved for filing as a shared engine Plan so every game enforces one upper
bound at the grid-save trust boundary instead of duplicating per-game checks.

## Design

Recommended: define a shared server-side upper-bound constant for saved
`iNextGlobalId` in `Engine/Source/File/GridSave.h`, enforce it in
`engine::ReadGridSave` beside the existing `<= 0` check, and remove any
duplicate per-game `iNextGlobalId` upper-bound check in game projects present
in the executing checkout. Placing the guard once in `ReadGridSave` mirrors
`TimeStep::kiMaximumSavedTick` and protects every game project at the single
grid-save trust boundary without changing the on-disk format.

- **`Engine/Source/File/GridSave.h`**: under `#if defined(BT_SERVER)`, define
  `inline constexpr int64_t kiMaximumSavedGlobalId` set to
  `std::numeric_limits<int64_t>::max() / 2` (providing `2^62` post-load ID
  allocations of headroom against signed `int64_t` overflow).
- **`Engine/Source/File/GridSave.cpp:74-78`**: tighten the existing guard to
  reject `rStagedGrid.iNextGlobalId <= 0` or
  `rStagedGrid.iNextGlobalId > kiMaximumSavedGlobalId` by throwing
  `std::ios_base::failure("iNextGlobalId")`, updating the inline rationale
  comment beside it.
- **Other game projects**: search `ReadSaveState` and `ValidateSaveState` in
  any game project present in the executing checkout for a duplicate
  `iNextGlobalId` upper-bound check and remove it once `ReadGridSave` owns the
  invariant.
- **`Engine/Source/File/AGENTS.md`**: note under `## Grid Saves` that
  `ReadGridSave` enforces `kiMaximumSavedGlobalId` (naming the identifier
  rather than copying its numeric expression) if the file doc records
  `ReadGridSave` counter bounds.

## Critical files

- `Engine/Source/File/GridSave.h`
- `Engine/Source/File/GridSave.cpp`
- `Engine/Source/File/AGENTS.md`

## In scope

- Adding `kiMaximumSavedGlobalId` in `Engine/Source/File/GridSave.h` (under
  `#if defined(BT_SERVER)`).
- Tightening the `rStagedGrid.iNextGlobalId` check in `engine::ReadGridSave`
  (`Engine/Source/File/GridSave.cpp:74-78`).
- Removing any duplicate per-game `iNextGlobalId` upper-bound check in game
  projects present in the executing checkout.
- Updating `Engine/Source/File/AGENTS.md` if needed to stay in sync.

## Out of scope

- Changing the grid-save binary layout, version header, or `Frame::kiVersion`.
- Changing `Engine/Source/File/Replay.cpp` (replay streams are debug-only
  developer tools exempt from trust-boundary validation per
  `Engine/Source/File/AGENTS.md` `## Replay Streams`).
- Changing `GlobalId` representation, `miNextGlobalId` allocation sites, or
  individual row global-ID range checks in `ValidateSaveState`.
- Adding a new agent harness command or hand-crafted corrupt save file solely
  to trigger the rejection path.

## Risk and invariants

Tier 2. Trigger: tightening an existing trust-boundary check inside one unit
(`engine::ReadGridSave` in `Engine/Source/File/GridSave.cpp`) at an existing
server save boundary, with the on-disk format, CRC, wire protocol, and trust
policy unchanged, plus mechanical removal of any redundant per-game check.

- Grid saves remain server-only (`BT_SERVER`) and binary-compatible with all
  valid existing saves; no `Frame::kiVersion` bump is required.
- A rejected `iNextGlobalId` throws inside `ReadGridSave`'s `try` block before
  `AdoptGridSave` runs, returning `false` and leaving live server state
  (`miNextGlobalId`, `mCells`, game save state) untouched.
- No determinism/CRC, client build, wire/protocol, threading, or replay
  contract changes.

## Acceptance criteria

- `Engine/Source/File/GridSave.h` defines `engine::kiMaximumSavedGlobalId`
  (providing ample headroom below `INT64_MAX`) and `engine::ReadGridSave`
  (`Engine/Source/File/GridSave.cpp`) rejects both
  `rStagedGrid.iNextGlobalId <= 0` and
  `rStagedGrid.iNextGlobalId > kiMaximumSavedGlobalId` with
  `std::ios_base::failure` before `game::ReadSaveState` or `AdoptGridSave`.
- No game project present in the executing checkout keeps a duplicate
  `iNextGlobalId` upper-bound check in its save reader or save validator.
- `BrokenEngineSandbox` server (and any other game project server in the
  checkout) builds cleanly with no errors or warnings; client build succeeds to
  confirm `BT_SERVER` gating is preserved.
- By code inspection, the rejection path returns `false` from `ReadGridSave`
  without modifying live game state, and valid saves with normal positive
  `iNextGlobalId` values remain accepted unchanged.

## Notes

- Line numbers are from commit `234a0053923549fe5dc62d5eccddd0d35449b191`.
- Nothing was built or run when authoring this Plan.
