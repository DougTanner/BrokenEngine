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
     one-shot procedural script), pack via DataPacker, capture multi-angle
     views in ModelViewer (`top-down`, `three-quarter`, `side`, `front`),
     inspect the renders, and iterate until geometry, silhouette, shading
     normals, and Broken Engine export contracts
     (`DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`,
     `Common/DataFile.h` `SceneHeader::kiMaxTextures` and
     `SceneHeader::kiMaxMaterials`) pass.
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
     clean local pivots rather than skeletal rigging).
   - Guides an agent to author a single-skin armature natively in Blender 5.2
     (`ARMATURE_AUTO` weighting with nearest-bone fallback for detached shells,
     `limit_total(4)` and weight normalization), strip stray helper meshes, and
     verify deformation obeying Broken Engine's skinning contract: exactly one
     node-referenced skin per scene with all skin joints inside the default
     scene, at most 4 normalized nonzero bone weights per vertex, valid
     `JOINTS_0` bounds (`< len(skin.joints)`), near-rigid joint transforms (no
     arbitrary non-uniform joint scale), clean bone naming (noting
     `AnimationClip::kiMaxNameLength` in `Common/DataFile.h` bounds clip names
     only, not bone names), and clean rest-pose skinning checked through
     DataPacker and multi-angle ModelViewer captures.
4. **Organic creature per-animation authoring skill** (e.g.,
   `.agents/skills/asset-creature-animation/`):
   - Scoped explicitly to **organic creatures**, authoring one named animation
     clip per invocation/pass (e.g., idle, locomotion, attack) so each clip
     gets focused iteration.
   - Guides an agent to author distinct non-static Action datablocks with
     nonzero scale and TRS keyframes (`STEP`, `LINEAR`, or `CUBICSPLINE`) within
     `AnimationHeader::kiMaxAnimations` and `AnimationClip::kiMaxNameLength`
     (`Common/DataFile.h`) — noting `ExportBlenderScene.py` exports in
     `ACTIONS` mode (`export_frame_range=True`) and drops static actions via
     `drop_static_actions()` — pack via DataPacker, capture multi-frame poses
     through `Invoke-ModelViewerCapture.ps1`'s animation-frame support, inspect
     silhouette readability and skinning deformation across frames, and iterate
     until clips loop or transition cleanly without mesh collapse or tears.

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
- `.agents/skills/asset-creature-animation/SKILL.md` (and `references/`)
- `.agents/skills/agent-harness/references/model-viewer.md` (referenced input)
- `.agents/references/codex-bridge.md` (referenced input)

## In scope

- Authoring the four engine-generic 3D asset-pipeline skill packages under
  `.agents/skills/` through `/external-skill-creator` (`mode: author`),
  including progressive-disclosure `references/` checklists where needed.
- Independent validation of all four skill packages via
  `/external-skill-creator` (`mode: validate`), `/progressive-disclosure-review`,
  and `Invoke-StaticChecks.ps1`.

## Out of scope

- Any private game project skills, faction style rules, design documents, or
  game model assets under `Projects/<PrivateProject>/`.
- Any C++, shader, DataPacker, ModelViewer, or harness script changes (covered
  by prerequisite Plans).
- Writing a monolithic blind procedural Blender cleanup script.

## Risk triggers and invariants

- **Change Workflow Tier 2 trigger:** Adds four new skill packages under
  `.agents/skills/` introducing new agent authoring workflows
  (`.agents/references/risk-tiers.md`); touches no engine C++, shaders,
  determinism/CRC, wire, serialization, save/replay, threading, or trust
  boundaries.
- **Public repository isolation:** Zero private game names, private paths, or
  private visual-style rules may appear anywhere in `.agents/skills/`.
- **Skill contract and progressive disclosure:** Every skill package must pass
  `.agents/skills/external-skill-creator` validation (`validate-skill`),
  `model-names`, `markdown-links`, `file-hygiene`, `line-length`, and
  progressive-disclosure review without duplicating numeric constants owned by
  `Common/DataFile.h`, `DataPacker/Source/ExportJobs/AGENTS.md`, or
  `Engine/Data/Shaders/Model/AGENTS.md`.
- **Visual-loop boundary:** Every skill must enforce the closed
  `Improve -> Inspect in ModelViewer -> Improve` verification loop (using
  DataPacker + `Invoke-ModelViewerCapture.ps1`) and reserve skeletal rigging
  and per-animation authoring for organic creatures only.

## Acceptance criteria

1. All four skill packages exist under `.agents/skills/` covering (a) mesh and
   vertex rewrite/cleanup, (b) high-resolution PBR texture pass, (c) organic
   creature rigging (explicitly separating rigid vehicles to moving
   sub-assemblies), and (d) organic creature per-animation authoring.
2. Each skill explicitly drives an autonomous `Improve -> Inspect in
   ModelViewer -> Improve` loop using DataPacker and
   `Invoke-ModelViewerCapture.ps1` (multi-angle views, `-DataDirectory`, and
   animation-frame capture for animated clips) and supports both native
   subagent and write-capable Codex-Bridge execution.
3. All four skill packages pass `/external-skill-creator` (`mode: validate`),
   `/progressive-disclosure-review`, and `Invoke-StaticChecks.ps1` with exit
   `0` (including `validate-skill`, `model-names`, `markdown-links`,
   `file-hygiene`, and `line-length`).
4. Zero private project names or private design details appear in any added or
   modified public file.

## Notes

- Exact skill directory names (`asset-mesh-cleanup`, `asset-pbr-texture`,
  `asset-creature-rigging`, `asset-creature-animation`) are author
  recommendations and may be refined during `/external-skill-creator`
  authoring as long as the four distinct skill boundaries and trigger scopes
  are preserved.
