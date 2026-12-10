<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T22:14:29.371Z","dependsOn":[],"tier":2} -->
# Stop CheckDirty Vouching for Unencoded Island Textures

## Context

`ExportIsland::CheckDirty`
(`DataPacker/Source/ExportJobs/ExportIsland.cpp`) first calls
`ExportJob::CheckDirty`. When that base check reports the chunk clean, an
unpublished leaf (`!IsPublishedIslandLeaf(mInputPath)`) whose texture marker
(`GetTextureMarkerPath()`, named `<leaf>.t<kiTextureVersion>.textures`) does
not exist but whose four BC outputs exist (`AreTextureOutputsPresent()`) gets
the marker written with the current `GetTextureFingerprint()`. The comment
there says a clean chunk cache proves the committed textures match the current
inputs. `AreTexturesFresh()` then reads that marker back as a match, so
`mbDirty` stays false and `Export()` never runs.

That proof does not hold for a `kiTextureVersion` bump. Neither the chunk
version (the `ExportIsland` constructor's `Version(...)`) nor
`ExportIsland::GetInputFingerprint` includes `kiTextureVersion`, so a bump
leaves the base check clean while moving the marker to a new, absent path. The
seeding then writes a marker carrying the new `textureVersion` for textures
encoded by the old code, and `ExportIsland::HasAuthorTextureProof` accepts it,
so `WritePublication`
(`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`) republishes
`BakedIsland.json` with the new `textureVersion` over the old BC bytes.

Reachable path, by code reading: a `kiTextureVersion` bump invalidates every
publication (`PublicationIdentity` includes `textureVersion`), so only a run
with `BT_DATAPACKER_ALLOW_GAEA_EXPORT=1` proceeds, and in that run the leaves
are unpublished. When an earlier authorized run on the same inputs and chunk
version left a clean chunk cache entry (the unpublished-leaf input fingerprint
omits the Color and AO hashes a published leaf's includes, so the entry must
come from an earlier authorized run), `ExportJob::CheckDirty` is clean and the
seeding fires. This path was established by reading the code; no run has
reproduced it yet. The base `CheckDirty` comment in `ExportIsland::CheckDirty`
itself states that the texture stage must dirty the job on a `kiTextureVersion`
bump, so the seeding contradicts the function's own stated contract.

The seeding exists unchanged at session baseline
`98cc3737c214dcbcd92925f42e13adf6cf2790d6` and in the squashed history root, so
it predates the beach colour-layer change whose review surfaced it. That change
works around it by documenting, in
`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Island Outputs`, that a
texture-only BeachPass constant change bumps the `ExportIsland` constructor's
`Version(...)` as well as `kiTextureVersion`.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it): delete the marker-seeding block and its comment from
`ExportIsland::CheckDirty`, so a texture marker is written only by
`ExportIsland::UpdateCacheMetadata` after a complete `Export()`. Rationale: the
marker and the chunk entries live in the same cache directory, so a cache wipe
removes both and the base check is already dirty; the remaining case where the
chunk is clean and the marker absent is a `kiTextureVersion` bump (or a marker
deleted by hand), and both of those must re-encode. Before deleting, confirm by
reading `HasAuthorTextureProof`'s callers (`WritePublication`, the adoption
check in `BakeRoute.cpp`) that no ordinary unauthorized path relies on the
seeded marker; surface any such path for re-planning instead of widening the
change.

Then rewrite the `## Island Outputs` sentence in
`DataPacker/Source/ExportJobs/Island/AGENTS.md` that has a texture-only
constant change bump the constructor `Version(...)` as well, so an exporter
change that `GetTextureFingerprint()` misses and that alters only the BC
textures bumps only `kiTextureVersion`, and an exporter change that
`ExportIsland::GetInputFingerprint` misses and that alters the chunk payload
bumps the constructor version. State that rule under `## Versioning`, in the
paragraph describing `kiTextureVersion` and the constructor `Version(...)`, and
leave `## Island Outputs` naming the constants outside
`GetBeachPassFingerprint()` with only a link to that rule. Rationale:
`## Versioning` owns which version a change bumps, but today `## Island Outputs`
states the paired bump rule and points to `## Versioning`, which describes the
two versions independently; a progressive-disclosure review of the change that
added the sentence reported this misplacement, and that change deferred it to
this rewrite.

Exposure: DataPacker cache freshness only. No chunk payload, BC byte,
`.pack` format, version constant, determinism/CRC, replay, wire, or runtime
change. Run `git sparse-checkout disable` in the worktree before any step that
writes `Engine/Data/Islands`.

## Critical files

- `DataPacker/Source/ExportJobs/ExportIsland.cpp` — `ExportIsland::CheckDirty`
- `DataPacker/Source/ExportJobs/Island/AGENTS.md` — `## Island Outputs`,
  `## Versioning`

## In scope

- The marker-seeding `if` block and its comment in `ExportIsland::CheckDirty`.
- The `## Island Outputs` sentence on which versions a texture-only BeachPass
  constant change bumps, reduced to a link to `## Versioning`.
- The `## Versioning` paragraph describing `kiTextureVersion` and the
  constructor `Version(...)`, gaining that bump rule.

## Out of scope

- Any change to `kiTextureVersion`, the constructor `Version(...)`,
  `GetTextureFingerprint`, `GetInputFingerprint`, or the marker naming.
- Publication identity, adoption, or `HasAuthorTextureProof` logic.
- Any tracked file under `Engine/Data/Islands`.
- Island normal scale dependence
  (`Documents/Plans/Engine/IslandNormalsScaleInvariance.md`).

## Acceptance criteria

1. Static read: no code path in `ExportIsland` writes the texture marker except
   `UpdateCacheMetadata`.
2. A `/compile` Local generation build of the client and server without
   `-AllowGaeaExport` succeeds.

## Notes

- Tier 2: one subsystem's tool behavior (DataPacker island cache freshness),
  with no format, version, or tracked-data change.
