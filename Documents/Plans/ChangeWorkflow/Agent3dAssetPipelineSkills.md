<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T15:03:06.676Z","dependsOn":["Documents/Plans/ChangeWorkflow/CodexBridgeWriteCapableWorker.md","Documents/Plans/Engine/ModelViewerCaptureMultiViewAndAnimation.md"],"tier":2} -->
# Engine-Generic Agent-Driven 3D Asset Pipeline Skills

## Context

Blind procedural cleanup and texturing scripts fail on diverse generated 3D
meshes because fixed heuristic thresholds and procedural material nodes cannot
evaluate silhouette fidelity, surface material reads, seam artifacts, or
deformation quality under Broken Engine's actual Vulkan renderer. Broken Engine
already owns the deterministic conversion, packing, and shading layers
(`DataPacker/Scripts/ExportBlenderScene.py`,
`DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model` and
`## Model Alignment`, `Engine/Data/Shaders/Model/AGENTS.md`,
`Engine/Data/Shaders/Model/Model.frag`, and `Projects/ModelViewer/AGENTS.md`),
while the prerequisite Plans provide multi-angle/animation-frame ModelViewer
captures (`Invoke-ModelViewerCapture.ps1`) and write-capable Codex-Bridge
worker execution.

To replace blind procedural scripts with an autonomous, visually grounded
workflow usable by any game project built on Broken Engine, the repository
needs four engine-generic 3D asset-pipeline skills authored via
`/external-skill-creator` where subagents directly edit models, textures, rigs,
and animations in Blender inside a closed `Improve -> Inspect in ModelViewer ->
Improve` loop.

## Design

Use `/external-skill-creator` (`mode: author`, followed by independent
`mode: validate` review) to create four focused, composable engine-generic
skills under `.agents/skills/` (keeping every skill 100% engine-generic with no
private game names, faction lore, or game-specific style rules):

1. **Mesh/vertex rewrite and cleanup skill** (e.g.,
   `.agents/skills/asset-mesh-cleanup/`):
   - Takes a raw generated 3D mesh (`.glb`/`.fbx`/`.obj`/`.blend`), target
     polygon budget, coordinate orientation (`+x` East/forward, `+y` North,
     `+z` Up per root `AGENTS.md`), symmetry rule (linked-duplicate `-Y`
     mirroring without Mirror modifiers for symmetric rigid assets vs. unique
     non-overlapping UVs for organic/asymmetric assets), and optional
     companion project style/budget references.
   - Guides an agent to inspect topology, rewrite/repair/retopologize vertices
     and clean UV atlases directly in headless Blender 5.2 LTS (no blind
     one-shot procedural script) with `0` unapplied modifiers, save packed
     `.blend` sources for conversion through
     `DataPacker/Scripts/ExportBlenderScene.py` (never a custom standalone GLB
     exporter), author adjacent version-7 `<name>.blend.glb.model.json`
     alignment sidecars matching `common::ReadModelMetadata`
     (`Common/ModelMetadata.h`, `DataPacker/Source/ExportJobs/AGENTS.md`
     `## Model Alignment`), pack via DataPacker, capture multi-angle views in
     ModelViewer (`top-down`, `three-quarter`, `side`, `front`), inspect the
     renders, and iterate until geometry, silhouette, shading normals, and
     Broken Engine export contracts (`DataPacker/Source/ExportJobs/AGENTS.md`
     `## Scene and Model`, `Common/DataFile.h` `SceneHeader::kiMaxTextures` and
     `SceneHeader::kiMaxMaterials`) pass.
   - Documents that static DataPacker exports bake all same-scene nodes into
     static vertices
     (`DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`,
     `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`), so
     independently moving or swappable rigid sub-assemblies require standalone
     models with clean origin pivots (or non-skinned animated node hierarchies)
     and zero skins.
2. **High-resolution PBR texture pass skill** (e.g.,
   `.agents/skills/asset-pbr-texture/`):
   - Takes a cleaned mesh, turnaround/style references, and material intent.
   - Guides an agent to author high-resolution, seam-continuous PBR textures
     combining image generation (never editing flattened UV atlases directly in
     2D) with 3D projection, baking, and Blender node/image cleanup so
     `BaseColor` (sRGB), `MetallicRoughness` (`.g` perceptual roughness, `.b`
     metallic), tangent-space `Normal` (OpenGL `-V` bitangent), `Occlusion`
     (`.r`, IBL-only), and optional `Emissive` (sRGB) satisfy
     `Engine/Data/Shaders/Model/AGENTS.md` and
     `Engine/Data/Shaders/Model/Model.frag` (explicitly accounting for
     `Model.frag`'s Cook-Torrance metallic Fresnel and IBL roughness LOD curve
     plus `HdrResolve.frag` color grading).
   - Runs the `Improve -> Inspect in ModelViewer -> Improve` loop across
     multi-angle ModelViewer captures until surface materials, reflections,
     albedo values, and emissives read accurately in engine lighting.
3. **Organic creature rigging skill** (e.g.,
   `.agents/skills/asset-creature-rigging/`):
   - Scoped explicitly to **organic creatures** (explicitly noting that rigid
     vehicles and mechanical units use separate moving sub-assemblies with
     clean local pivots and zero skins rather than skeletal rigging).
   - Guides an agent to author a single-skin armature natively in Blender 5.2
     (`ARMATURE_AUTO` weighting with nearest-bone fallback for detached shells,
     `limit_total(4)` and weight normalization), strip stray helper meshes, and
     verify deformation obeying Broken Engine's skinning contract: exactly one
     node-referenced skin per scene (`CanonicalizeSceneSkin` in
     `DataPacker/Source/ExportJobs/Scene/SceneSkeletonLoader.cpp`), all skin
     joints inside the default scene's node subtree so
     `GltfSceneDecoder::InsertNormalizationRootNode`
     (`DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`,
     `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`) normalizes
     them under node 0, unit `+1` scale `(1, 1, 1)` on armature and skinned
     meshes with no negative-scale mirrored skinned meshes (realize mirrored
     halves into positive-scale full geometry with consistent outward normals
     before skinning, because skeleton export leaves vertices mesh-local per
     `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`),
     `ARMATURE`-only modifier stack on skinned meshes (`0` unapplied geometry
     modifiers), `uint16` (`UNSIGNED_SHORT`) `JOINTS_0` indices with valid
     bounds (`< len(skin.joints)`, `SceneVerticesLoader.cpp`, upcast by
     `ExportBlenderScene.py`), normalized `WEIGHTS_0` with at most 4 finite
     non-negative bone weights per vertex summing to `1.0`, near-rigid joint
     transforms (no arbitrary non-uniform joint scale or shear, per
     `Engine/Data/Shaders/Model/AGENTS.md`), clean bone naming (noting
     `AnimationClip::kiMaxNameLength` in `Common/DataFile.h` bounds clip names
     only, not bone names), and clean rest-pose skinning checked through
     DataPacker and multi-angle ModelViewer captures.
   - Accounts for the non-static clip gate:
     `GltfSceneDecoder::ValidateSkinAnimation` (`GltfSceneDecoder.cpp`) rejects
     skinned scenes with zero surviving animation clips and
     `DataPacker/Scripts/ExportBlenderScene.py` (`drop_static_actions`) drops
     static actions, so DataPacker packing and ModelViewer verification of a
     skinned rig require at least one non-static clip (author a minimal
     non-static sanity pose clip to verify packing, GLB contract validation,
     and multi-angle ModelViewer deformation, or defer full DataPacker packing
     until the first non-static clip exists in the creature-animation skill).
4. **Organic creature per-animation authoring skill** (e.g.,
   `.agents/skills/asset-creature-animation/`):
   - Scoped explicitly to **organic creatures**, authoring one named animation
     clip per invocation/pass (e.g., idle, locomotion, attack) so each clip
     gets focused iteration.
   - Guides an agent to author distinct non-static Blender 5.2 LTS slotted
     Action datablocks (`action.slots` channelbags) with `use_fake_user=True`,
     nonzero unit `+1` scale (near-rigid, no non-uniform scaling or shear), and
     TRS keyframes (`STEP`, `LINEAR`, or `CUBICSPLINE`) inside
     `[scene.frame_start, scene.frame_end]` — noting `ExportBlenderScene.py`
     exports in `ACTIONS` mode (`export_frame_range=True`) and drops static
     actions via `drop_static_actions()` — within
     `AnimationHeader::kiMaxAnimations` (`Common/DataFile.h`) and
     `AnimationClip::kiMaxNameLength - 1` bytes for clip names (`<= 63` bytes
     per `DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp`), pack
     via DataPacker, validate the converted `.blend.glb` with the package's
     rig/animation GLB contract validator, capture multi-frame poses
     through `Invoke-ModelViewerCapture.ps1`'s animation-frame support, inspect
     silhouette readability and skinning deformation across frames, and iterate
     until clips loop or transition cleanly without mesh collapse or tears.
5. **Engine-generic rig/animation GLB contract validator** — bundled at
   `.agents/skills/asset-creature-rigging/scripts/Test-RigAnimationContract.ps1`
   in PowerShell 7 per root `AGENTS.md`, invoked by both
   `asset-creature-rigging` and `asset-creature-animation`:
   - Validates DataPacker-converted `.blend.glb` (or standalone `.glb`) JSON
     and binary buffer accessors directly and exits non-zero on any violation,
     so projects can validate rigged/animated assets without modifying
     project-local raw-GLB auditors.
   - Checks all skin joints reside inside the default scene's node subtree,
     single node-referenced skin (`CanonicalizeSceneSkin`), `uint16`
     (`UNSIGNED_SHORT`) `JOINTS_0` with valid in-range joint indices,
     normalized `WEIGHTS_0` (`<= 4` finite non-negative weights summing to
     `1.0`), parent-before-child node order (`LoadSkeletonData`), non-static
     TRS clips within `AnimationHeader::kiMaxAnimations`
     (`ValidateSkinAnimation`), animation clip names within
     `AnimationClip::kiMaxNameLength - 1` bytes (`<= 63` bytes; clip names
     only, not bone/node names), and unit `+1` scale with no
     negative-scale skinned meshes or non-uniform/sheared joint transforms.

Each skill must:
- Support execution by both native subagents and the write-capable Codex-Bridge
  worker without naming specific model slugs in instruction prose.
- Allow a game project to supply a private companion style/budget skill or
  document without embedding any project-specific rules in `.agents/skills/`.
- Follow progressive disclosure (root `AGENTS.md`): keep `SKILL.md` concise
  with clear triggers, inputs, bounded iteration caps, and handoffs, placing
  detailed Blender/glTF checklists in each skill's `references/` directory and
  citing owning engine docs instead of copying numeric constants.

## Critical files

- `.agents/skills/asset-mesh-cleanup/SKILL.md` (and `references/`)
- `.agents/skills/asset-pbr-texture/SKILL.md` (and `references/`)
- `.agents/skills/asset-creature-rigging/SKILL.md` (and `references/`)
- `.agents/skills/asset-creature-rigging/scripts/Test-RigAnimationContract.ps1`
- `.agents/skills/asset-creature-animation/SKILL.md` (and `references/`)
- `.agents/skills/agent-harness/references/model-viewer.md` (referenced input)
- `.agents/references/codex-bridge.md` (referenced input)
- `DataPacker/Scripts/ExportBlenderScene.py` (referenced input)
- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp` (referenced input)
- `DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp` (referenced
  input)
- `DataPacker/Source/ExportJobs/Scene/SceneSkeletonLoader.cpp` (referenced
  input)
- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp` (referenced
  input)
- `Common/ModelMetadata.h` (referenced input)
- `Common/DataFile.h` (referenced input)

## In scope

- Authoring the four engine-generic 3D asset-pipeline skill packages under
  `.agents/skills/` through `/external-skill-creator` (`mode: author`),
  including progressive-disclosure `references/` checklists where needed.
- Authoring the engine-generic rig/animation GLB contract validator script at
  `.agents/skills/asset-creature-rigging/scripts/Test-RigAnimationContract.ps1`
  inside the skills package and wiring it into `asset-creature-rigging` and
  `asset-creature-animation`.
- Independent validation of all four skill packages via
  `/external-skill-creator` (`mode: validate`),
  `/progressive-disclosure-review`, and `Invoke-StaticChecks.ps1`.

## Out of scope

- Any private game project skills, project-local raw-GLB auditors, faction
  style rules, design documents, or game model assets under
  `Projects/<PrivateProject>/`.
- Any C++, shader, DataPacker, ModelViewer, or `agent-harness` script changes
  (covered by prerequisite Plans).
- Writing a monolithic blind procedural Blender cleanup script.

## Risk triggers and invariants

- **Change Workflow Tier 2 trigger:** Adds four new skill packages and their
  bundled rig/animation GLB contract validator script under `.agents/skills/`
  introducing new agent authoring workflows
  (`.agents/references/risk-tiers.md`); touches no engine C++, shaders,
  determinism/CRC, wire, serialization, save/replay, threading, or trust
  boundaries.
- **Public repository isolation:** Zero private game names, private paths, or
  private visual-style rules may appear anywhere in `.agents/skills/`.
- **Skill contract and progressive disclosure:** Every skill package must pass
  `.agents/skills/external-skill-creator` validation (`validate-skill`),
  `model-names`, `markdown-links`, `file-hygiene`, `line-length`, and
  progressive-disclosure review without duplicating numeric constants owned by
  `Common/DataFile.h`, `Common/ModelMetadata.h`,
  `DataPacker/Source/ExportJobs/AGENTS.md`, or
  `Engine/Data/Shaders/Model/AGENTS.md`.
- **Visual-loop boundary:** Every skill must enforce the closed
  `Improve -> Inspect in ModelViewer -> Improve` verification loop (using
  DataPacker + `Invoke-ModelViewerCapture.ps1`), satisfy
  `GltfSceneDecoder::ValidateSkinAnimation` with a non-static clip whenever
  packing a skinned rig through DataPacker, and reserve skeletal rigging and
  per-animation authoring for organic creatures only (rigid vehicles/machines
  use zero-skin moving sub-assemblies with clean local pivots).

## Acceptance criteria

1. All four skill packages exist under `.agents/skills/` covering: (a) mesh and
   vertex rewrite/cleanup (packed `.blend` via
   `DataPacker/Scripts/ExportBlenderScene.py`, version-7 `.model.json` sidecars
   per `Common/ModelMetadata.h`, `0` unapplied modifiers, and standalone
   origin-pivot models or non-skinned animated hierarchies for moving/swappable
   rigid sub-assemblies), (b) high-resolution PBR texture pass, (c) organic
   creature rigging (explicitly separating rigid vehicles/machines to zero-skin
   moving sub-assemblies; default-scene joints, unit `+1` scale with no
   negative-scale mirrored skinned meshes, `ARMATURE`-only modifier stack,
   `uint16` `JOINTS_0`, normalized `WEIGHTS_0`, and non-static clip gate for
   DataPacker verification), and (d) organic creature per-animation authoring
   (Blender 5.2 LTS slotted actions, `use_fake_user=True`, keyframes inside
   `[scene.frame_start, scene.frame_end]`, non-static TRS channels, unit `+1`
   scale, and `<= 63`-byte animation clip names).
2. Each skill explicitly drives an autonomous `Improve -> Inspect in
   ModelViewer -> Improve` loop using DataPacker and
   `Invoke-ModelViewerCapture.ps1` (multi-angle views, `-DataDirectory`, and
   animation-frame capture for animated clips) and supports both native
   subagent and write-capable Codex-Bridge execution.
3. The engine-generic rig/animation GLB contract validator at
   `.agents/skills/asset-creature-rigging/scripts/Test-RigAnimationContract.ps1`
   exists in the skills package, is wired into `asset-creature-rigging` and
   `asset-creature-animation`, validates default-scene joints, single-skin,
   `uint16` `JOINTS_0`, normalized `WEIGHTS_0`, parent-before-child node order,
   non-static clips, `<= 63`-byte animation clip names, and unit `+1` scale /
   no negative-scale skinned meshes, and exits `0` on conforming rigged `.glb`
   assets while exiting non-zero on contract violations.
4. All four skill packages pass `/external-skill-creator` (`mode: validate`),
   `/progressive-disclosure-review`, and `Invoke-StaticChecks.ps1` with exit
   `0` (including `validate-skill`, `model-names`, `markdown-links`,
   `file-hygiene`, and `line-length`).
5. Zero private project names or private design details appear in any added or
   modified public file.

## Notes

- Exact skill directory names (`asset-mesh-cleanup`, `asset-pbr-texture`,
  `asset-creature-rigging`, `asset-creature-animation`) and the validator
  script's filename/skill placement may be refined during
  `/external-skill-creator` authoring as long as the four distinct skill
  boundaries, trigger scopes, and engine-generic validator coverage are
  preserved.
