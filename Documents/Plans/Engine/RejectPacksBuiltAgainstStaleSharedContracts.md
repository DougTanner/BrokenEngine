<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T16:38:32.329Z","dependsOn":[],"tier":3} -->
# Reject Packs Built Against a Different Shared Layout or Bake Contract

## Context

The engine accepts a pack only when its manifest's `DataHeader::iVersion`
equals the compiled `DataHeader::kiVersion` (`Common/DataFile.h`
`ReadManifestChunkTable`, whose failure `Engine/Source/File/PackChunks.cpp`
routes to `FailMissingRequiredAsset`). `kiVersion` is `70 + sizeof(ChunkHeader)`,
and the comment above it limits its manual bump rule to header or payload
layout edits of the pack structs. Two kinds of compile-time contract shared
between pack contents and runtime code fall outside that version:

- `GlobalLayout` (`Engine/Data/Shaders/ShaderGlobalLayout.h`). Every shader
  compiles its uniform-block offsets into its SPIR-V, so the Shader pack's
  bytes depend on this struct. DataPacker re-exports shaders when any header
  under a `Shaders` directory changes (`ExportShader::GetInputFingerprint`,
  `DataPacker/Source/ExportJobs/ExportShader.cpp`), but that fingerprint is a
  DataPacker cache key only: the Shader chunk (`common::ShaderHeader`, written
  in `ExportShader::Export`) carries no layout identity, and
  `ExportShader::kiVersion` (`DataPacker/Source/ExportJobs/ExportShader.h`)
  lives only in DataPacker's cache file names (`ExportJob.cpp` `.v{}.chunk`,
  `.v{}.meta`). Recent `GlobalLayout` field changes did not bump
  `DataHeader::kiVersion` (commits d0b45632e, a30500be1, cee09d595, 1196c2a5f,
  ac7788a49, 71cdb5f06), consistent with the rule's wording.
- Bake constants the runtime also reads. `common::kfShoreSdfMaxMeters`
  (`Common/DataFile.h`) is baked into the island heightmap shore-distance
  channel (`DataPacker/Source/ExportJobs/ExportIsland.cpp`,
  `DataPacker/Source/ExportJobs/Island/BeachPass.cpp`) and also used at
  runtime (`Engine/Source/Frame/IslandTerrain.cpp`,
  `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp` clear value,
  `GlobalLayout::fWaterBeachShoreSdfMaxInverse`). Commit d0b45632e changed it
  from 60 to 120 and bumped `ExportIsland::kiVersion`, which makes DataPacker
  re-export islands, but that version also never reaches the pack or the
  runtime check (`ExportIsland.h` folds only `kiIslandScalePermille`).

Observed effect: a Shader or Island pack exported before such a change, with
an unchanged `DataHeader::kiVersion`, loads with no error. The supported
`--data-directory` launch option (`Engine/Source/LaunchOptions.cpp`,
documented in `Engine/Source/AGENTS.md`) selects any existing directory, so a
stale export directory is reachable without hand-editing files. The
agent-harness preflight (`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
`Get-ExpectedPackVersion`, `Get-PackManifestVersions`) compares only
`kiVersion` and does not detect it either. Concrete case: removing two floats
ahead of `f2ParticlesBasisShift` in `GlobalLayout` shifts it by 8 bytes, so a
stale `ParticlesUpdate.comp` reads `f2ShadowTextureSizeInverse` (positive
reciprocals published by `Engine/Source/Graphics/Render/GlobalUniforms.cpp`)
as the per-frame camera-cell shift and drifts every live particle. A stale
Island pack shades beach waves against a 60 m shore-distance ceiling while the
runtime assumes 120 m.

Root cause (confirmed by inspection): the only stale-pack check the runtime
performs is `DataHeader::kiVersion`, and no current mechanism folds a shared
shader-layout or bake-contract identity into a value that check, or any other
runtime check, compares.

## Design

The executing session chooses the mechanism; options the author sees, with
the author's recommendation last:

1. Manual rule: extend the `DataHeader::kiVersion` bump rule to cover
   `GlobalLayout` and runtime-shared bake constants, and record it beside
   `GlobalLayout` and the shared constants. Cheapest; relies on every author
   remembering, which six prior `GlobalLayout` changes show does not happen.
2. Compile-time fold: derive part of `DataHeader::kiVersion` (or a second
   per-type version stored in the manifest) from values both DataPacker and
   the engine compile, e.g. `sizeof(GlobalLayout)` plus a per-type contract
   constant in `Common/` for bake constants. Automatic for size changes only;
   same-size reorders and constant changes still need a manual bump.
3. Content fingerprint: DataPacker writes a fingerprint of the shared
   contract (for shaders, the `ShaderGlobalLayout.h` content or a
   `GlobalLayout` member/offset hash; for islands, the per-job version or
   bake-constant set) into the manifest or chunk header, and the engine
   compares it with the same value computed at its own build time. Catches
   every change; needs the engine to compute the identical fingerprint.

The author's recommendation is to evaluate option 3 for `GlobalLayout` first,
since the failure there is silent and recurring, and to apply the smallest
mechanism that covers both listed contracts; whichever is chosen, keep one
version scheme (no compatibility path) and make an older pack fail through
the existing `FailMissingRequiredAsset` route. A design that needs the engine
to read DataPacker-only constants (`ExportJob` per-job versions) moves the
shared value into `Common/` rather than adding a DataPacker dependency.

## Critical files

- `Common/DataFile.h` — `DataHeader::kiVersion`, its bump-rule comment,
  `ReadManifestChunkTable`, `common::ShaderHeader`, `kfShoreSdfMaxMeters`.
- `Engine/Data/Shaders/ShaderGlobalLayout.h` — `GlobalLayout`.
- `DataPacker/Source/ExportJobs/ExportShader.cpp`, `ExportShader.h`.
- `DataPacker/Source/ExportJobs/ExportIsland.h`.
- `Engine/Source/File/PackChunks.cpp` — manifest acceptance.
- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1` —
  `Get-ExpectedPackVersion`, only if the chosen mechanism changes what the
  manifest version is or adds a field the preflight must compare.

## In scope

- The stale-pack acceptance check (`ReadManifestChunkTable` and its caller in
  `PackChunks.cpp`) and the manifest/chunk header field or version derivation
  the chosen mechanism needs, written by DataPacker's manifest/chunk export.
- Coverage of the Shader pack against `GlobalLayout` changes and of the Island
  pack against runtime-shared bake constants (`kfShoreSdfMaxMeters`).
- The `DataHeader::kiVersion` comment and the owning `AGENTS.md` text that
  states the bump rule.
- `Invoke-HarnessClaim.ps1` `Get-ExpectedPackVersion` only as needed to keep
  its expected-version derivation matching the chosen scheme.

## Out of scope

- Changing `GlobalLayout` fields, beach-wave or shore-distance behavior.
- DataPacker cache invalidation (`ExportJob` `.chunk`/`.meta` versioning,
  `GetInputFingerprint`), which already re-exports correctly.
- Other export types and other shared headers, unless the chosen mechanism
  covers them at no added cost.
- Server-to-client or save/replay formats.

## Acceptance criteria

- A Shader pack exported before a `GlobalLayout` field change, launched with
  `--data-directory` pointing at it, fails at startup through the asset-load
  failure path instead of loading.
- An Island pack exported before a `kfShoreSdfMaxMeters` change is rejected
  the same way.
- A fresh full export loads and runs normally; the agent-harness preflight
  still passes on fresh data and reports a mismatch on the stale directory.

Risk tier: 3 — changes the `.pack`/manifest version contract
(serialization/data format) across DataPacker, Common, and the engine.

## Notes

- Changing the version scheme invalidates every existing export; a full
  re-export follows (`/compile` Local generation build).
- No live setup reproduced the stale load in a harness run; the evidence is
  code inspection plus the commit history above.
