<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:37:07.502Z","dependsOn":[],"tier":2} -->
# Gaea 2 Algorithmic Beaches

## Context

`DataPacker` currently invokes Gaea 2
(`DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp`), and
`Engine/Data/Islands/Island.terrain` still applies automatic coastline
elevation shaping (`#205 Combine` blending `#362 Constant` via `#941 Sea:Shore
-> #513 Shore Mask -> #883 Blur + #797 Math`, followed by `#867 Blur`).
`ApplyBeachPass`, `ComputeSignedShoreDistance`, and `SubdivideBeachBand` in
`DataPacker/Source/ExportJobs/Island/` therefore run on top of Gaea-shaped
coastlines instead of owning the full shoreline profile.

Gaea 3 migration is deferred in
`Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md` because Gaea
3 Public Beta disables CLI Swarm export. Programmatic beach and coastline
generation proceeds on Gaea 2 now so coastlines, foreshore slopes, and
submerged bars are controlled algorithmically in `DataPacker`.

## Design

1. **Remove Gaea-side automatic coastline elevation shaping in Gaea 2
   `Engine/Data/Islands/Island.terrain`**:
   - Run `git sparse-checkout disable` before editing
     `Engine/Data/Islands/Island.terrain` per root `AGENTS.md`.
   - Edit `Engine/Data/Islands/Island.terrain` using `/gaea2-load`,
     `/gaea2-modify`, `/gaea2-save`, and `/gaea-run`:
     - Bypass `#205 (Combine)` by wiring `382:Out` directly to `217:In` and
       `435:Input2`.
     - Bypass `#867 (Blur)` by wiring `217:Out` directly to `895:In`.
     - Keep `Sea #941` (preserving `ReadArchetypeSeaLevel` and
       `kfGaeaSeaLevelDefault` in
       `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp` and
       `common::kfSeaBottomMeters` in `Common/DataFile.h`).
     - Keep `941:Shore -> 513 -> 797 -> 218 -> 631 -> 553` feeding `#989 Sand`
       and `#248:Mask` (`Color.png`).
     - Preserve all 10 DataPacker raw export outputs (`kpcIntermediateFiles` in
       `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`:
       `AmbientOcclusion.r16`, `Color.png`, `Elevation.r32`, `Normals.exr`,
       `Flow.png`, `Rock.png`, `Sand.png`, `Snow.png`, `Mesh.gltf`,
       `Mesh.bin`), the single `Route #410` node, and `Mesher #309`
       (`GaeaArchetype.cpp`).

2. **Extend DataPacker programmatic beach and coastline generation**:
   - In `DataPacker/Source/ExportJobs/Island/BeachPass.{h,cpp}`,
     `DataPacker/Source/ExportJobs/Island/SubdivideBeachBand.{h,cpp}`,
     `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`, and
     `DataPacker/Source/ExportJobs/ExportIsland.{h,cpp}`:
     - Expand `ApplyBeachPass`, `ComputeSignedShoreDistance`, and
       `SubdivideBeachBand` to own the full algorithmic coastline profile,
       foreshore/Dean profile, submerged bars, and shoreline mesh subdivision
       without relying on Gaea `#205`/`#867` shaping.
     - Preserve `common::kfUnderwaterMaskThresholdMeters` (`Common/DataFile.h`),
       `common::kfIslandScale` (`Common/DataFile.h`), `kiElevationDivisor`
       (`DataPacker/Source/ExportJobs/ExportIsland.h`), T-junction-free
       topology (`SubdivideBeachBand.h`), and all existing `.pack` chunk
       formats (`AmbientOcclusion`, `Color`, `Normals`, `Masks`,
       `Elevation.r32`, `MeshProcessed.bin`, `BakedDimensions.json`,
       `BakedIsland.json`).
     - Follow `DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning`:
       bump `kiBakeVersion` / `kiSplitVersion` in `BakeRoute.cpp` as owned by
       the changed stages, and bump `Frame::kiVersion` when landing changed
       `BeachPass.h` constants.

3. **Re-bake islands and verify visually**:
   - Build `DataPacker` Release and re-bake `Engine/Data/Islands/01/`, `02/`,
     and `03/` via `/compile` with `-AllowGaeaExport` (user-authorized) using
     Gaea 2.
   - Verify rendered coastlines, beaches, and underwater transitions in-engine
     per `.agents/references/visual-verification.md` with user sign-off.

## Critical files

- `Engine/Data/Islands/Island.terrain`
- `Engine/Data/Islands/01/`, `02/`, `03/` (re-baked island outputs)
- `DataPacker/Source/ExportJobs/Island/BeachPass.h`
- `DataPacker/Source/ExportJobs/Island/BeachPass.cpp`
- `DataPacker/Source/ExportJobs/Island/SubdivideBeachBand.h`
- `DataPacker/Source/ExportJobs/Island/SubdivideBeachBand.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`
- `DataPacker/Source/ExportJobs/ExportIsland.h`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp` (read-only contract
  reference)
- `DataPacker/Source/ExportJobs/Island/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.h` (`Frame::kiVersion`, if
  `BeachPass.h` constants change)

## In scope

- Bypassing `#205 (Combine)` and `#867 (Blur)` in Gaea 2
  `Engine/Data/Islands/Island.terrain` (`382:Out -> 217:In, 435:Input2` and
  `217:Out -> 895:In`) while preserving `Sea #941`, the `Sand.png` /
  `Color.png` mask chain, all 10 raw export outputs, `Route #410`, and
  `Mesher #309`.
- Extending `ApplyBeachPass`, `ComputeSignedShoreDistance`,
  `SubdivideBeachBand`, `BakeRoute.cpp`, and `ExportIsland.{h,cpp}` to own the
  full algorithmic coastline profile, foreshore/Dean profile, submerged bars,
  and shoreline mesh subdivision, plus the owning version bumps per
  `DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning`.
- Re-baking `Engine/Data/Islands/01/`, `02/`, and `03/` with Gaea 2 via
  `/compile` (`-AllowGaeaExport`) and completing in-engine visual verification.

## Out of scope

- Migrating `Engine/Data/Islands/Island.terrain` or `DataPacker` to Gaea 3
  (deferred in
  `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md`).
- Changing `.pack` chunk serialization formats, `common::IslandHeader` layout,
  or runtime island shaders.
- Changing simulation or gameplay determinism/CRC logic (beyond the documented
  `Frame::kiVersion` bump if `BeachPass.h` constants change).
- Modifying `.agents/skills/gaea2-*`, `.agents/skills/gaea3-*`, or
  `.agents/skills/gaea-run/`.

## Risk triggers and invariants

- **Tier 2**: Scoped offline DataPacker island pipeline and tracked island
  assets; no runtime `.pack` format, serialization layout, or gameplay
  determinism logic changes.
- Every texel processed by `ApplyBeachPass` stays on its original side of
  `common::kfUnderwaterMaskThresholdMeters`, and `SubdivideBeachBand` preserves
  T-junction-free topology (`SubdivideBeachBand.h`).
- `Sea #941`, `Route #410`, `Mesher #309`, and all 10 `kpcIntermediateFiles`
  outputs remain present and wired in `Engine/Data/Islands/Island.terrain`, and
  the baked sea floor continues to match `common::kfSeaBottomMeters`.
- `git sparse-checkout disable` is required before modifying
  `Engine/Data/Islands/Island.terrain`, and `-AllowGaeaExport` is required for
  DataPacker Gaea export runs.

## Acceptance criteria

- `Engine/Data/Islands/Island.terrain` loads cleanly in `/gaea2-load` with
  `382:Out` wired directly to `217:In` and `435:Input2`, `217:Out` wired
  directly to `895:In`, and `Sea #941`, `Sand.png` / `#248:Mask`, `Route #410`,
  `Mesher #309`, and all 10 export outputs intact.
- `DataPacker` Release builds cleanly via `/compile`, and re-baking
  `Engine/Data/Islands/01/`, `02/`, and `03/` via `/compile`
  (`-AllowGaeaExport`) succeeds with zero `BeachPass`, `SubdivideBeachBand`, or
  sea-floor assertion errors, producing valid `.pack` chunks and baked leaf
  outputs.
- Engine client builds and renders the re-baked islands cleanly; in-engine
  visual verification (`.agents/references/visual-verification.md`) confirms
  algorithmic coastlines, beaches, and underwater transitions render as
  intended with user sign-off.
