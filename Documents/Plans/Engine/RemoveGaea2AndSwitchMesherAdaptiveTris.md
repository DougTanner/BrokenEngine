<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T02:32:13.703Z","dependsOn":[],"tier":3} -->
# Remove Gaea 2 Completely and Switch Island Mesher to Gaea 3 AdaptiveTris

## Context

In the current session, the user asked to keep `Mesher #309` on Gaea 3's
default `Topology: "Tris"` (`VerticesPerSide: 1024`) for the standalone
unlinked Gaea 3 island archetype (`Engine/Data/Islands/IslandGaea3.terrain`)
and to file a follow-up Plan to:

1. Remove Gaea 2 completely once the Gaea 3 island cutover is ready (zero
   backward-compatibility paths per root `AGENTS.md`).
2. Switch island `Mesher` generation and DataPacker mesh patching from
   `Topology: "Tris"` (`VerticesPerSide`) to Gaea 3's `AdaptiveTris`
   (`AdaptiveTargetVertices`).

Verified codebase and Gaea `3.0.0.3000` facts:

- **DataPacker Gaea 2 executable and CLI coupling**:
  - `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp:6-7,100-126`
    (`ResolveGaeaExecutable`, `kpwcGaeaDefaultPath`, `kpcGaeaEnvVar`) resolves
    `GAEA2_PATH` and defaults to
    `C:\Program Files\QuadSpinner\Gaea 2\Gaea.Swarm.exe`, with matching header
    comments in `DataPacker/Source/ExportJobs/Island/GaeaArchetype.h:5-11`.
  - `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp:265-274`
    (`RunGaeaExport`) invokes `Gaea.Swarm.exe` with Gaea 2 lowercase flags
    (`--silent`, `--Filename`, `--buildpath`, `--resolution`, `--vars`), and
    `BakeRoute.cpp:289` directs failures to `/gaea2-diagnose`.
  - `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md`
    (`## Deferred Gaea 3 DataPacker Cutover Requirements`) documents the Gaea 3
    cutover requirements: `GAEA3_PATH`,
    `C:\Program Files\QuadSpinner\Gaea 3\Gaea.Swarm.exe`, PascalCase CLI flags
    (`--Silent`, `--Filename`, `--BuildPath`, `--Resolution`, `--Vars`), nested
    `BuildDefinition` layout, and bumping `kiBakeVersion` (`BakeRoute.cpp:38`,
    currently `28`).
  - `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp:128-148`
    (`ReadArchetypeSeaLevel`) already falls back to
    `kfGaeaSeaLevelDefault = 0.1f` (`:12`) when an archetype omits a `Sea`
    node; `Engine/Data/Islands/Island.terrain` already has no `Sea` node.
- **Mesher `Topology` and `AdaptiveTris` contract**:
  - In `Engine/Data/Islands/Island.terrain:1665-1673` (`Mesher #309`), Gaea 2
    authored `VerticesPerSide: 1024`, `ArtifactReduction: "Med"`,
    `CreateUVs: true`, and `UVOrigin: "TopLeft"` with `Topology` omitted.
  - Direct metadata inspection of Gaea `3.0.0.3000` `Gaea.Nodes.dll`
    (`QuadSpinner.Gaea.Nodes.Mesher`) confirms that Gaea 3 removed
    `ArtifactReduction` and `CreateUVs` (replaced by `UVMode`, with `"Global"`
    matching `CreateUVs: true`), changed the default `Topology` from
    `AdaptiveTris` to `Tris`, and exposes both `VerticesPerSide` (used by
    `Tris`) and `AdaptiveTargetVertices` (used by `AdaptiveTris`).
  - `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp:43-67`
    (`PatchArchetypeMesherResolution`), called from `PatchedArchetype`
    (`:173-176`) and `BakeIslandIntermediates.cpp:193-200`
    (`optionalMeshResolution` from optional `Island.json` key
    `"meshResolution"`, erased from Gaea vars in `BakeRoute.cpp:232`),
    currently writes `rJson["VerticesPerSide"]` onto any node whose `$type`
    contains `"Mesher"`. None of `Engine/Data/Islands/01/Island.json`,
    `02/Island.json`, or `03/Island.json` currently sets `"meshResolution"`.
  - `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp:386-579`
    (`LoadMesherMesh`) enforces `TINYGLTF_MODE_TRIANGLES` (`:409`), float3
    `POSITION`, and non-degenerate triangle indices, then runs
    `SubdivideBeachBand` (`:562-570`) with `kfBeachSubdivisionMinMeters`,
    `kfBeachSubdivisionMaxMeters`, `kfBeachSubdivisionMaxEdgeMeters`, and
    `kiBeachSubdivisionMaxDepth` (`:43-46`), logging a warning if any triangle
    hits `kiBeachSubdivisionMaxDepth` (`:574-577`, potential T-junction cracks).
    Adaptive triangulation produces larger triangles over flat terrain and must
    be verified not to trip `iDepthCapHits` across the beach band.
- **Gaea 3.0.0.3000 Swarm edition gate**:
  - Running `Gaea.Swarm.exe` on Gaea `3.0.0.3000` Community Edition currently
    exits with code `45` (`swarm.edition-gated` in `Invoke-Gaea.ps1:824`):
    `Build Swarm only works with Professional Edition and higher. Use the Build
    command in the Build menu in Gaea.` Headless DataPacker re-baking requires
    Gaea 3 Professional Edition or higher.
- **Tracked Gaea 2 assets, skills, docs, and comments**:
  - Tracked islands: `Engine/Data/Islands/Island.terrain` (Gaea 2 archetype),
    `Engine/Data/Islands/IslandGaea3.terrain` (standalone unlinked Gaea 3
    archetype), and `Engine/Data/Islands/01/` (10 routes), `02/` (2 routes),
    and `03/` (1 route), whose `Island.json` files all select
    `"archetype": "Island"`.
  - Gaea 2 skills: `.agents/skills/gaea2-diagnose/`, `gaea2-load/`,
    `gaea2-modify/`, `gaea2-save/`, and `gaea2-shared/`. Notably,
    `.agents/skills/gaea-run/SKILL.md:25,31,36-46,60` currently invokes
    `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1`, which imports
    `Gaea2PythonCommon.psm1` (`:565`) and `decode_gaea_err.py` (`:190`) and
    supports `-Version 2` and `-Version 3`. Removing `gaea2-*` requires moving
    `Invoke-Gaea.ps1` and its run contract into `.agents/skills/gaea3-shared/`
    (or `.agents/skills/gaea-run/`), dropping `-Version 2` and Gaea 2 Python
    helpers, and routing log decoding to the pure-PowerShell
    `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3DecodeErr.ps1`.
  - Remaining Gaea 2 references: `.gitignore:17-18`,
    `.agents/scripts/Detect-Python.ps1:13`,
    `.agents/skills/external-skill-creator/references/authoring.md:86`,
    `.agents/skills/gaea3-diagnose/SKILL.md:95`,
    `.agents/skills/gaea3-shared/references/node-conventions.md:3`,
    `README.md:39-47`, `Documents/FreshMachineSetup.md:25,32`,
    `Common/DataFile.h:18`, `Engine/Source/Graphics/CameraBase.cpp:820`, and
    `Engine/Source/Graphics/Managers/BufferManager.h:87`.

## Unresolved decisions

1. **Gaea 3 Professional Edition Swarm CLI gate**:
   - **Option 1**: Confirm Gaea 3 Professional Edition (or higher) is activated
     so `Gaea.Swarm.exe` succeeds headlessly during DataPacker baking. Pros:
     full end-to-end automated DataPacker cutover, re-bake of all 13 routes,
     and clean removal of Gaea 2 in one cut. Cons: requires a Gaea 3
     Professional license before claiming this Plan.
   - **Option 2**: If preflight `Invoke-Gaea.ps1 -Mode Swarm` still returns
     exit `45`, defer this Plan (`plan unclaim`) until Gaea 3 Professional
     Edition is active. Pros: avoids breaking DataPacker island authoring while
     headless Gaea 3 Swarm is unavailable. Cons: keeps Gaea 2 around until the
     license is active.
   - **Recommendation**: Run a preflight Gaea 3 Swarm check before making
     edits; proceed under Option 1 once Swarm exits `0`, otherwise stop and
     confirm deferral (Option 2) with the user.

2. **`AdaptiveTargetVertices` budget and `Island.json` `"meshResolution"`
   contract**:
   - **Option 1**: Set `Mesher #309` to `Topology: "AdaptiveTris"` with an
     explicit `AdaptiveTargetVertices` value (starting from a value benchmarked
     against the current `VerticesPerSide: 1024` mesh vertex/triangle counts
     and visual shoreline/ridge fidelity) and update DataPacker's optional
     `Island.json` override (`PatchArchetypeMesherResolution`) to patch
     `AdaptiveTargetVertices` (and remove `VerticesPerSide` patching). Pros:
     retains per-island density override capability for `AdaptiveTris`. Cons:
     changes the meaning/units of `meshResolution` (total target vertices
     instead of vertices per side, so renaming the key to e.g.
     `meshTargetVertices` avoids unit confusion).
   - **Option 2**: Set `Mesher #309` to `Topology: "AdaptiveTris"` with the
     tuned `AdaptiveTargetVertices` authored in `Island.terrain`, and remove
     the unused `meshResolution` / `optionalMeshResolution` /
     `PatchArchetypeMesherResolution` plumbing from DataPacker (`01/`–`03/`
     never set it). Pros: smaller DataPacker surface (KISS/YAGNI) with no
     ambiguous key rename. Cons: requires editing the archetype or re-adding a
     key if per-island target vertex counts are later wanted.
   - **Recommendation**: Confirm the target `AdaptiveTargetVertices` value and
     whether to keep (Option 1, renamed for target vertices) or remove
     (Option 2) the optional `Island.json` override during Tier-3 plan grill.

3. **Finalized Gaea 3 archetype cutover and `-AllowGaeaExport` authorization**:
   - Confirm that `Engine/Data/Islands/IslandGaea3.terrain` is ready to replace
     `Engine/Data/Islands/Island.terrain` (with `IslandGaea3.terrain` deleted
     after promotion so one canonical `Island.terrain` remains) and obtain
     explicit user authorization for `/compile` `-AllowGaeaExport` before
     re-baking `Engine/Data/Islands/01/`, `02/`, and `03/`.

## Design

Author's recommendation (the claiming session's Tier-3 plan review and grill
may refine these steps):

1. **Preflight and sparse checkout**:
   - Verify Gaea 3 `Gaea.Swarm.exe` runs headlessly without exit `45`.
   - Run `git sparse-checkout disable` in the worktree before touching
     `Engine/Data/Islands/`.

2. **Promote Gaea 3 archetype and switch `Mesher #309` to `AdaptiveTris`**:
   - Replace `Engine/Data/Islands/Island.terrain` with the finalized Gaea 3
     archetype from `Engine/Data/Islands/IslandGaea3.terrain`, and delete
     `Engine/Data/Islands/IslandGaea3.terrain`.
   - Update `Mesher #309` in `Engine/Data/Islands/Island.terrain` to
     `"Topology": "AdaptiveTris"`, `"UVMode": "Global"`,
     `"UVOrigin": "TopLeft"`, `"Format": "GLTF"`, `"Scale": "Meter"`, and the
     approved `"AdaptiveTargetVertices"` value (dropping `VerticesPerSide`,
     which applies to `Tris`, and any Gaea 2-only `ArtifactReduction` /
     `CreateUVs` keys).
   - Verify `BuildDefinition` in `Island.terrain` carries the intended Gaea 3
     nested sizing (`Sizing.Resolution: 8192`, `Output.ColorSpace: "sRGB"`)
     and `Export #520` (`Normals`) explicitly sets `"Format": "EXR"`.
   - Validate the resulting `.terrain` with `Invoke-Gaea3Load.ps1` and
     `Invoke-Gaea3Validate.ps1`.

3. **Cut DataPacker over exclusively to Gaea 3 and `AdaptiveTris`**:
   - `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp` and `.h`:
     - Replace `GAEA2_PATH` and the Gaea 2 default executable path with
       `GAEA3_PATH` and `C:\Program Files\QuadSpinner\Gaea 3\Gaea.Swarm.exe`;
       update error text and comments with zero Gaea 2 fallback.
     - Update `PatchArchetype` / `PatchArchetypeMesherResolution` (or remove
       the unused override per `## Unresolved decisions` #2) to match Gaea 3
       `AdaptiveTris` (`AdaptiveTargetVertices`) and verify `PatchedArchetype`
       and `ArchetypeIdentity` (`:186-219`) handle Gaea 3's `State.Viewport`,
       `Metadata`, and `BuildDefinition` structure cleanly without false
       identity drift.
     - Verify `PatchArchetypeSeeds` (`:18-41`) does not corrupt Gaea 3
       `Nodes.V3.Colorize` nodes (only overwriting already-present numeric
       `Seed` keys) and verify `ReadArchetypeSeaLevel` (`:128-148`) remains
       accurate for the finalized Gaea 3 archetype.
   - `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`:
     - Switch `RunGaeaExport` (`:265-274`) to Gaea 3 PascalCase CLI flags
       (`--Silent`, `--Filename`, `--BuildPath`, `--Resolution`, `--Vars`),
       keeping `BT_DATAPACKER_ALLOW_GAEA_EXPORT`,
       `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT`, and
       `BT_DATAPACKER_FORBID_GAEA_EXPORT` intact.
     - Update `:289` diagnostic text from `/gaea2-diagnose` to
       `/gaea3-diagnose`.
     - Bump `kiBakeVersion` (`:38`) to a fresh unused integer
       (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`).
     - Verify `LoadMesherMesh` (`:386-579`) and `SubdivideBeachBand`
       (`:562-570`) accept Gaea 3 `AdaptiveTris` glTF output cleanly with
       `iDepthCapHits == 0` across all routes (and inspect vertex/triangle
       counts and shoreline smoothness).
   - `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp` and
     `BakeIslandIntermediatesInternal.h`:
     - Align `"meshResolution"` / `optionalMeshResolution` with the resolved
       choice from `## Unresolved decisions` #2.

4. **Re-bake tracked islands and bump frame version**:
   - With explicit user authorization, build and run DataPacker via `/compile`
     `-AllowGaeaExport` to re-bake and republish `Engine/Data/Islands/01/`,
     `02/`, and `03/` (all 13 routes, updating `BakedIsland.json`, geometry
     inputs, and tracked BC textures).
   - Bump the base literal of `Frame::kiVersion` in
     `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:224` per
     `Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation`, because
     re-baking the island set changes regenerated terrain and placement hulls
     for saved games.

5. **Remove Gaea 2 skills, scripts, and stale references**:
   - Move `Invoke-Gaea.ps1` and the run-wrapper section of
     `wrapper-contract.md` from `.agents/skills/gaea2-shared/` into
     `.agents/skills/gaea3-shared/` (or `.agents/skills/gaea-run/`), drop all
     `-Version 2` / `GAEA2_PATH` / Gaea 2 log-root / `Gaea2PythonCommon.psm1`
     code, and decode Gaea 3 logs through
     `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3DecodeErr.ps1` so
     `/gaea-run` requires no Python.
   - Update `.agents/skills/gaea-run/SKILL.md` to target Gaea 3 exclusively
     and point at the moved script and contract.
   - Delete `.agents/skills/gaea2-diagnose/`, `.agents/skills/gaea2-load/`,
     `.agents/skills/gaea2-modify/`, `.agents/skills/gaea2-save/`, and
     `.agents/skills/gaea2-shared/` (remembering `.claude/skills` is a symlink
     to `.agents/skills`).
   - Clean up Gaea 2 references in `.gitignore:17-18`,
     `.agents/scripts/Detect-Python.ps1:13`,
     `.agents/skills/external-skill-creator/references/authoring.md:86`,
     `.agents/skills/gaea3-diagnose/SKILL.md:95`,
     `.agents/skills/gaea3-shared/references/node-conventions.md:3`,
     `DataPacker/Source/ExportJobs/Island/AGENTS.md`, `README.md:39-47`,
     `Documents/FreshMachineSetup.md:25,32`, `Common/DataFile.h:18`,
     `Engine/Source/Graphics/CameraBase.cpp:820`,
     `Engine/Source/Graphics/Managers/BufferManager.h:87`, and update or retire
     `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md`.

## Critical files

- `Engine/Data/Islands/Island.terrain`
- `Engine/Data/Islands/IslandGaea3.terrain`
- `Engine/Data/Islands/01/Island.json`
- `Engine/Data/Islands/02/Island.json`
- `Engine/Data/Islands/03/Island.json`
- `DataPacker/Source/ExportJobs/Island/GaeaArchetype.h`
- `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediatesInternal.h`
- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`
- `DataPacker/Source/ExportJobs/Island/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`
- `.agents/skills/gaea-run/SKILL.md`
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1`
- `.agents/skills/gaea2-shared/references/wrapper-contract.md`
- `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3DecodeErr.ps1`
- `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md`
- `README.md`
- `Documents/FreshMachineSetup.md`

## In scope

- Replacing `Engine/Data/Islands/Island.terrain` with the Gaea 3 archetype
  (`Engine/Data/Islands/IslandGaea3.terrain`) and deleting
  `Engine/Data/Islands/IslandGaea3.terrain`.
- Switching `Mesher #309` in `Engine/Data/Islands/Island.terrain` from
  `Topology: "Tris"` (`VerticesPerSide`) to `Topology: "AdaptiveTris"`
  (`AdaptiveTargetVertices`), and updating DataPacker's mesh-resolution
  patching (`GaeaArchetype.{h,cpp}`, `BakeRoute.cpp`,
  `BakeIslandIntermediates.cpp`, `BakeIslandIntermediatesInternal.h`).
- Cutting `DataPacker` (`GaeaArchetype.{h,cpp}`, `BakeRoute.cpp`) over
  exclusively to Gaea 3 (`GAEA3_PATH`, Gaea 3 install path, PascalCase Swarm
  CLI flags, `kiBakeVersion` bump, `/gaea3-diagnose` diagnostic), with zero
  Gaea 2 fallback paths.
- Re-baking and republishing `Engine/Data/Islands/01/`, `02/`, and `03/` via
  authorized Gaea 3 Swarm export and bumping `Frame::kiVersion` in
  `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`.
- Removing all `.agents/skills/gaea2-*` skill packages, migrating
  `Invoke-Gaea.ps1` and `/gaea-run` to Gaea 3-only pure-PowerShell execution
  under `.agents/skills/gaea3-shared/` (or `gaea-run`), and removing stale
  Gaea 2 references from `.gitignore`, `Detect-Python.ps1`, `README.md`,
  `Documents/FreshMachineSetup.md`,
  `DataPacker/Source/ExportJobs/Island/AGENTS.md`, `Common/DataFile.h:18`,
  `Engine/Source/Graphics/CameraBase.cpp:820`,
  `Engine/Source/Graphics/Managers/BufferManager.h:87`, and
  `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md`.

## Out of scope

- Changing `SubdivideBeachBand` algorithm design beyond verifying and
  addressing `AdaptiveTris` compatibility, or altering `BeachPass` tuning
  constants (`DataPacker/Source/ExportJobs/Island/BeachPass.{h,cpp}`).
- Changing runtime Vulkan terrain shaders (`Engine/Data/Shaders/Terrain/`) or
  `common::IslandHeader` binary chunk payload layout (`Common/DataFile.h`).
- Adding backward-compatibility flags, dual Gaea 2/Gaea 3 code paths, or
  fallback paths for Gaea 2.
- Editing private project repositories (`Projects/Coretide/`,
  `Projects/CoretideSurvivors/`).

## Acceptance criteria

- Zero references to `GAEA2_PATH`, `Gaea 2`, `gaea2-*`, or Gaea 2 Swarm CLI
  flags remain in `DataPacker/`, `.agents/skills/`, `.agents/scripts/`,
  `.gitignore`, `README.md`, `Documents/FreshMachineSetup.md`, or tracked
  engine comments (`Common/DataFile.h`, `CameraBase.cpp`, `BufferManager.h`),
  and `.agents/skills/gaea2-*` directories are completely removed.
- `Engine/Data/Islands/Island.terrain` is a valid Gaea 3 `.terrain` passing
  `Invoke-Gaea3Load.ps1` and `Invoke-Gaea3Validate.ps1`, with `Mesher #309`
  configured for `Topology: "AdaptiveTris"` and `AdaptiveTargetVertices`, and
  `Engine/Data/Islands/IslandGaea3.terrain` is removed.
- `Invoke-Gaea.ps1` (at its Gaea 3 location) runs `-Mode Swarm` and `-Mode Gui`
  for Gaea 3 without `-Version 2` or Python dependencies, and `/gaea-run` plus
  changed `.agents/skills/` packages pass `/external-skill-creator` validation
  and `Invoke-StaticChecks.ps1`.
- Authorized `/compile` with `-AllowGaeaExport` builds `DataPacker`,
  `BrokenEngineSandbox` (client and server), re-bakes and republishes all 13
  routes across `Engine/Data/Islands/01/`, `02/`, and `03/` via Gaea 3
  `Gaea.Swarm.exe` with `iDepthCapHits == 0` in `LoadMesherMesh` /
  `SubdivideBeachBand`, and a subsequent warm `/compile` run without
  `-AllowGaeaExport` succeeds cleanly with zero dirty island routes.
- `Frame::kiVersion` in `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`
  is bumped to invalidate saves against the re-baked island set.
- Rendered islands using the Gaea 3 `AdaptiveTris` meshes and re-baked textures
  pass visual verification per `.agents/references/visual-verification.md`
  (shoreline continuity, triangle density / no cracks, elevation and material
  fidelity, user visual sign-off).

## Notes

- **Risk tier**: Tier 3 — spans independently owned subsystems
  (`DataPacker/Source/ExportJobs/Island/`, `Engine/Data/Islands/`,
  `Projects/BrokenEngineSandbox/Source/Frame/`, `.agents/skills/gaea*`),
  changes serialized island `.pack` / `BakedIsland.json` / `MeshProcessed.bin`
  outputs, and touches save compatibility and deterministic island placement
  (`Frame::kiVersion` bump per `Engine/Source/Frame/AGENTS.md`
  `## Terrain and Navigation`; `.agents/references/risk-tiers.md`).
- **Sparse checkout**: Session worktrees skip `Engine/Data/Islands/` by
  default; run `git sparse-checkout disable` before editing or replacing files
  under `Engine/Data/Islands/`.
- **Build authorization**: Do not pass `-AllowGaeaExport` to `/compile` without
  explicit user authorization (`/compile` `## Inputs`).
- **Version collision guard**: Pick a `kiBakeVersion` value in
  `BakeRoute.cpp:38` that no prior unlanded or reverted build used
  (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`).
