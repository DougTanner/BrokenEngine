<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:42:55.320Z","dependsOn":[],"tier":3} -->
# Remove the unused explosion trail delay

## Context

`ExplosionType::trailDelayTime`
(`Engine/Source/Frame/Collections/Explosions/Explosions.h:66`) delays an
explosion's smoke trails. It defaults to zero and nothing sets it: no explosion
type registered under `Projects/BrokenEngineSandbox/Source/` names it, so the
delay is always zero.

The `ExplosionsInterpolate::pfTimePercents` column (`Explosions.h:114`) exists
only to scale that delay. `ExplosionsPostRender::Spawn` stores it
(`ExplosionsSpawn.cpp:49`), and its only readers are:

- `ExplosionsInterpolate::Update` (`ExplosionsUpdate.cpp:18`), which uses it in
  the delay terms of `trailEndTime` (line 33) and `fTrailPercent` (line 47);
- `ExplosionsPostRender::Destroy` (`Explosions.cpp:85`), which uses it in the
  delay term of `trailEndTime` (line 93).

The column is therefore allocated, stored, and copied forward with every
explosion row for a term that is always zero. No current behavior is wrong.

An over-engineering review of a change to explosion trail timing suggested the
removal. It was made, built, and run in that session: all 250 trail releases
logged in a live client run had zero intensity. A code review then found that
removing a collection column is a data-layout change, which is Tier 3, while the
session's change was Tier 2. The removal was accepted as valid work, taken back
out, and recorded here. The back-out was checked: `Explosions.h` and the feature
document below went back to their earlier content, and the other files to their
content from before the removal.

## Design

Recommended: remove the option and the column together, because the column has no
use once the option is gone.

1. In `Explosions.h`, delete `ExplosionType::trailDelayTime`, the
   `pfTimePercents` declaration, and its entry in
   `ExplosionsInterpolate::Members()`. Keep the order of the other entries.
2. In `ExplosionsPostRender::Spawn`, delete the `pfTimePercents` store.
3. In `ExplosionsInterpolate::Update`, delete the `fTimePercent` local. The
   trail end time becomes `pTrailTimes[j][i]`, and `fTrailPercent` becomes the
   explosion time in float seconds divided by `pTrailTimes[j][i]`. `rType`
   stays: `fTrailGravity` is read from it.
4. In `ExplosionsPostRender::Destroy`, delete the `fTimePercent` local and the
   delay term, then the `iTypeIndex` and `rType` locals, which nothing else
   there reads.
5. In `Documents/Features/Graphics/HeatDistortionAndShockwave.md`, whose step 9
   reads `pfTimePercents`:
   - add `ExplosionsInterpolate::pfTimePercents` to the step 0 list of columns
     to re-add, and change the wording there that counts two columns;
   - correct the "Why" bullet that names time percents as existing explosion
     data (line 28), so it says that only the start times exist and that step 0
     re-adds the rest.

`Update` and `Destroy` must keep converting the trail end with
`common::FloatSecondsToNanoseconds`, so both still agree on the tick a trail
ends.

The alternative is to keep the column for the heat distortion feature. That is
not recommended: the feature is not scheduled, and its step 0 already re-adds
two other explosion columns that were removed for having no reader.

## Critical files

- `Engine/Source/Frame/Collections/Explosions/Explosions.h`
- `Engine/Source/Frame/Collections/Explosions/Explosions.cpp`
- `Engine/Source/Frame/Collections/Explosions/ExplosionsUpdate.cpp`
- `Engine/Source/Frame/Collections/Explosions/ExplosionsSpawn.cpp`
- `Documents/Features/Graphics/HeatDistortionAndShockwave.md`

## In scope

- `ExplosionType::trailDelayTime`.
- `ExplosionsInterpolate::pfTimePercents`, its `Members()` entry, and its store
  in `ExplosionsPostRender::Spawn`.
- In `ExplosionsInterpolate::Update` and `ExplosionsPostRender::Destroy`, the
  delay terms and the locals that the removal leaves unused.
- Step 0 and the existing-data "Why" bullet of `HeatDistortionAndShockwave.md`.

## Out of scope

- `ExplosionsPostRender::SpawnInfo::fTimePercent`. `Spawn` still uses it for the
  secondary puff delays, the trail times, and the flipbook particle, and four
  game callers set it.
- Every other explosion column, trail timing value, and tuning wrapper.
- `Frame::kiVersion` and the network protocol version (see `## Notes`).
- Everything else in `HeatDistortionAndShockwave.md`, including its other
  outdated line numbers and names.

## Acceptance criteria

- No reference to `trailDelayTime` remains in tracked code, and
  `pfTimePercents` remains only in `HeatDistortionAndShockwave.md`.
- By code read, `Members()` lists exactly the remaining Interpolate columns, in
  their earlier order, and
  `.agents/scripts/Invoke-CollectionLayoutCheck.ps1` reports no violation.
- By code read, every trail's start time, end time, fade, position, and release
  tick are the same as before, because the removed delay was always zero.
- `HeatDistortionAndShockwave.md` step 0 re-adds every explosion column its step
  9 reads that no longer exists, and its "Why" section does not call time
  percents existing data.
- The BrokenEngineSandbox client and server targets build.

## Notes

- Tier 3. Trigger: removing a collection column changes data layout
  (`.agents/references/risk-tiers.md`), including the tuple that
  `CollectionsWrite` and `CollectionsRead` walk through
  `ExplosionsInterpolate::Members()`.
- No version bump is needed. The collection compiles only under `BT_CLIENT`. It
  is in `Collections()` but not in `ServerCollections()`, which the shared CRC,
  `ServerRead`, and `kiFrameBaseVersion` use. Grid saves and replay streams are
  written and read only by the server, whose frame has no explosion columns.
- The line numbers above are a guide; find each site by its symbol.
