<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T16:17:04.565Z","dependsOn":[],"tier":2} -->
# Keep the Omni Animation Clock Finite for Zero-Duration Clips

## Context

A valid zero-duration animation clip would turn the Omni animation clock into
NaN.

- `OmnisInterpolate::Update`
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp:98-105`)
  calls `AnimationData::AdvanceLoopingTime` for any model present in
  `gAnimationDataMap`, without testing the clip's duration.
- `AnimationData::AdvanceLoopingTime`
  (`Engine/Source/Graphics/AnimationData.cpp:226-235`) calls
  `std::fmod(time, duration)` once the time reaches the duration. With a `0.0f`
  duration the divisor is zero and the result is NaN. Every later tick keeps
  it: NaN plus the delta is NaN, and `NaN >= duration` is false.
- The other two callers already avoid this: `LoopingAnimationData` in
  `Battleships.cpp:137` and `Fighters.cpp:239` (both under
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/`) returns null unless
  `mpAnimations[0].fDuration > 0.0f`, and those rows keep their previous time.

`0.0f` is a valid duration: the glTF exporter starts a clip at `0.0f` and raises
it to the latest keyframe time
(`DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp:159,182,219`), so
a clip keyed only at time zero keeps it, and `AnimationData::Load` accepts it.

Today's data does not reach the defect, because neither Omni model
(`kuiOmniFleetModel`, `kuiOmniRandomModel` in
`Collections/Ships/ShipModels.h:11-12`) has animations. If one did, the NaN
would stay in the client-only `OmnisInterpolate::pAnimationTimes`:
`FindKeyframePair` (`AnimationData.cpp:12-34`) given NaN selects the last
keyframe, in bounds.

Origin: a pre-existing leftover found while reviewing load-time validation of
animation clip fields. No acceptance criterion of that change is unmet.

## Design

Skip the looping step when the first clip's duration is not above zero, leaving
the row's time unchanged as Battleships and Fighters do. Use exactly one of the
two placements in `## Unresolved decisions`.

Exposure: client-only (`BT_CLIENT`) visual state outside the CRC. No change to
determinism, serialization, `.pack` format, replay, wire, threading,
allocation, or shaders.

## Unresolved decisions

Where the test goes. Both placements give the same result for Omnis, and the
executing session chooses. Recommendation: the shared guard. The division by
zero is inside `AdvanceLoopingTime`, so one test there removes the cause for
every caller, while the per-caller test would add a third copy of the check
Battleships and Fighters already repeat.

- **Per-caller test**: `OmnisInterpolate::Update` tests
  `mpAnimations[0].fDuration > 0.0f` before calling `AdvanceLoopingTime`. This
  matches the other two callers and changes only the game file. A future caller
  must remember the same test.
- **Shared guard**: `AdvanceLoopingTime` returns the time it was given when the
  duration is not above zero. This covers every caller, present and future, and
  changes only the engine file. The Battleships and Fighters duration tests
  become redundant but stay correct.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp`
  — `OmnisInterpolate::Update` (per-caller test)
- `Engine/Source/Graphics/AnimationData.cpp` —
  `AnimationData::AdvanceLoopingTime` (shared guard)

## In scope

- The chosen one of: the animation-clock block of `OmnisInterpolate::Update`, or
  the body of `AnimationData::AdvanceLoopingTime`.

## Out of scope

- Rejecting or altering `0.0f` durations in `AnimationData::Load` or DataPacker.
- Changing the Battleships or Fighters duration tests.
- Adding animated Omni assets or zero-duration test data.

## Acceptance criteria

1. Static read: no path from `OmnisInterpolate::Update` reaches `std::fmod` with
   a zero divisor, and a zero-duration clip leaves the row's animation time
   unchanged.
2. Static read: a clip with a duration above zero advances and loops as before.
3. The `BrokenEngineSandbox` client builds with zero warnings and errors; the
   shared guard also needs a clean `ModelViewer` build.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): either placement changes one
  subsystem's client-only runtime behavior and no surface Tier 2 excludes.
- No live check applies: no current Omni model has animations.
