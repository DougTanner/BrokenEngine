<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T14:19:08.642Z","dependsOn":[],"tier":2} -->
# Reject a saved living ship that carries a destroy time

## Context

A grid save is a trust boundary: `Engine/Source/File/AGENTS.md` `## Grid Saves`
requires the reader to reject bad adopted values. The three ship types check the
range of `pDestroyedTimes` but not whether the time fits the row's
`engine::LifecycleFlags::kDying` flag, so a living ship can load with a destroy
time only a dying ship should have. All paths below are under
`Projects/BrokenEngineSandbox/Source/Frame/`.

**Reach is low.** Only a damaged or hand-edited save, or the `edit_frame`
harness command, can produce such a row. It was found by reading the code and
has never been seen in practice. The result is a wrong picture on the client,
not a crash or a desync. It predates the change that found it.

What each type accepts for a living row, and what the client then draws:

- Fighters (`Collections/Fighters/Fighters.h:66`) accept -1 or
  [0, `kFighterDestroyTime`]. `FightersInterpolate::Update` counts any time
  above zero down whatever the flag (`Collections/Fighters/Fighters.cpp`), so
  every such living row reaches 0 and stays there, and `RenderPipeline` skips a
  row at exactly 0 (`Collections/Fighters/FightersRender.cpp:71`).
- Battleships (`Collections/Battleships/Battleships.h:65`) accept -1 or
  [0, `kBattleshipDestroyTime`], and `RenderPipeline` skips every row at or
  above 0 (`Collections/Battleships/BattleshipsRender.cpp:83`).
- Omnis (`Collections/Omnis/Omnis.h:88`) accept [0, `kDestroyTime`]. Their
  living value is 0, not -1, so a living Omni at 0 is correct. The same gap
  shows differently: a living Omni with a time above 0 never counts down,
  because `OmnisInterpolate::Update` steps the time only for a dying row
  (`Collections/Omnis/OmnisUpdate.cpp:72`), and it is drawn shrunk
  (`Collections/Omnis/OmnisRender.cpp:133`).

`Fighters` and `Battleships` `ClientInitializeAll` also skip a row whose time is
at or above 0, so an undrawn ship gets no wind trail either.

The state lasts for as long as the ship lives: each type's `Destroy` removes a
row by its time only when `kDying` is set, so the ship keeps moving and fighting
unseen, or shrunk for an Omni.

What the simulation writes, checked at every write site: `Spawn` stores -1 for
Fighters and Battleships (`Fighters.cpp:470`, `Battleships.cpp:325`) and 0 for
Omnis (`Omnis.cpp:249`). The only other source of a new time is each type's
`BeginExplosion`, which sets `kDying` and the full destroy time together
(`FightersCombat.cpp:42-44`, `BattleshipsCombat.cpp:37-39`,
`OmnisCombat.cpp:92-94`). A living row therefore always holds its type's spawn
value exactly.

## Design

Recommended: add one test to the row loop of `ValidateShipKinematics`
(`Frame.cpp`). That loop already visits all three ship types with both halves of
the row and already reads the dying flag into `bDying`. When the row is not
dying, throw `std::ios_base::failure("Frame ship destroyed time")` unless
`pDestroyedTimes` equals the type's living value: zero for `ShipType::kOmni`, -1
for Fighters and Battleships.

The test cannot go in the existing `PostRead` functions: the time is in the
Interpolate half and the flag in the PostRender half, and a `PostRead` sees one
half. `Frame`'s `operator>>` calls `ValidateShipKinematics` on its own local
frame before replacing the destination, so no caller changes.

Leave dying rows to the existing range checks. A dying row at 0, or at -1 for
the two types that accept it, is removed by the next tick's `Destroy`, so no
wrong state lasts.

Reject only; never clamp or replace the value.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`

## In scope

- `Frame.cpp`: the one test in `ValidateShipKinematics`, and that function's
  comment.
- `Collections/Ships/AGENTS.md` `## Ship Invariants`: the sentence listing what
  build-local `Frame` reads check in `ValidateShipKinematics` gains the living
  row's destroy time.

## Out of scope

- The range tests in the three Interpolate `PostRead` functions, and any new
  test on dying rows.
- The countdowns, the `Destroy` predicates, the render code, and the choice of 0
  rather than -1 as the Omni living value.
- Missiles, blasters, and wrecks.
- `Frame::ServerRead`: the client trusts server data.
- Any version bump: the saved bytes and the simulation results do not change.

## Acceptance criteria

1. A `Frame` read through `operator>>` fails when a living Fighter or Battleship
   has any destroy time other than -1, or a living Omni any other than 0.
2. A failed read leaves the running frame unchanged.
3. Living and dying rows of all three types that the simulation wrote still
   load.
4. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 2. Trigger: it tightens a check inside one unit at an existing trust
  boundary, with the format and trust unchanged. It changes no CRC, wire,
  layout, replay, or threading behavior.
- Suggested live check through `/agent-harness`: `edit_frame` commits through
  the save reader's checks. On a living row, writing `pDestroyedTimes` `0` to a
  Fighter and to a Battleship, and `0.1` to an Omni, must each return `ok:false`
  with the frame unchanged. Then save and load a grid holding living and dying
  ships. The evidence behind this Plan records no earlier run or setup.
- No unit tests.
