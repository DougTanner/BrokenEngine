<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-13T02:44:44.171Z","dependsOn":["Documents/Plans/ChangeWorkflow/Gaea3FullReleaseSkillAudit.md"],"tier":2} -->
# Create Worktree-Local Gaea 3 Test Island With Dunes or Sand Primitive

## Context

Following Gaea 3's full release (`3.0.0.3000`), the user requested creating a
worktree-local Gaea 3 test terrain matching the current Gaea 2 island archetype
(`Engine/Data/Islands/Island.terrain`), with Gaea 3's new `Dunes` or `Sand`
primitive replacing the old reef primitive, as a single large island replacing
the main-screen island (`Engine/Data/Islands/01/`), and keeping the changes
worktree-local until the user reviews them.

Verified engine and asset facts:

- **Main-screen island selection**: `Engine/Source/GameBase.cpp:967,981-986`
  (`BuildMenuIslandPlacement`) and `Engine/Source/GameBase.h:234`
  (`miMenuIslandIndex = 0`) place index `0` from
  `gpIslandTerrain->mIslandCrcsByArea` at `{0.0f, 0.0f}` with `fRotation =
  0.0f`. `Engine/Source/Frame/IslandTerrain.cpp:72-84` sorts packed islands by
  `fQuadFootprintX * fQuadFootprintY` descending
  (`Engine/Source/Frame/IslandTerrain.h:180-185`). Across the `1x1` routes,
  `Engine/Data/Islands/01/1x1/0/BakedDimensions.json` (`343.75 x 346.875 m`,
  `119238.28 m^2`) is the largest island (`02/1x1/0` is `117070.31 m^2`;
  `03/1x1/0` is `114960.94 m^2`), so `Engine/Data/Islands/01/` is index `0`.
- **Current Gaea 2 archetype and prior migration analysis**:
  `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md` records the
  Gaea 2 -> Gaea 3 migration diffs (`Edge #382 -> Mask`, `Edge #835 -> Mask`,
  and the 12 clean migrations), the live reef / underwater branch
  (`#990/#380/#874` + `#273/#178/#203 (Swirl)` -> `#613` -> `#299 (b=#410)` ->
  `#738` -> `#435 (Input2=#205)` -> `#824 (Erosion2)` -> `#879 (Clip Max 0.1)`
  -> `#217:b`), and the 10 DataPacker raw export outputs
  (`AmbientOcclusion.r16`, `Color.png`, `Elevation.r32`, `Normals.exr`,
  `Flow.png`, `Rock.png`, `Sand.png`, `Snow.png`, `Mesh.gltf`, `Mesh.bin`),
  `Route #410`, and `Mesher #309`. In `HEAD`
  (`Engine/Data/Islands/Island.terrain`), commit `da44b8bd9` removed the
  disconnected `DuneSea` branch and added the elevation sand mask (`Beach Sand
  Mask` at `:7070-7073`), leaving `Swirl` (`:3760-3763`), `Sand` export
  (`:2892-2896`), and `Sand` library SatMaps (`:1318-1327`, `:2388-2396`).
- **Sparse checkout**: Session worktrees skip `Engine/Data/Islands/` and
  `Engine/Data/Textures/` by default; `git sparse-checkout disable` is required
  before editing or adding files under `Engine/Data/Islands/` (root
  `AGENTS.md`).
- **Gaea 3.0.0.3000 Swarm edition check**: On `2026-12-12`,
  `C:\Program Files\QuadSpinner\Gaea 3\Gaea.Swarm.exe` exited with code `45`
  and printed `Build Swarm only works with Professional Edition and higher. Use
  the Build command in the Build menu in Gaea.`

## Unresolved decisions

1. **Reef replacement primitive (`Dunes` vs `Sand`)**:
   - **Option 1 (`Dunes`)**: Replace the old reef primitive in the underwater
     branch (`#990..#879 -> #217:b`) with Gaea 3's `Dunes` simulation node.
     Pros: produces directional wind-sculpted sandbank ridges; matches the
     prior investigation's reef-iteration direction. Cons: simulation node has
     more tuning parameters and higher cook cost.
   - **Option 2 (`Sand`)**: Replace the old reef primitive with Gaea 3's `Sand`
     primitive (if present in `3.0.0.3000` `Nodes.json`). Pros: simpler setup
     and faster iteration if it provides direct sandbank forms. Cons: may offer
     less directional ridge control than `Dunes`.
   - **Recommendation**: Inspect both `Dunes` and `Sand` in `3.0.0.3000`
     `Nodes.json` via `Invoke-Gaea3InspectNodes.ps1` during preparation and
     recommend the node that best produces underwater reef sandbanks matching
     the DataPacker elevation/sand contract.
2. **CLI Swarm edition gate (if still active when this Plan runs)**:
   - **Option 1**: User activates Gaea 3 Professional Edition so
     `Invoke-Gaea.ps1 -Mode Swarm -Version 3` exports raw maps headlessly.
   - **Option 2**: Author and validate the `.terrain` via `/gaea3-*`, then have
     the user run Build in the Gaea 3 GUI Build menu to export the raw maps for
     `Engine/Data/Islands/01/`, followed by a Local `/compile` pack and
     in-engine visual preview.
   - **Recommendation**: Run a preflight `Invoke-Gaea.ps1 -Mode Swarm -Version
     3` check first; if exit `45` still occurs, stop and ask the user which
     option to take before proceeding.

## Design

1. Run `git sparse-checkout disable` in the session worktree to materialize
   `Engine/Data/Islands/`.
2. Preflight Gaea 3 CLI Swarm via `Invoke-Gaea.ps1 -Mode Swarm -Version 3`
   (capturing Gaea 3 `Gaea.Swarm.exe` CLI diagnostics in `message` and
   classifying edition-gated exit `45` as `blocked`). If Swarm is still
   edition-gated, pause and resolve with the user per
   `## Unresolved decisions`.
3. Using the audited `/gaea3-load`, `/gaea3-modify`, `/gaea3-save`, and
   `/gaea3-diagnose` skills, author a worktree-local Gaea 3 `.terrain` matching
   the current Gaea 2 `Engine/Data/Islands/Island.terrain` (carrying forward
   the `da44b8bd9` algorithmic beach sand-mask contract and repairing the
   `#382`/`#835` `Mask` port wiring documented in
   `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md`), with the
   chosen Gaea 3 `Dunes` or `Sand` primitive replacing the old reef primitive
   in the underwater/reef branch.
4. Preserve all 10 DataPacker raw export outputs, `Route #410`, and `Mesher
   #309`, and keep `Engine/Data/Islands/01/` footprint larger than `02/` and
   `03/` so `mIslandCrcsByArea[0]` selects it on the main screen.
5. Export the single replacement island into `Engine/Data/Islands/01/` and
   build a Local DataPacker + client data pack through `/compile` so the main
   screen renders the new island in the session worktree.
6. Verify the rendered main-screen island per
   `.agents/references/visual-verification.md` and present screenshots and
   results to the user.
7. **Worktree-local review hold**: Do not land onto primary before user review.
   Keep all terrain and `Engine/Data/Islands/01/` changes in the worktree until
   the user inspects the rendered island and directs next steps (iterate,
   discard, or promote to landing and full DataPacker cutover).

## Critical files

- `Engine/Data/Islands/Island.terrain`
- `Engine/Data/Islands/01/Island.json`
- `Engine/Data/Islands/01/1x1/0/BakedDimensions.json`
- `Documents/Investigations/Engine/Gaea3IslandMigrationAndReefs.md`
- `Engine/Source/GameBase.cpp` (`BuildMenuIslandPlacement`, read-only)
- `Engine/Source/Frame/IslandTerrain.cpp` (`mIslandCrcsByArea`, read-only)

## In scope

- Authoring a worktree-local Gaea 3 test `.terrain` matching the current Gaea 2
  island archetype with Gaea 3's `Dunes` or `Sand` primitive replacing the old
  reef primitive.
- Replacing only the single large main-screen island under
  `Engine/Data/Islands/01/` in the session worktree and building a Local pack
  to preview it on the client main screen.
- Delivering visual verification evidence in the worktree and holding before
  landing until user review.

## Out of scope

- Landing any terrain or island changes onto primary before explicit user
  review and approval.
- Replacing `Engine/Data/Islands/02/` or `Engine/Data/Islands/03/`.
- Modifying `DataPacker/` C++ code (`GaeaArchetype.cpp`, `BakeRoute.cpp`),
  engine C++, or GLSL shaders.

## Acceptance criteria

- The Gaea 3 test `.terrain` passes `Invoke-Gaea3Load.ps1` and
  `Invoke-Gaea3Validate.ps1` and cooks in Gaea `3.0.0.3000` with zero node cook
  errors in `%LOCALAPPDATA%\QuadSpinner\Gaea\3.0\Logs`.
- All 10 DataPacker raw export outputs (`AmbientOcclusion.r16`, `Color.png`,
  `Elevation.r32`, `Normals.exr`, `Flow.png`, `Rock.png`, `Sand.png`,
  `Snow.png`, `Mesh.gltf`, `Mesh.bin`) are produced for
  `Engine/Data/Islands/01/` and pack cleanly via a Local `/compile` build.
- The client main screen renders the replacement single large island
  (`mIslandCrcsByArea[0]`) showing the Gaea 3 `Dunes`/`Sand` reef replacement,
  verified per `.agents/references/visual-verification.md` and held
  worktree-local for user review.

## Notes

- **Risk tier**: Tier 2 — scoped worktree-local terrain and single-island asset
  change under `Engine/Data/Islands/`, with no C++/GLSL, determinism/CRC, wire,
  serialization, or cross-subsystem integration changes
  (`.agents/references/risk-tiers.md`).
- **Worktree-local hold**: User explicitly requested keeping the test terrain
  and main-screen island worktree-local until user review; do not run
  `/finalize-changes` landing until the user reviews and approves.
- **Build authorization**: Do not pass `-AllowGaeaExport` to `/compile` without
  explicit user authorization (`/compile` `## Inputs`).
