<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:51:53.696Z","dependsOn":[],"tier":3} -->
# Remove the Beach Stream Crossings Colour Layer

## Context

The island beach bake writes four colour layers into each leaf's `Color`
texture in `SyncBeachColor`
(`DataPacker/Source/ExportJobs/ExportIsland.cpp`): stream crossings, the
strandline, the soft damp band, and (through `BeachPassMasks::duneWeight` from
`ApplyBeachPass` in `DataPacker/Source/ExportJobs/Island/BeachPass.cpp`) dune
grass clumps. The stream-crossings layer darkens texels inside a zone that
reaches `kfStreamCarryMeters` inland of the run-up line, wherever the route
flow mask, sampled at the texel and marched inland along the shore-distance
gradient in `kfStreamStepMeters` steps, passes the
`kfStreamFlowLow`..`kfStreamFlowHigh` ramp; `kpfStreamScale` and
`kfStreamStrength` set the darkening. Its constants are `static constexpr`
locals at the top of `SyncBeachColor`.

The layer's only input beyond the shared beach fields is the `flow` vector:
`EncodeMaterialMasks` box-averages the cropped Flow (A) channel of the material
masks to elevation resolution and returns it, and `ExportIsland::Export`
passes it to `SyncBeachColor`, which reads it only inside the stream-crossings
block. Nothing else reads the returned vector. The Flow channel itself stays
packed into `Masks` (A) and stays in `ExportIsland::GetTextureFingerprint`'s
route inputs (`Flow.png`), because the Masks encode still reads it;
`Documents/Features/Graphics/IslandFlowMaskUsage.md` owns why it is kept.

The user, signing off the change that added the four layers, asked for a
follow-up that removes Stream Crossings.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `SyncBeachColor`, delete the stream-crossings constants, the
   stream-crossings block (zone, raw-height gate, inland flow march, and
   darkening), the `flow` parameter, and any local only that block reads
   (such as `fInverseMetersPerTexel`); keep the sand blend, strandline, and
   soft damp code and their order unchanged. Update the function's leading
   comment so it no longer names stream crossings.
2. In `EncodeMaterialMasks`, delete the Flow box-average and return nothing;
   update its leading comment. In `ExportIsland::Export`, drop the `flow`
   local, the argument, and the "Runs before Color" comment clause that exists
   only for it. Keep the Masks encode, including its Flow (A) channel,
   byte-identical.
3. Remove `ExportIsland.cpp` includes or `BeachPass.h` declarations that
   become unused only because of this removal (check `SampleFieldBilinear`,
   `kBeachTuning.fBeachMaxHeightMeters`, and
   `kBeachTuning.fBeachHeightFadeStartMeters` uses in `ExportIsland.cpp`; a
   declaration other code still reads stays).
4. Version bumps: removing the layer changes Color bytes through an exporter
   behavior that `GetTextureFingerprint` does not cover, so bump the version
   or versions the `## Island Outputs` and `## Versioning` rules of
   `DataPacker/Source/ExportJobs/Island/AGENTS.md` require at claim time
   (today that sentence requires both `ExportIsland::kiTextureVersion` and the
   `ExportIsland` constructor's `Version(...)`;
   `Documents/Plans/Engine/IslandTextureMarkerSeeding.md` may have narrowed it
   to `kiTextureVersion` alone). Pick values no other build used, per
   `DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`.
5. Re-encode and republish: `kiTextureVersion` is part of every route's
   publication identity (`PublicationIdentity` in
   `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`), so every
   tracked `BakedIsland.json` becomes invalid and an ordinary run fails until
   republished. Run `git sparse-checkout disable` in the worktree, then a
   `/compile` Local generation build of the BrokenEngineSandbox client with
   `-AllowGaeaExport` (acceptance criterion 3 is the island re-bake
   authorization `/compile` requires for that flag), and commit the rewritten
   `Engine/Data/Islands` files with the code change.
6. Update the `## Island Outputs` paragraph of
   `DataPacker/Source/ExportJobs/Island/AGENTS.md` so it no longer lists
   darkened stream crossings, the flow-mask read inside the encode, or
   stream-crossing constants.

Exposure: tracked delivered island data (each leaf's `Color.BC7_UNORM_BLOCK`
and `BakedIsland.json`) and the Islands pack contents, whose chunk content
CRCs reach the client/server pack integrity token (the map thumbnail derives
from Color). Chunk heights, hulls, and the mesh are unchanged, so no
`Frame::kiVersion` change, determinism/CRC, replay, or wire effect is expected.
No shader, runtime, threading, or allocation change.

## Critical files

- `DataPacker/Source/ExportJobs/ExportIsland.cpp` — `SyncBeachColor`,
  `EncodeMaterialMasks`, `ExportIsland::Export`
- `DataPacker/Source/ExportJobs/ExportIsland.h` — `kiTextureVersion` and the
  constructor's `Version(...)`
- `DataPacker/Source/ExportJobs/Island/AGENTS.md` — `## Island Outputs`
- `Engine/Data/Islands/**/Color.BC7_UNORM_BLOCK` and
  `Engine/Data/Islands/**/BakedIsland.json` — re-encoded and republished

## In scope

- The stream-crossings constants, block, and `flow` parameter of
  `SyncBeachColor`, and its leading comment.
- The Flow box-average, return value, and leading comment of
  `EncodeMaterialMasks`; the `flow` local, argument, and its comment clause in
  `ExportIsland::Export`.
- Includes and declarations made unused only by this removal.
- The version bump or bumps the Island `AGENTS.md` rule requires.
- The re-encoded `Color.BC7_UNORM_BLOCK` and republished `BakedIsland.json`
  files under `Engine/Data/Islands`.
- The `## Island Outputs` paragraph of the Island `AGENTS.md`.

## Out of scope

- The strandline, soft damp, dune grass, and wave exposure layers and their
  constants, and exposing any beach value as tuning
  (`Documents/Plans/Engine/BeachColorLayersTuningJson.md`).
- The Flow (A) channel of `Masks`, `Flow.png` in the texture fingerprint, and
  `Documents/Features/Graphics/IslandFlowMaskUsage.md`.
- Beach heights, `BeachPassMasks` fields, `GetBeachPassFingerprint`, and the
  marker-seeding logic in `ExportIsland::CheckDirty`.
- Any delivered leaf file other than `Color.BC7_UNORM_BLOCK` and
  `BakedIsland.json`.

## Acceptance criteria

1. Static read: `ExportIsland.cpp` contains no stream-crossings constant or
   code, `SyncBeachColor` has no `flow` parameter, and `EncodeMaterialMasks`
   returns nothing.
2. A `/compile` Local generation build of the BrokenEngineSandbox client with
   `-AllowGaeaExport` republishes every route and succeeds.
3. `git status` over `Engine/Data/Islands` shows only `Color.BC7_UNORM_BLOCK`
   and `BakedIsland.json` files changed; every `Masks`, `Normals`, and
   `AmbientOcclusion` BC file and every geometry input is byte-identical. Any
   other changed file stops the work for re-planning.
4. A following `/compile` Local generation build of the client and server
   without `-AllowGaeaExport` succeeds.
5. Visual: by `.agents/references/visual-verification.md`, the user confirms in
   the client that beaches show no darkened stream lines crossing the sand,
   while the strandline, damp band, and dune clumps look as before.

## Notes

- Tier 3, trigger: serialization or data layout — the change rewrites tracked
  delivered island textures and every route's publication identity, which
  every DataPacker run validates, and changes Islands pack contents that feed
  the client/server pack integrity token.
