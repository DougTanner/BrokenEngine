<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:33:52.606Z","dependsOn":[],"tier":3} -->
# Add Close-Zoom Cavity Relief and Grass Shells to Island Terrain

## Context

At close zoom (toward `CameraBase::kfFramingMinimum`,
`Engine/Source/Graphics/CameraBase.h:84`) and under `gCameraTilt`
(`Engine/Source/Ui/GraphicsSettingsWrappersBase.h:30`), island rock and grassy
ground in `Engine/Data/Shaders/Terrain/Terrain.frag` read as a flat surface
with no depth. This Plan adds two close-zoom relief modes, each with
independent live Tweaks -> Terrain sliders, so the user can compare them in the
executing worktree and choose defaults before landing: a cavity term that
darkens texture crevices, and an extruded grass-shell pass.

This is the second stage of an island terrain shading change the user split in
two. The first stage, already landed, added a framing-faded canopy normal on
vegetated slopes: a noise-height helper in `Terrain.frag`, canopy wrappers and
sliders in `Engine/Source/Ui/TerrainWrappersBase.h` and
`Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`, and one folded
canopy strength field appended to `shaders::GlobalLayout` after
`fTerrainMacroBreakupScaleHigh`. Line numbers below cite the tree before that
stage landed; in the five files it edited (`Terrain.frag`,
`Engine/Data/Shaders/ShaderGlobalLayout.h`,
`Engine/Source/Graphics/Render/GlobalUniforms.cpp`, `TerrainWrappersBase.h`,
`TweaksScreenTerrain.cpp`) locate each region by the symbol named with it.

User decisions this Plan carries (the authoring agent's record of the user's
choices during the first stage's planning):

- Close-zoom relief design: a cavity term computed from luminance heights
  `Terrain.frag` already has, multiplied into the terrain ambient-occlusion
  factor and faded by framing, with no parallax ray march; and grass shells
  drawn by a new shell pipeline that draws each visible island mesh `L` times
  from a second per-framebuffer indirect buffer written by
  `Islands::UpdateActiveIslands`, with zero instances when disabled or faded
  out. Every strength and fade is a live Tweaks -> Terrain wrapper folded into
  `GlobalLayout`.
- Shared shader code: one new Terrain include, called by
  `Engine/Data/Shaders/Terrain/Terrain.vert`, `Terrain.frag`, and both shell
  shaders, so the shells reproduce the terrain's placement, masks, and
  lighting from one copy rather than copied code.
- The split itself: the canopy normal first, this close-zoom work as its own
  Plan.

Plan review of the original design found facts this Plan builds in (each
stated where it applies in `## Design`): a vertex between the sea-floor sink
threshold and sea level would extrude; a raw-mask grass test disagrees with the
terrain's sharpened masks; a frame-time promise cannot be checked; and several
simplifications (one indirect-record type, mesh ranges computed once, one
folded blade density, height reads gated by the sharpening condition).

## Design

Formula shapes this Plan does not fix (cavity falloff curve, blade noise,
root-to-tip darkening curve) are the implementer's choice, judged by the
visual acceptance check. Each choice below is the author's recommendation,
grounded in the user decisions and accepted review findings in `## Context`.

### 1. Cavity term (`Terrain.frag`)

- A function-scope cavity depth starts at zero. Under uniform branches on a
  positive folded cavity strength, each material adds its weight times how far
  its luminance lies below that material's mean luminance, clamped at zero:
  - rock, inside the `bHasRock && fRockPercent > 0.001f` block: weight
    `fRockPercent`, deficit `max(0, rock mean luminance - fRockHeight)`.
    `fRockHeight` is already `dot(f3RockAlbedo, kRec709)`. Rock carries only a
    mean RGB (`terrainRockDetail.f3MeanColor`,
    `TerrainMultiNormalDetailLayerLayout`), so the rock mean luminance is a
    new appended `GlobalLayout` field folded CPU-side (section 4), as
    uniform-only terms must be (`Engine/Data/Shaders/AGENTS.md`
    `## Shared Contract`).
  - beach, inside the `bHasBeach && fBeachPercent > 0.001f` block: weight
    `fBeachPercent`, deficit
    `max(0, terrainBeachDetail.f3MeanColor.x - fBeachHeight)`; beach already
    stores its Rec.709 mean luminance in `f3MeanColor` and `Terrain.frag`
    reads `.x`.
  - grass, through `ApplyTerrainDetailLayer`, which already forms
    `f3Albedo - layer.f3MeanColor` inside its `layer.fDetailBlend > 0.0f`
    branch. Give that difference one local name used by both the modulation
    and a returned luminance deficit `max(0, -dot(difference, kRec709))`
    (zero when the albedo is not read). The grass call site adds
    `fGrassWeight` times the return to the cavity depth under the cavity
    branch; the soil call site ignores it. No grass mean-luminance field and
    no new texture read: grass contributes only where the grass albedo is
    already read, so it is absent while Terrain Grass Detail Blend or its
    framing fade is zero.
- Apply: under a uniform branch on a positive folded cavity strength,
  `fAmbientOcclusionFactor` is multiplied by a factor clamped to `[0, 1]` that
  is 1 at zero cavity depth and falls with folded strength times cavity depth.
  `fAmbientOcclusionFactor` reaches only `SunLighting`
  (`Engine/Data/Shaders/ShaderFunctions.h:93`), not the additive world
  lighting `f3Lighting`, so the cavity darkens what baked AO darkens today.
- Snow needs no extra gate: the rock and beach weights carry `fNonSnow`, and
  `fVegetationArea` excludes snow.
- Framing fade: a cavity `HeightLerpWrapperQuartet` folded CPU-side into the
  published cavity strength (section 4).

### 2. Shared Terrain include

One new include under `Engine/Data/Shaders/Terrain/` (precedent:
`Engine/Data/Shaders/Water/WaterBeach.h`,
`Engine/Data/Shaders/Water/WaterNormalSampling.h`) holds the math the shells
must match, and `Terrain.vert`, `Terrain.frag`, and both shell shaders call it:

- `Terrain.vert`'s placement, island texcoord, composite elevation, and
  own-elevation sea-floor sink (`Terrain.vert:73-128`);
- `Terrain.frag`'s grass fraction (`fGrassFraction`), raw masks and
  `fLandWeight`, the noise, rock, and beach height reads with their patch
  triangles (including the first stage's noise-height helper), the mask
  sharpening, and `fVegetationArea`/`fGrassWeight`; the functions
  `Terrain.frag` calls return the material state it reads later (rock albedo,
  patch triangles, heights, sharpened percentages);
- `Terrain.frag`'s lighting block, from `f3SunNormal` through the smoke blend.

The extraction keeps every expression, operand order, and texture read
(including the Set-0 bindless `pTextures` reads with `samplerRepeat` and the
patch flags) equal to the lines it replaces.

### 3. Grass-shell pass

- `Engine/Source/Graphics/Managers/PipelineManager.h`: add
  `kPipelineTerrainGrassShells` after `kPipelineTerrain` (`:24`).
- `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`: create
  it beside `kPipelineTerrain` (`:235-274`) with `kDepthTest`, `kDepthWrite`,
  `kCullBack`, `kUpdateAfterBind`, and the descriptor entries its shaders
  read, taken from `kPipelineTerrain`'s list with the same Set-1 binding
  numbers; bindless arrays keep `kBindlessArrayConsumer`, whose registration
  is generic (`Engine/Source/Graphics/Objects/Pipeline.cpp:35`). The shell
  fragment applies the terrain lighting block, so it carries the terrain's
  lighting, shadow, smoke, and ambient bindings.
- `Engine/Source/Graphics/Islands.h`: one record type groups an indirect
  buffer's `VkBuffer`, `VmaAllocation`, and mapped command pointer, replacing
  the three parallel arrays at `Islands.h:66-68`. Each framebuffer index holds
  a terrain record and a shell record; the constructor (`Islands.cpp:59-73`)
  and destructor (`Islands.cpp:83-87`) run the same allocation and
  destruction loop over both. Each pass keeps its own Vulkan buffer, and the
  terrain draw (`CommandBufferRecordMain.cpp:642`) reads the terrain record.
- `Engine/Source/Graphics/Islands.cpp` `UpdateActiveIslands`: for the acquired
  framebuffer, the residency loop (`Islands.cpp:204-212`) computes each
  template's resident mesh range (`indexCount`, `firstIndex`, `vertexOffset`;
  zero when not resident) once in locals and writes it to both records; the
  prefix loop (`Islands.cpp:288-295`) writes the terrain `firstInstance` and
  `instanceCount` as today, and the shell `firstInstance` = run base times `L`
  and `instanceCount` = mesh-visible count times `L`, where `L` is the shell
  layer count. Every shell `instanceCount` is zero when `L` is zero or the
  shell fade, evaluated at `RenderFraming()` as `PopulateTerrainParameters`
  evaluates quartets, is zero or below. Nothing reads back the mapped
  sequential-write memory (`Engine/Source/Graphics/Objects/Buffer.cpp:41`).
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`: inside the
  `kGpuTimerTerrain` bracket after the terrain loop (`:630-644`), bind
  `kPipelineTerrainGrassShells` and its descriptors and record one
  `vkCmdDrawIndexedIndirect` per template from the shell record, always, so
  the Main command buffer stays record-once
  (`Engine/Source/Graphics/AGENTS.md` `## Frame and Resource Lifecycle`).
- Instance decode: `Terrain.vert` reads `pQuads[gl_InstanceIndex]` directly
  (`Terrain.vert:74-76`), and only `drawIndirectFirstInstance` is enabled
  (`Engine/Source/Graphics/Managers/DeviceManager.cpp:220`,
  `Engine/Source/Graphics/Managers/InstanceManager.cpp:445`), with no
  `shaderDrawParameters`, so the layer cannot come from `gl_BaseInstance`;
  the scaled `firstInstance` carries it.
- `Engine/Data/Shaders/Terrain/TerrainGrassShells.vert`: placement index
  `gl_InstanceIndex / L`, layer `gl_InstanceIndex % L`, with `L` read from
  `GlobalLayout`; the same placement, texcoords, composite elevation, and
  sea-floor sink below `fUnderwaterMaskThreshold` as `Terrain.vert`, through
  the shared include; then add `(layer + 1) / L` times the shell height on +Z
  only where the vertex's own elevation is above zero, and forward the
  normalized shell height. `(layer + 1)` keeps layer 0 off the terrain surface,
  which the `VK_COMPARE_OP_LESS` depth test
  (`Engine/Source/Graphics/Objects/PipelineCreator.cpp:490`) would reject or
  z-fight. The positive-elevation guard matters because the sink threshold
  comes from `kfUnderwaterMaskThresholdMeters` -2.5 m (`Common/DataFile.h:33`),
  so a vertex between -2.5 m and sea level would otherwise extrude and lift a
  shoreline triangle's shells; on a triangle crossing sea level, the
  fragment's `fLandWeight` discards every pixel at or below it.
- `Engine/Data/Shaders/Terrain/TerrainGrassShells.frag`: the grass weight is
  `Terrain.frag`'s final `fGrassWeight` (grass fraction, raw masks and land
  weight, height reads feeding the same mask sharpening, vegetation area from
  the sharpened percentages, times the grass fraction), computed through the
  shared include; discard where it is not above 0.001, the threshold the
  terrain grass detail uses. A raw-mask test is wrong: a raw 75% rock / 25%
  vegetation pixel sharpens to solid rock at full Mask Height Sharpness while
  the raw mask still shows grass. Height-read gate: the shell reads the rock,
  beach, and vegetation-noise heights only when `Terrain.frag`'s sharpening
  condition holds (`fSharpness > 0.0f && (bHasRock || bHasBeach)`), each under
  `Terrain.frag`'s per-material sampling cutoff (`bHasRock`, `bHasBeach`,
  `bHasVegetation`); otherwise it uses the raw rock and beach percentages, as
  `Terrain.frag`'s unsharpened path does. The final grass weight equals
  `Terrain.frag`'s either way, and on pure vegetation or at zero Mask Height
  Sharpness the shell reads no height texture. A procedural tapered blade/tuft
  density is tested against the normalized shell height, scaled by the
  published effective blade density and the blade scale; discard uncovered
  pixels; tint from baked Color times AO with root-to-tip darkening; light
  through the shared lighting block.
- Shells draw after terrain with the `LESS` depth test and write depth.
- No-popping fade: the shell fade thins blade coverage (folded into the
  effective blade density, section 4), never shell height, so shells vanish
  before the CPU zero-instance cutoff; collapsing height would make layers
  coplanar with the terrain.

### 4. Wrappers, Tweaks, and `GlobalLayout` publication

- `Engine/Source/Ui/TerrainWrappersBase.h` (inside its `BT_CLIENT` guard):
  cavity fade quartet and cavity strength; shell fade quartet, layer count (a
  float wrapper `0..8` with snap step 1, default 4, as `gLightingUpdateCadence`
  in `Engine/Source/Ui/LightingWrappersBase.h:34`), shell height, blade
  density, blade scale, and root AO darkening. Existing quartet heights clamp
  to `[150, 2000]` (`gTerrainDetailNormalsMultiplier`), above
  `kfFramingMinimum` 80, so the cavity and shell quartets' height bounds reach
  `kfFramingMinimum`. Both ship `high` 0 and `endHeight` at or below
  `kfCameraFramingDefault` (`CameraBase.h:79`), so `LerpAtHeight`
  (`Engine/Source/Ui/HeightLerpWrapperQuartet.h:18-23`) returns exactly 0 at
  default and far framing; the user's tuning under acceptance criterion 2
  keeps that unless the user chooses otherwise. Other defaults are the
  implementer's starting values, tuned by the user.
- `TweaksScreenTerrain.cpp` `RenderTerrainSection`: sliders grouped under new
  separators, each label the wrapper identifier's words without the `g`
  prefix (`Engine/Source/Ui/AGENTS.md:30-35`), order matching declaration
  order (`Engine/Source/Ui/Screens/TweaksScreen/AGENTS.md:38`).
- `ShaderGlobalLayout.h`: new fields appended after the struct's current last
  field (the first stage's canopy strength), so no existing field moves —
  folded cavity strength, rock mean luminance, shell layer count, shell
  height, effective blade density, blade scale, and root AO darkening — with
  the CPU-fold comments the neighbouring fields carry; the size assert
  (`Engine/Data/Shaders/ShaderLayoutsBase.h:438`) still holds.
- `GlobalUniforms.cpp` `PopulateTerrainParameters`: evaluate each new quartet
  at `RenderFraming()` once, as the existing quartets are; publish the cavity
  strength as fade times wrapper value and the effective blade density as the
  blade density wrapper times the evaluated shell fade; write the rock mean
  luminance from the selected rock style's mean color (`rRockStyle`, set by
  `PopulateStyle`) with Rec.709 weights shared with the existing CPU weights
  (`vecRecommendation709`, `GlobalUniforms.cpp:191`) rather than copied;
  publish the shell layer count, shell height, blade scale, and root AO
  darkening. The shell layer count is read from the same wrapper
  `UpdateActiveIslands` read earlier in the same `Graphics::RenderGlobal` call
  (`Engine/Source/Graphics/Graphics.cpp:225`, `:231`), so each framebuffer's
  `GlobalLayout` and shell records agree on `L`.

### 5. Documentation, project membership, related comment

- `Engine/Data/Shaders/Terrain/AGENTS.md`: the cavity-term contract (material
  heights, AO-factor multiply) and the shell-pass contract (instance decode,
  layer offset, shoreline extrusion, sharpened grass eligibility and its
  height-read gate, the shared include, zero-instance gating, depth).
- `/update-vcxproj`: add both shell shaders and the shared include as `None`
  items to
  `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.vcxproj`
  and its filters, as `Terrain.frag` is (`.vcxproj:596-597`).
- `ShaderFunctions.h:95`: the comment naming `Terrain.frag` as `SunLighting`'s
  sole caller becomes false once the shell shader calls it; rewrite it.

## Critical files

- `Engine/Data/Shaders/Terrain/Terrain.frag`,
  `Engine/Data/Shaders/Terrain/Terrain.vert`, and the new shared Terrain
  include — cavity term and shared terrain math.
- `Engine/Data/Shaders/Terrain/TerrainGrassShells.vert`,
  `Engine/Data/Shaders/Terrain/TerrainGrassShells.frag` — shell shaders.
- `Engine/Source/Graphics/Managers/PipelineManager.h`,
  `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`,
  `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`,
  `Engine/Source/Graphics/Islands.h`, `Engine/Source/Graphics/Islands.cpp` —
  shell pipeline, indirect records, and record-once draw.
- `Engine/Data/Shaders/ShaderGlobalLayout.h`,
  `Engine/Source/Ui/TerrainWrappersBase.h`,
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`,
  `Engine/Source/Graphics/Render/GlobalUniforms.cpp` — wrappers, sliders, and
  `GlobalLayout` publication.
- `Engine/Data/Shaders/Terrain/AGENTS.md`,
  `Engine/Data/Shaders/ShaderFunctions.h`, BrokenEngineSandbox `.vcxproj` and
  `.vcxproj.filters`.

## In scope

- `Terrain.frag`: the cavity depth accumulation in the rock and beach blocks
  and at the grass `ApplyTerrainDetailLayer` call, the returned deficit and
  the local name for the color difference in `ApplyTerrainDetailLayer`, the
  AO-factor multiply, and moving the shared math into the include.
- `Terrain.vert`: moving its placement, texcoord, elevation, and sink math
  into the include.
- One new shared Terrain include under `Engine/Data/Shaders/Terrain/`.
- `TerrainGrassShells.vert` and `TerrainGrassShells.frag` (new).
- `PipelineManager.h` (`Pipelines` enum), `WorldLightingShadowPipelines.cpp`
  (shell pipeline creation), `CommandBufferRecordMain.cpp` (shell draw inside
  the `kGpuTimerTerrain` bracket), `Islands.h` (indirect record type, terrain
  and shell records), `Islands.cpp` (constructor, destructor, and
  `UpdateActiveIslands` record writes), and the terrain draw's read of the
  terrain record.
- The cavity and shell wrappers in `TerrainWrappersBase.h`, their sliders in
  `RenderTerrainSection`, the appended `GlobalLayout` fields, and their
  population in `PopulateTerrainParameters`, including sharing the CPU
  Rec.709 weights in `GlobalUniforms.cpp`.
- `/update-vcxproj` membership for the two shell shaders and the include.
- `Engine/Data/Shaders/Terrain/AGENTS.md` cavity and shell-pass contracts.
- `ShaderFunctions.h`: the `SunLighting` comment (`:95`) naming its sole
  caller.

## Out of scope

- Changes to `Common/DataFile.h`, `DataPacker/` source, island `.pack`
  formats, or `kIsland` chunk versions.
- New binary texture assets.
- Tree/bush impostors or offline scatter
  (`Documents/Features/Graphics/IslandOctahedralImpostorForests.md`).
- Simulation state, `BT_SERVER` behavior, or the deterministic CRC.
- A parallax-occlusion ray march or a view-sun backscatter lighting term.
- The canopy normal and its wrappers, beyond moving its noise-height helper
  into the shared include unchanged.
- A frame-time comparison (see `## Risk triggers and invariants`).

## Risk triggers and invariants

- **Risk tier:** Tier 3 — data layout: appending fields to
  `shaders::GlobalLayout` (`ShaderGlobalLayout.h`), the CPU/GLSL
  single-sourced uniform layout whose `sizeof` sizes each framebuffer's
  GlobalLayout uniform buffer
  (`Engine/Source/Graphics/Managers/BufferManager.cpp:261-266`), is a
  data-layout change `.agents/references/risk-tiers.md` `### Risk tiers`
  excludes from Tier 2. Tweaks wrapper values are not persisted; island packs
  are unchanged.
- **Client-only:** every new runtime reader or writer — wrappers, Tweaks rows,
  populate lines, pipeline, indirect records, draw recording — is in a
  whole-file `BT_CLIENT` source. Layout headers compile into client and server
  builds (`Engine/Data/Shaders/AGENTS.md` `## Shared Contract`), so the new
  `GlobalLayout` fields exist in the server struct; only client code writes or
  reads them. No Frame, collection, save, or CRC code changes.
- **Record-once:** the shell draws are recorded unconditionally and vary only
  through the host-visible shell indirect records.
- **Residency:** shell records are rewritten every frame for the acquired
  framebuffer only, taking mesh ranges from residency state in the same loop
  as the terrain records, so an evicted template's retired range is never
  drawn (`Islands.h:37-39`,
  `Engine/Source/Frame/IslandTerrainResidency.cpp:250`).
- **Instance decode:** placement `gl_InstanceIndex / L`, layer
  `gl_InstanceIndex % L`; records hold `firstInstance` = base times `L` and
  `instanceCount` = mesh-visible count times `L`; the `L` in each
  framebuffer's `GlobalLayout` equals the `L` its shell records used.
- **Zoomed-out cost (weakened from the original design's frame-time
  promise):** at default and far framing with the shipped defaults, the
  cavity branches are skipped and every shell record draws zero instances, so
  the only added cost there is the shell pipeline bind and one zero-instance
  indirect draw per template. No frame-time promise is made: no runtime
  toggle removes the always-recorded draws, so a same-process comparison
  against the unedited tree is impossible. The author recommends the
  executing session's approval accept this weakened invariant explicitly.
- **Cavity bounds:** the cavity factor stays in `[0, 1]`, multiplies only
  `fAmbientOcclusionFactor`, and adds no texture read.
- **Depth, shoreline, masks:** shells use the `LESS` depth test and write
  depth; vertices whose own elevation is below `fUnderwaterMaskThreshold` sink
  as terrain vertices do, and vertices whose own elevation is at or below zero
  do not extrude; the shell grass weight equals `Terrain.frag`'s final
  `fGrassWeight`, so rock, sand, snow, and submerged pixels discard.
- **Disabled-path parity:** with the cavity strength zero and the shell layer
  count zero, `Terrain.frag` and `Terrain.vert` compute the pre-change values,
  the terrain indirect records hold the pre-change values, and the shell pass
  draws zero instances.
- **Descriptor capacity:** the pool's 16,384 combined image samplers
  (`DeviceManager.cpp:308`) hold every pipeline's combined-image-sampler
  descriptors at four framebuffers (`kiMaxFramebuffers`,
  `Engine/Source/Graphics/Managers/BufferManager.h:10`), including the shell
  pipeline's five `kiMaxIslands`-wide arrays (`kiMaxIslands` 128,
  `ShaderLayoutsBase.h:226`).

## Acceptance criteria

1. **Build:** `/compile` of BrokenEngineSandbox Client and Server, Debug|x64,
   with the DataPacker shader export, shows zero errors and zero warnings; for
   each shader source the change edits or adds (`Terrain.frag`,
   `Terrain.vert`, both `TerrainGrassShells` shaders, and every includer of
   the shared include), a retained log line of its shader export job from a
   build at or after that file's last edit. `/update-vcxproj` validation
   passes with both shaders and the include as `None` items.
2. **Visual (human, `.agents/references/visual-verification.md`
   `## Verification loop`):** the user inspects islands at
   `kfFramingMinimum`, `kfCameraFramingDefault`, and `kfFramingMaximum` across
   `gCameraTilt` angles; at close zoom the cavity and shell sliders let the
   user compare rock/grass micro-relief and extruded grass depth with no
   edge-on slicing gaps or underwater extrusion; zooming past the fades removes
   the cavity term and shells without popping; every new Tweaks -> Terrain
   slider responds live; requested default tuning, including which close-zoom
   relief mode is on by default, is applied before `/finalize-changes`. No
   `/agent-harness` step; the unedited tree has none of these effects.
3. **Zero-cost gates (code read of the diff):** every cavity accumulation and
   the AO multiply sit inside uniform branches on a positive folded cavity
   strength; `PopulateTerrainParameters` publishes the cavity strength as fade
   times wrapper value and the effective blade density as density times shell
   fade; `UpdateActiveIslands` writes zero shell `instanceCount` for every
   template when the layer count is zero or the shell fade is zero or below.
4. **Shipped zoomed-out state (code read, after the user's tuning):** the
   shipped cavity and shell quartets have `high` 0 and `endHeight` at or below
   `kfCameraFramingDefault`, so at `kfCameraFramingDefault` and
   `kfFramingMaximum` the folded cavity strength is 0 and every shell
   `instanceCount` is 0; a user-chosen exception is recorded as the user's
   decision.
5. **Depth, shoreline, and masks (code read):** the shell's height reads sit
   inside `Terrain.frag`'s sharpening condition, with raw percentages outside
   it; `kPipelineTerrainGrassShells` carries `kDepthTest` and `kDepthWrite`;
   the shell vertex shader keeps the sink, applies the `(layer + 1) / L`
   offset, and applies zero offset where own elevation is at or below zero —
   for a shoreline triangle with vertices at +0.5 m and -1 m, the -1 m vertex
   does not extrude and every fragment at or below zero own elevation has land
   weight 0 and discards; for a mixed pixel with raw rock 0.75 and vegetation
   0.25 at Mask Height Sharpness 1, the sharpened rock percent reaches the
   full non-snow share, so the shell grass weight is 0 and the pixel discards.
6. **Client-only (code read plus build):** criterion 1's Server build passes;
   every new runtime reader or writer is in a whole-file `BT_CLIENT` source; no
   diff under `Engine/Source/Frame/`, `Common/`, or `DataPacker/`.
7. **Residency and decode (code read):** `UpdateActiveIslands` writes the
   shell records for the acquired framebuffer every frame with mesh ranges
   from the residency loop's locals, `firstInstance` = base times `L`, and
   `instanceCount` = mesh-visible count times `L`; the shell vertex shader
   decodes placement and layer from the same `L` that
   `PopulateTerrainParameters` publishes from the same wrapper in the same
   `Graphics::RenderGlobal` call.
8. **Record-once (code read):** `CommandBufferRecordMain.cpp` binds
   `kPipelineTerrainGrassShells` and records one `vkCmdDrawIndexedIndirect`
   per template from the shell record of the command buffer's framebuffer
   index, inside the `kGpuTimerTerrain` bracket after the terrain loop, under
   no condition on a wrapper, framing, or layer count.
9. **Cavity bounds (code read):** the cavity factor is clamped to `[0, 1]` and
   multiplied only into `fAmbientOcclusionFactor`; each material deficit uses
   a value `Terrain.frag` already computes, grass only inside the existing
   grass-albedo branch of `ApplyTerrainDetailLayer`.
10. **Disabled-path parity (code read of the diff from the session
    baseline):** every changed `Terrain.frag` and `Terrain.vert` line, and the
    shared include, is either inside a branch false at zero folded cavity
    strength, or an extraction, local name, or return value whose expressions,
    operand order, and texture reads equal the baseline lines it replaces; the
    terrain indirect record fields are written from the baseline's
    expressions; every shell record is zero-instance at layer count zero.
11. **Descriptor capacity (code read):** the sum of every pipeline's
    combined-image-sampler descriptors per set, times four framebuffers,
    including the shell pipeline's five `kiMaxIslands`-wide arrays, stays at
    or below the pool's 16,384; criterion 2's client launch creates the
    pipeline.
12. **Related comment (code read):** `ShaderFunctions.h` no longer names
    `Terrain.frag` as `SunLighting`'s sole caller.
13. **Tweaks contracts (code read):** each new slider label is its wrapper
    identifier's words without the `g` prefix, in wrapper declaration order.
14. **Documentation (read):** `Engine/Data/Shaders/Terrain/AGENTS.md` states
    the cavity and shell-pass contracts section 5 lists.

## Notes

- No criterion needs a run on the unedited tree: criteria 1 and 2 cover new
  behavior the unedited tree cannot show, criterion 10 compares against the
  baseline by code reading, and the rest are code reads of the diff.
- Estimated size: about 18 hand-edited files and about 500 added lines.
