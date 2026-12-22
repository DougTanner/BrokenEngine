<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:04:17.530Z","dependsOn":[],"tier":2} -->
# Carry hex shield rows forward with the default member copy

## Context

`HexShieldsInterpolate` keeps every column from the previous frame, but two
lists together say so, confirmed by reading the code:

- `PersistentMembers()`
  (`Engine/Source/Frame/Collections/HexShields/HexShields.h:65-68`) names five
  of the ten `Members()` entries, which `AllocateAndCopyMembers`
  (`CollectionMemory.h`) copies.
- `HexShieldsInterpolate::Update` (`HexShieldsUpdate.cpp:10-27`) copies the
  other five by hand, unchanged: `pf4Transforms`, `pf4TransformNormals`,
  `pf4Directions`, `pfVertexIntensities`, and `pfFragmentIntensities`.

Without `PersistentMembers()`, `AllocateAndCopyMembers` copies every `Members()`
entry, including arrays of column pointers, over the same rows. The split
therefore gains nothing, and a new column must be placed in one of the two lists
or it is not carried forward. `AreaLights` and `Billboards` are also written by
their owner through `Sync`, and already use the full copy with an empty
`Update`.

This is a cleanup with no visible effect. Its run time was not measured, so this
Plan claims no speed improvement.

## Design

Recommended correction:

1. Remove `HexShieldsInterpolate::PersistentMembers()`.
2. Empty the body of `HexShieldsInterpolate::Update`. Keep the function, because
   every collection must declare `Update`.
3. In `HexShields/AGENTS.md` `## Unique Aspects`, remove the "Interpolate
   `Update` is not a stub" bullet and replace the "Asymmetric propagation"
   bullet with the behavior that remains: every column carries forward through
   the default full-member copy, then `Sync` overwrites all but the type index,
   so a shield whose owner skips `Sync` keeps its last values.

Every update path runs `AllocateAndCopy` from the same previous frame just
before `Update`, in both the simulation tick (`FrameBase.cpp:294-295`) and
render interpolation (`RenderInterpolation.cpp:250-251`), and the owner's `Sync`
runs after both. The values `Sync` and rendering see are therefore unchanged.

## Critical files

- `Engine/Source/Frame/Collections/HexShields/HexShields.h`
- `Engine/Source/Frame/Collections/HexShields/HexShieldsUpdate.cpp`
- `Engine/Source/Frame/Collections/HexShields/AGENTS.md`

## In scope

- `HexShieldsInterpolate::PersistentMembers()`.
- The body of `HexShieldsInterpolate::Update`.
- The two `HexShields/AGENTS.md` bullets named in `## Design`.

## Out of scope

- The columns, `Members()`, `SyncData`, `Sync`, `HexShieldsPostRender`, and
  shield rendering.
- When the owning collection calls `Sync`.
- Other collections and the shared collection helpers.

## Acceptance criteria

- `Members()` is the only list that decides which `HexShieldsInterpolate`
  columns carry forward: there is no `PersistentMembers()`, and `Update` has an
  empty body.
- `Members()` and `Sync` are unchanged.
- `HexShields/AGENTS.md` describes the full copy and still says a shield keeps
  its last values when `Sync` does not run.
- The client builds.

## Notes

- Tier 2, trigger: it changes how one collection carries its rows forward and
  removes a public accessor that the shared copy helper detects. The data layout
  does not change.
- Hex shields compile only under `BT_CLIENT`, so there is no CRC, wire, grid
  save, or replay exposure and no version bump.
- `Documents/Plans/Engine/SimplifyExplosionRowHandling.md` makes a similar
  change to explosions. The two share no files and can land in either order. Its
  `## Context` names HexShields among the collections that declare
  `PersistentMembers()`; that example is out of date once this Plan lands, but
  nothing in its design depends on it.
