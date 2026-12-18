<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T22:14:34.198Z","dependsOn":["Documents/Plans/Engine/IslandTextureMarkerSeeding.md"],"tier":2} -->
# Make the Island Normals Sync Independent of the Island Scale

## Context

`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Island Outputs` states that
the island scale (`common::IslandScale` of the project's
`kiIslandScalePermille`) multiplies only elevation samples above 0, so "the
sea floor, the underwater threshold, the masks, and the tracked BC textures do
not change with the scale". The `Normals` BC5 output breaks that contract.

In `ExportIslandData` (`DataPacker/Source/ExportJobs/ExportIsland.cpp`), after
`ApplyBeachPass`, `unscaledHeightmap` keeps a copy of the post-BeachPass
heights, then every `rOut.cpuHeightmapData` sample above 0 is multiplied by
`fIslandScale`, while samples at or below 0 stay. The Normals encode calls
`SyncBeachNormals(texture, rOut.cpuHeightmapData, ..., fScaledMetersPerTexel,
fScaledMetersPerTexelY)`, and `SyncBeachNormals` takes central differences of
that partly scaled heightmap divided by the scaled texel pitch
(`fSlopeX`, `fSlopeY`). With scale `s`, source heights `h`, and source pitch
`d`:

- both samples above 0: `(s*h1 - s*h2) / (s*d)`, independent of `s`;
- both samples at or below 0: `(h1 - h2) / (s*d)`, scaled by `1/s`;
- mixed signs across sea level: `(s*h1 - h2) / (s*d)`, a mixture that varies
  with `s`.

`BeachPassMasks::geometryWeight` (`ApplyBeachPass` in
`DataPacker/Source/ExportJobs/Island/BeachPass.cpp`) is nonzero on both sides
of sea level, so the blended normals reach texels that are encoded (above
`common::kfUnderwaterMaskThresholdMeters`). `PublicationIdentity`
(`BakedIsland.json`,
`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`) omits
`kiIslandScalePermille`, so a scale change does not invalidate
`BakedIsland.json` and leaves the tracked Normals encoded at whichever scale
last encoded them. BrokenEngineSandbox currently sets `kiIslandScalePermille`
to a value other than 1000 in
`Projects/BrokenEngineSandbox/Data/TuningConstants.json`, so the tracked
Normals already carry the scale.

The code is unchanged at session baseline
`98cc3737c214dcbcd92925f42e13adf6cf2790d6`; the beach colour-layer change whose
review surfaced it did not touch the Normals path.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it): pass `unscaledHeightmap` and the unscaled texel pitch
(`fMetersPerTexelX`, `fMetersPerTexelY`) to `SyncBeachNormals` instead of
`rOut.cpuHeightmapData` and the scaled pitch, renaming its pitch parameters to
match. Rationale: it makes every slope independent of the scale, so the
documented contract holds; it is the frame `Normals.exr` is already in (Gaea
bakes it before export applies the scale), so the blend mixes like with like;
and land slopes, both samples above 0, stay mathematically the same as today.

Re-encode and republish:

1. Run `git sparse-checkout disable` in the worktree.
2. Make the `SyncBeachNormals` call change and bump
   `ExportIsland::kiTextureVersion` to a value no earlier build used (the
   version-collision note in `DataPacker/Source/ExportJobs/AGENTS.md`
   `## Shared Pipeline`). The chunk payload is unchanged, so the `ExportIsland`
   constructor's `Version(...)` stays. Bumping `ExportIsland::kiTextureVersion`
   alone invalidates `BakedIsland.json` and forces unpublished leaves to dirty
   `ExportIsland::CheckDirty` and re-encode unconditionally.
3. Republish every route with a `/compile` Local generation build of the
   BrokenEngineSandbox client passing `-AllowGaeaExport`; acceptance criterion
   3 is the island re-bake authorization `/compile` requires for that flag.
4. Commit the re-encoded BC textures and rewritten `BakedIsland.json` files
   with the code change.

Exposure: tracked delivered island data (`Engine/Data/Islands/**`, Normals BC5
bytes and each `BakedIsland.json` `textureVersion` and Normals hash), which
every DataPacker run validates. Normals are client-only rendering input, so no
determinism, CRC, replay, wire, or `Frame::kiVersion` effect; heights and the
chunk payload are unchanged.

## Critical files

- `DataPacker/Source/ExportJobs/ExportIsland.cpp` — `SyncBeachNormals`, its
  call in `ExportIslandData`
- `DataPacker/Source/ExportJobs/ExportIsland.h` — `kiTextureVersion`
- `Engine/Data/Islands/**` — re-encoded `Normals.BC5_UNORM_BLOCK` and
  republished `BakedIsland.json`

## In scope

- The heightmap and pitch arguments of the `SyncBeachNormals` call, and the
  pitch parameter names in `SyncBeachNormals`.
- The `kiTextureVersion` value.
- The re-encoded tracked island textures and republished `BakedIsland.json`
  files.

## Out of scope

- The normal algorithm itself (central differences, bilinear blend by
  `geometryWeight`), BeachPass, and the other three BC encodes.
- Adding the island scale to any fingerprint or version.
- The `## Island Outputs` scale sentence, which already states the target
  behavior.
- Texture freshness logic in `ExportIsland::CheckDirty`
  (`DataPacker/Source/ExportJobs/ExportIsland.cpp`) and `PublishedIslandBake`
  (`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`); the texture
  marker machinery is gone and unpublished leaves re-encode unconditionally on
  a `kiTextureVersion` bump.

## Acceptance criteria

1. Static read: `SyncBeachNormals` receives `unscaledHeightmap` and the
   unscaled texel pitch, and no scaled value reaches it.
2. Scale independence: after the step 3 republish, temporarily set
   `kiIslandScalePermille` in
   `Projects/BrokenEngineSandbox/Data/TuningConstants.json` to 1000 and bump
   `kiTextureVersion` to another unused value, build with `-AllowGaeaExport`,
   and compare every `Normals.BC5_UNORM_BLOCK` with the committed step 3 bytes:
   all are byte-identical. Revert both temporary edits and restore
   `Engine/Data/Islands` with `git restore --`. A difference in Normals stops
   the work for re-planning; a difference in another BC output is reported as a
   finding without blocking this Plan.
3. A `/compile` Local generation build of the BrokenEngineSandbox client with
   `-AllowGaeaExport` republishes every route and succeeds, and `git diff`
   over `Engine/Data/Islands` against the claiming session's baseline shows
   only `Normals.BC5_UNORM_BLOCK` bytes changed and, in each
   `BakedIsland.json`, only the `Normals.BC5_UNORM_BLOCK` hashes and
   `textureVersion`. Any other difference stops the work for re-planning.
4. A following `/compile` Local generation build of the client and server
   without `-AllowGaeaExport` succeeds.

## Notes

- Tier 2: one subsystem's tool behavior (the DataPacker Normals encode), with
  the re-encoded Normals bytes, their hashes, and the existing `textureVersion`
  value as its only tracked-data change; no format or validation rule changes.
- The visible change is limited to shoreline and shallow-water texels the
  beach weight touches; a visual check of a shoreline, if wanted, follows
  `.agents/references/visual-verification.md`.
