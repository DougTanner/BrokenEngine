<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:51:44.698Z","dependsOn":[],"tier":1} -->
# Island versioning routes texture-affecting behavior changes to the texture version

## Context

`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning` states that "a
payload layout change, or an exporter behavior change that fingerprint misses,
bumps that constructor's `Version(...)`", meaning the Island job version the
`ExportIsland` constructor computes (`Version(...)` in
`DataPacker/Source/ExportJobs/ExportIsland.h`). That bump re-packs chunks only:

- The BC texture marker path is keyed by `ExportIsland::kiTextureVersion` alone
  (`ExportIsland::GetTextureMarkerPath`), and `ExportIsland::GetTextureFingerprint`
  folds `kiTextureVersion` and `GetBeachPassFingerprint()` but no job version.
- `ExportIsland::AreTexturesFresh` returns `true` for every published leaf
  (`IsPublishedIslandLeaf`) before any marker check.
- `PublicationIdentity` in
  `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp` folds the bake,
  split, and texture versions and the BeachPass fingerprint but no job version,
  so `BakedIsland.json` stays valid after a job-version bump.

BeachPass heights and weights feed the BC encode: `ExportIsland` synchronizes
`Normals`, `AmbientOcclusion`, `Color`, and `Masks` to them (same file,
`## Island Outputs`). So a BeachPass behavior change the fingerprints miss, such
as an algorithm edit or a structural-literal edit in
`DataPacker/Source/ExportJobs/Island/BeachPass.cpp`, versioned as the doc
prescribes, re-packs the chunks while the tracked BC textures and the
publications stay stale. The rule entered the doc in commit 751102f2f.

Folding the job version into the texture marker or the publication identity is
not the fix: the texture stage deliberately excludes the chunk version so a
chunk-payload bump cannot rewrite the tracked textures (the comment in
`ExportIsland::GetTextureMarkerPath`, and the BC-outputs paragraph of
`## Versioning`).

## Design

The author recommends a documentation-only fix that routes these changes to
the existing owner. `kiTextureVersion` already joins both the texture marker
and the publication identity, so bumping it invalidates the publication, and
an authoring run (`BT_DATAPACKER_ALLOW_GAEA_EXPORT=1`) re-encodes the textures
and republishes. Rewrite the `## Versioning` sentence so that an exporter
behavior change the fingerprints miss bumps the constructor's `Version(...)`
and, when it can also change texture bytes (any BeachPass behavior change,
because BeachPass output feeds the BC encode), also bumps `kiTextureVersion`.
Rewrap only the edited paragraph.

## Critical files

- `DataPacker/Source/ExportJobs/Island/AGENTS.md`

## In scope

- The `## Versioning` paragraph in `DataPacker/Source/ExportJobs/Island/AGENTS.md`
  that prescribes the `Version(...)` bump for an exporter behavior change the
  fingerprint misses.

## Out of scope

- Any C++ change, including the texture marker, `PublicationIdentity`, the
  version constants, and `GetBeachPassFingerprint()`.
- Bumping any version now; no behavior change is pending.
- Hashing more BeachPass values into the fingerprint.
- Other `AGENTS.md` files.

## Risk triggers and invariants

- Tier 1 trigger: documentation only; no code, data, or format changes.
- The text keeps the existing invariant that a chunk-payload-only bump never
  re-encodes the tracked BC textures.

## Acceptance criteria

1. `## Versioning` tells a reader that a behavior change the fingerprints miss
   which can change texture bytes, including any BeachPass behavior change,
   bumps `kiTextureVersion` as well as the constructor's `Version(...)`, and
   still states that a chunk-payload-only change leaves `kiTextureVersion`
   alone.
2. The static-checks runner reports no failure for the edited file.

## Notes

- The wording names owning identifiers only and copies no version number.
