<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T04:09:38.977Z","dependsOn":[],"tier":2} -->
# Reject saved missile destroy times no simulation write produces

## Context

A grid save is a trust boundary: `Engine/Source/File/AGENTS.md` `## Grid Saves`
requires the reader to reject bad adopted values. The missile destroy timer,
`MissilesInterpolate::pDestroyedTimes`, has no check, so a damaged save loads
and can leave a dying missile in the cell for good. All paths below are under
`Projects/BrokenEngineSandbox/Source/Frame/`.

- `MissilesPostRender::Destroy` removes a dying row only when its time is at or
  below zero (`Collections/Missiles/Missiles.cpp:308`).
- `MissilesInterpolate::Update` subtracts one tick while the time is above zero
  (`Collections/Missiles/MissilesUpdate.cpp:73-76`). Positive infinity never
  counts down, and neither does a huge finite value whose float spacing is too
  coarse for one tick to change it. NaN fails both comparisons, so the row
  neither counts down nor is removed.
- The client scales the model by a power of the time over `kMissileDestroyTime`
  (`Collections/Missiles/MissilesRender.cpp:67-73`), so an infinite time gives
  an infinite scale and a huge one a huge scale.

The column is read as raw bytes. Neither missile struct in
`Collections/Missiles/Missiles.h` has a `PostRead`, and
`ValidateProjectileKinematics` (`Frame.cpp:133`), which checks missile position,
velocity, acceleration, destination, and target offset, reads no time column.
All three ship types already reject an out-of-range `pDestroyedTimes` in their
Interpolate `PostRead`.

What the simulation can store, checked at every write: a spawn stores the -1
sentinel (`Missiles.cpp:342`), `MissilesPostRender::Explode` stores
`kMissileDestroyTime` (`Missiles.cpp:415`), and the countdown clamps at zero.
The valid values are therefore -1 and `[0, kMissileDestroyTime]`.

The gap was found by reading the code. It predates the change that found it, and
no damaged save holding such a missile has been observed.

## Design

Recommended: add `MissilesInterpolate::PostRead` in `Missiles.h`, with the same
form as the destroyed-time test in `FightersInterpolate::PostRead`
(`Collections/Fighters/Fighters.h`), because missiles use the same -1 sentinel.
It throws `std::ios_base::failure` for any row whose time is neither exactly -1
nor inside `[0, kMissileDestroyTime]`, written so that NaN and both infinities
fail. `engine::ValidateAfterRead` calls a collection's `PostRead` when one
exists (`Engine/Source/Frame/Collections/Collection.h:90`), so no caller
changes.

Reject only; never clamp or replace the value.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/Missiles.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/AGENTS.md`

## In scope

- `Missiles.h`: `MissilesInterpolate::PostRead` and its comment.
- `Missiles/AGENTS.md` `## Invariants`: one bullet stating the range and the
  rejection, as the Fighters and Omnis files do for theirs.

## Out of scope

- The countdown, `kMissileDestroyTime`, and the removal and render code.
- Other missile columns, including the other timers in `MissilesPostRender`, and
  whether a row's dying flag agrees with its time.
- `inject_payload`: `MissilesPostRender::SpawnInfo` carries no destroy time.
- Any version bump: the saved bytes and the simulation results do not change.

## Acceptance criteria

1. A Frame read fails when any missile row's destroy time is NaN, infinite,
   above `kMissileDestroyTime`, or negative other than exactly -1.
2. A failed load leaves the running game unchanged, as the existing `PostRead`
   failures do.
3. Flying, falling, and dying missile rows the simulation wrote still load.
4. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 2: it tightens a check at an existing trust boundary, with the format and
  trust unchanged. It changes no CRC, wire, layout, or threading behavior.
- Reading the diff settles the NaN and infinity cases. For the finite cases,
  `/agent-harness` `edit_frame` commits through the save reader's checks: with a
  live missile row, writing `pLifecycleFlags` 4 and `pDestroyedTimes`
  `1000000000` must return `ok:false` with the frame unchanged, and the same
  edit with `0.35` must succeed and the row must then be removed. These are
  proposed checks; the evidence records no earlier run.
- No unit tests.
