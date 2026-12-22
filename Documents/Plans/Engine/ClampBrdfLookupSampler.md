<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:04:26.364Z","dependsOn":[],"tier":2} -->
# Clamp the BRDF lookup sampler at its edges

## Context

`Engine/Data/Shaders/Model/Model.frag:185` samples the BRDF lookup at
`vec2(NdotV, 1.0 - perceptualRoughness)`. The table is not periodic:
`Engine/Data/Shaders/Model/ModelGenBrdfLut.frag:59-81` stores view angle on U
and inverted roughness on V, so opposite edges hold unrelated values. The
descriptor for `kiModelBindingBrdfLookupTable`
(`Engine/Source/Graphics/Objects/ModelPipeline.cpp:22`) nevertheless asks for
`kSamplerRepeat`. A lookup at an edge should use only that edge's values.

With ordinary linear filtering, repeat addressing blends the first and last
texels equally at U=1 or V=0, while clamp-to-edge uses only the edge texel
(Vulkan 1.2 specification, texel filtering and wrapping operations).

- Reached at both edges: `Model.frag` clamps roughness and `NdotV` to at most 1,
  so a fully rough material gives V=0 and a surface facing the camera gives U=1.
  The lower clamps keep the other two edges out of reach.
- Affected band: the table is 512x512 with one mip level
  (`Engine/Source/Graphics/Managers/TextureCache.cpp:110-140`), so roughness or
  `NdotV` must be above 0.9990234375, half a texel from the edge.
- Size: for a fully rough material with specular color 0.04, the specular
  coefficient `specularColor * brdf.x + brdf.y`, before lighting, was computed
  from the generator's formula as below. The last row also blends in the U edge.

  | `NdotV` | Edge only | With repeat |
  |---|---|---|
  | 0.1 | 0.0353 | 0.3211 |
  | 0.5 | 0.0187 | 0.0444 |
  | 1.0 | 0.0124 | 0.2682 |

- These numbers assume anisotropic filtering is off. It is a player setting, on
  by default (`Engine/Source/Ui/GraphicsSettingsWrappersBase.h:24`), and the
  repeat sampler uses it. The effect with it on was not computed.
- Known example:
  `Engine/Data/Models/DualGeodesicIcosahedron/DualGeodesicIcosahedron.gltf:88-89`
  is an untextured, nonmetallic material with roughness 1, which ModelViewer can
  show. How many other models reach the band was not established.

## Design

Recommended: in the `kiModelBindingBrdfLookupTable` descriptor, replace
`DescriptorFlags::kSamplerRepeat` with the existing
`DescriptorFlags::kSamplerClamp`. In
`Engine/Source/Graphics/Managers/TextureManager.cpp` the two samplers share
filtering, LOD range, and anisotropy settings and differ in addressing, so
nothing else about the lookup changes. Every model pipeline, in the game and in
ModelViewer, gets this descriptor from `ModelPipeline::Create`, so the one edit
covers them all.

## Critical files

- `Engine/Source/Graphics/Objects/ModelPipeline.cpp`

## In scope

- The sampler flag of the `kiModelBindingBrdfLookupTable` descriptor in
  `ModelPipeline::Create`.

## Out of scope

- The irradiance and prefiltered cubemap descriptors beside it, which keep
  `kSamplerRepeat`.
- `Model.frag`, `ModelGenBrdfLut.frag`, the cached lookup texture, and the
  sampler definitions in `TextureManager.cpp`.

## Acceptance criteria

- The BRDF lookup descriptor uses `kSamplerClamp`; the two cubemap descriptors
  are unchanged.
- The client and ModelViewer build.
- With anisotropic filtering off, `DualGeodesicIcosahedron` in ModelViewer
  renders without validation errors, and its image-based specular is no brighter
  than before the change, checked through
  `.agents/references/visual-verification.md`. The finding came from reading
  code and computing the table, so no reproducing run is recorded.

## Notes

- Tier 2, trigger: scoped rendering behavior in one client subsystem. No
  simulation, CRC, wire, save, shader layout, or `.pack` exposure.
