# Gaea 3 Island Migration and Reefs

## Status and Unblock Trigger

Deferred from active `/next-plan` execution because Gaea 3 Public Beta
(`3.0.0.2820`) disables command-line Swarm export (`Invoke-Gaea.ps1 -Mode Swarm
-Version 3` returns `status: blocked`, `code: beta-export-disabled`,
`exitCode: 1`, empty `CRASH_SWARM_*.txt`; `guide.html` states `Export
temporarily disabled`). Programmatic beach work proceeds on Gaea 2 in
`Documents/Plans/Engine/Gaea2AlgorithmicBeaches.md` in the meantime.

**Unblock trigger**: Once a Gaea 3 release enables CLI Swarm export
(`Invoke-Gaea.ps1 -Mode Swarm -Version 3` succeeds), promote this investigation
into one or two executable Plans under `Documents/Plans/Engine/` via
`.agents/scripts/New-PlanFile.ps1` (graph repair + reef iteration, and
DataPacker Gaea 3 cutover).

## Context

Auto-migrating the island archetype from Gaea 2
(`C:\Users\dougt\Documents\BrokenEngine\Temp\Island.2.0.terrain`, version
`2.3.1.0`, 150 nodes, 190 edges) to Gaea 3
(`C:\Users\dougt\Documents\BrokenEngine\Temp\Island.3.0.terrain`, version
`3.0.0.2820`, 150 nodes, 190 edges) produced a broken graph recorded in
`C:\Users\dougt\Documents\BrokenEngine\Temp\MigrationReport_Island.html`.

When Gaea 3 CLI export is available, the goals are:

1. Repair the Gaea 2 to Gaea 3 migration regressions in `Island.3.0.terrain`.
2. Ensure Gaea 3 outputs clean island elevation and material/underwater masks
   without Gaea-side automatic coastline elevation shaping, matching the
   DataPacker algorithmic beach contract.
3. Iterate island reef sandbanks using Gaea 3's `Dunes` (and related sandbank)
   nodes until they match or exceed Gaea 2 quality, with user visual sign-off.
4. Cut `DataPacker` over exclusively to Gaea 3 with zero Gaea 2 compatibility
   paths, replace `Engine/Data/Islands/Island.terrain`, and re-bake tracked
   islands.

## Confirmed Diagnosis Findings

Differential inspection of `Island.2.0.terrain` vs `Island.3.0.terrain` and
`MigrationReport_Island.html` confirmed every migration regression and graph
contract:

### Broken Migrations (3 `Requires attention` Nodes)

1. **`Edge #382 -> Mask`** (`QuadSpinner.Gaea.Nodes.Mask`):
   - `MigrationReport_Island.html` rows 1, 15-18, 88-90: renamed `Out` to
     `Shape` (retaining `Type: PrimaryOut`, `IsExporting: true`), added an
     unconnected `Out` (`PrimaryOut`), and rewired both downstream edges
     (`382:Out -> 382:Shape`) feeding `Sea #941:In` and `Combine #205:In`.
   - Dropped Gaea 2 properties `Size: 0.31915694`, `Pixels: 133`, and
     `Softness: 1.0`, keeping only `Feather: 1.0`.
   - `Gaea.Nodes.dll` metadata confirms `QuadSpinner.Gaea.Nodes.Mask` exposes
     `Style`, `Feather`, `UseThreshold`, `Threshold`, `ThresholdFeather`,
     `InvertThreshold`, `InvertMask`, and `Opacity` (no `Size`/`Pixels`).
   - `guide.html` (lines 302-312) and `Shore #513` (already `Mask` in Gaea 2,
     wired via `513:Out -> 883:In, 797:In` with unconnected `513:Shape`)
     confirm `:Out` carries the masked input heightfield while `:Shape` outputs
     only the procedural mask shape, discarding `#743` terrain input.
   - Saved thumbnail
     `C:\Users\dougt\Documents\BrokenEngine\Temp\Island.3.0.jpg` (`1024x548`,
     sampled R channel `[84..109]` across 3904 samples) confirms a smooth
     featureless radial gradient blob matching raw `Mask:Shape` rather than an
     eroded island heightfield.

2. **`Edge #835 -> Mask`** (`QuadSpinner.Gaea.Nodes.Mask`):
   - `MigrationReport_Island.html` rows 3, 52, 55-60, 62-64, 109-111: identical
     `:Out -> :Shape` rename and rewiring across all 6 downstream edges
     (`Route #410:In` and `Transform` nodes `#100:In`, `#101:In`, `#103:In`,
     `#104:In`, `#105:In`), discarding `Cone #308` input.
   - Dropped `Size: 0.14466076` and kept zero properties.
   - Together, `#382` (2 edges) and `#835` (6 edges) account for all 8
     connection diffs in the entire migrated graph.

3. **`DuneSea #449 -> Dunes`** (`QuadSpinner.Gaea.Nodes.Dunes`):
   - `MigrationReport_Island.html` rows 2, 31-32, 99-103: dropped all 8 Gaea 2
     `DuneSea` properties (`Scale: 0.5`, `DuneType: "C"`, `Chaos: "High"`,
     `Undulation: "High"`, `Height: 1.0`, `Softness: 5`, `Sharpness: 1.0`,
     `Seed: 56007`), keeping zero properties and adding ports `SandIn`,
     `Emitter`, `Removal`, `Wear`, and `Sand`.
   - `Gaea.Nodes.dll` metadata confirms `QuadSpinner.Gaea.Nodes.Dunes` is a
     simulation node (`Duration`, `FeatureScale`, `ProfileAsymmetry`,
     `WindAzimuth`, `ReposeAngle`, `Amount`, `Emission`, `Removal`,
     `SandInMode`); `In` is unconnected in `Island.3.0.terrain`.

### Clean Migrations (12 Type-Migrated Nodes + Unchanged/Updated Nodes)

- `SatMap -> Nodes.V3.Colorize` (`#132`, `#259`, `#665`, `#744`, `#760`,
  `#950`): each mapped `Library`/`LibraryItem` to a `CLUT` GUID and preserved
  `Range`.
- `EasyErosion -> Wizard` (`#487`, `#622`): set `Type: "Recipes"`, preserved
  other properties.
- `Autolevel -> Adjust` (`#377`): set `Autolevel: true`.
- `Clip -> Adjust` (`#706`, `#879`): mapped `Max` (`0.101`, `0.1`) to `Clip.Y`.
- `Cone -> Gradient` (`#308`): set `Type: "Cone"`.
- `Mountain` (`#381`, `#934`, `#412`, `#530`, `#988`): set `Mode: "Classic"`.
- `Shore #513` (`Mask`): already `Mask` in Gaea 2; kept `513:Out` wiring
  intact, added unconnected `Shape` port.
- `Combine` and `Swirl #203`: no properties dropped in JSON.
- All 9 DataPacker export nodes (`#352 Color`, `#456 Elevation`,
  `#520 Normals`, `#719 AmbientOcclusion`, `#839 Snow`, `#628 Rock`,
  `#310 Flow`, `#989 Sand`, `#309 Mesher`, producing the 10 raw export outputs
  since `#309 Mesher` emits both `Mesh.gltf` and `Mesh.bin`), `Route #410`, and
  `Sea #941` migrated cleanly.

### Graph Topology and Coastline/Reef Chains

- **Main island elevation spine**: `#743 (Adjust) -> #382 (Edge/Mask):In`;
  `382:Shape` (broken; should be `382:Out`) feeds `#941 (Sea):In` and
  `#205 (Combine):In -> #217 (Math) -> #867 (Blur) -> #895 (Snow) ->
  #252 (Math) -> #180 (Elevation)` (which feeds all 9 export chains).
- **Island footprint / route spine**: `#308 (Cone/Gradient) ->
  #835 (Edge/Mask):In`; `835:Shape` (broken; should be `835:Out`) feeds
  `#410 (Route)` directly and via `#100/#101/#103/#104/#105` transforms;
  `#410:Out` multiplies `#299:b`, `#856:b`, `#625:b`, and `#252:b`.
- **Live reef / underwater branch**: `#990/#380/#874` +
  `#273/#178/#203 (Swirl)` -> `#613` -> `#299 (b=#410)` -> `#738` ->
  `#435 (Input2=#205)` -> `#824 (Erosion2)` -> `#879 (Clip Max 0.1)` ->
  `#217:b`.
- **Disconnected `DuneSea/Dunes` branch** (disconnected in both
  `Island.2.0.terrain` and `Island.3.0.terrain`):
  `#449 (DuneSea/Dunes) -> #572 (Combine, no Input2) -> #817 (Adjust) ->
  #837 (Shear) -> #772 (Erosion2) -> #208 (Adjust, 0 outgoing edges)`.
- **Automatic coastline chain**:
  `#941 (Sea):Shore -> #513 (Shore Mask) -> #883 (Blur) + #797 (Math)` feeds
  both elevation shaping (`#205:Mask` blending `#362 Constant 0.1`, `#867:Mask`)
  and the sand material mask (`#218 -> #631 -> #553 -> #248:Mask`,
  `#989 Sand`). `ReadArchetypeSeaLevel` in
  `DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp` requires a
  `QuadSpinner.Gaea.Nodes.Sea` node unless the sea-level contract is updated at
  DataPacker cutover.

### Tooling and Environment Probes

- `Invoke-Gaea3Load.ps1` on `Island.3.0.terrain`: `status: pass`, `code: ok`,
  `versionDrift: unchanged (3.0.0.2820)`, `warnings: []`.
- `Invoke-Gaea2Load.ps1` on `Island.2.0.terrain`: `status: pass`, `code: ok`,
  `Nodes: 150 Edges: 190 Notes: 0`.
- `Invoke-Gaea.ps1 -Mode Swarm -Version 3`: `status: blocked`,
  `code: beta-export-disabled` (`exitCode: 1`).
- `Invoke-Gaea.ps1 -Mode Gui -Version 3`: returned `status: pass`, `code: ok`,
  0 node cook errors in `%LOCALAPPDATA%\QuadSpinner\Gaea\3.0\Logs` (only 2
  startup `Viewport is not initialized.` lines on `New file` before opening
  `Island.3.0.terrain`; prior 18-minute user session log also had 0 node cook
  errors). However, the captured `gaea-v3-window.png` (`2575x1455`) was 100%
  pure black (`nonBlack=0` of 4160 sampled pixels) because
  `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1` captures after a fixed
  5 s settle via `PrintWindow(..., PW_RENDERFULLCONTENT)` on Gaea 3's
  hardware-accelerated window before viewport/graph cook completes.
- `Invoke-Gaea.ps1 -Mode Gui -Version 2`: returned `status: pass`, `code: ok`,
  capturing an un-cooked flat grey viewport plane with black WPF chrome.

## Repair Design and Export Invariants

When unblocked, execute Gaea 3 graph repair using `/gaea3-load`,
`/gaea3-modify`, `/gaea3-save`, `/gaea3-diagnose`, and `/gaea-run`:

1. **Repair `#382` and `#835` (`Edge -> Mask`)**:
   - Rewire all 8 downstream edges from `:Shape` back to `:Out` (`382:Out ->
     941:In, 205:In` or coastline-bypassed target; `835:Out -> 410:In, 100:In,
     101:In, 103:In, 104:In, 105:In`) and verify `Out` port export/primary
     flags.
   - Replicate the Gaea 2 border-fade falloff using Gaea 3 `Mask` properties
     (`Style`, `Feather`, threshold/opacity settings) and clear stale recovery
     metadata once verified.
2. **Verify the 12 clean migrations**:
   - Run per-node Gaea 3 Swarm exports against Gaea 2 reference exports to
     confirm `Colorize`, `Wizard`, `Adjust`, `Gradient`, `Mountain`, `Combine`,
     and `Swirl #203` do not diverge visually.
3. **Align coastline shaping with algorithmic beaches**:
   - Carry forward the coastline elevation bypass from
     `Documents/Plans/Engine/Gaea2AlgorithmicBeaches.md` (bypass `#205` and
     `#867`, preserve `Sea #941` or update the sea-level contract in
     DataPacker, preserve the `Sand.png` / `Color.png` mask chain).
4. **Iterate reefs with Gaea 3 `Dunes`**:
   - Decide whether `#449` (`Dunes`) should be wired into the live reef branch
     (`#990..#879 -> #217:b`) or removed if unused; tune reef sandbanks and
     compare Swarm renders against Gaea 2 until user visual sign-off.
5. **Preserve all DataPacker export invariants**:
   - All 10 raw export outputs (`AmbientOcclusion.r16`, `Color.png`,
     `Elevation.r32`, `Normals.exr`, `Flow.png`, `Rock.png`, `Sand.png`,
     `Snow.png`, `Mesh.gltf`, `Mesh.bin`), the single `Route #410` node, and
     `Mesher #309` must remain present and wired.
   - Gaea 3 must open and cook the repaired `.terrain` with zero errors in
     `%LOCALAPPDATA%\QuadSpinner\Gaea\3.0\Logs`.

## Deferred Gaea 3 DataPacker Cutover Requirements

Once the repaired Gaea 3 `.terrain` is verified with CLI Swarm export, cut
`DataPacker` over to Gaea 3 cleanly (zero Gaea 2 backward-compatibility paths
per root `AGENTS.md`):

- **Executable resolution
  (`DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp`)**: Replace
  `GAEA2_PATH` and the Gaea 2 default path with `GAEA3_PATH` and
  `C:\Program Files\QuadSpinner\Gaea 3\Gaea.Swarm.exe`; remove all Gaea 2
  fallback paths.
- **CLI flags (`DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`)**:
  Switch from Gaea 2 lowercase flags (`--buildpath`, `--resolution`,
  `--silent`, `--vars`) to Gaea 3 PascalCase flags (`--Silent`, `--Filename`,
  `--BuildPath`, `--Resolution`, `--Vars`).
- **Archetype patching
  (`DataPacker/Source/ExportJobs/Island/GaeaArchetype.cpp`)**: Update
  `PatchedArchetype.terrain` patching for Gaea 3's nested `BuildDefinition`
  structure (`Mode`, `Scope`, `Sizing`, `Tiles`, `Output`, `Runtime`) and the
  finalized Gaea 3 sea-level/waterline contract (no longer assuming a Gaea 2
  `Sea` node if removed from the graph).
- **Authorization guards**: Keep `BT_DATAPACKER_ALLOW_GAEA_EXPORT`,
  `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT`, and
  `BT_DATAPACKER_FORBID_GAEA_EXPORT` intact.
- **Asset cutover and verification**: Run `git sparse-checkout disable` before
  replacing `Engine/Data/Islands/Island.terrain`, update
  `DataPacker/Source/ExportJobs/Island/AGENTS.md`, bump `kiBakeVersion` in
  `BakeRoute.cpp`, re-bake `Engine/Data/Islands/01/`, `02/`, and `03/` via
  `/compile` with `-AllowGaeaExport` (user-authorized), and verify rendered
  islands in-engine per `.agents/references/visual-verification.md`.
