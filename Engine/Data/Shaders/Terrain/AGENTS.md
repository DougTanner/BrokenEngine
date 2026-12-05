# Terrain Shaders - Island Elevation and Compositing

Terrain first composites island heightmaps into visible and shadow elevation
targets, then renders per-island meshes from bindless color, normal,
ambient-occlusion, and material-mask textures.

## Elevation Contract

- Overlapping island footprints use MAX blending because the bounds of the
  packed mip chain can overlap underwater. Packed island heightmaps use
  `shaders::kVkFormatTerrainElevationSdf` (`common::IslandHeader` in
  `Common/DataFile.h` owns the packed R/G mapping), while the visible composite
  elevation target uses `shaders::kVkFormatTerrainElevationComposite`
  (`../ShaderLayoutsBase.h`). MAX blending selects the highest terrain in R, the
  greatest raw sampled negated shore distance in G, the unwarped crop-eligible
  negated shore distance in B, and the crop-edge fade weight in A
  (`TerrainElevation.frag` owns per-island footprint masking, B cutoff, and A
  fade margin). Because each island's source texture is linearly sampled before
  MAX and consumers bilinearly filter the composite target, G estimates
  nearest-shore distance approximately at both filtering stages for unsaturated
  offshore samples outside crop-edge taper bands; inside a crop-edge taper band,
  an untapered neighbor can override a nearer tapered border. Because MAX blends
  B and A independently per channel, the per-island A margin isolates
  single-island B cutoffs, whereas an overlapping island can keep composite A
  positive where a stencil straddles another island's B cutoff.
  `RenderTargetTextures::CreateTerrainTextures` owns the clear values that set
  each channel's lower bound under MAX blending so single-island samples pass
  through unchanged; raising a clear value clamps only contributions below it.
  Water, lighting, smoke, and particle consumers read R as their authoritative
  upstream height source, while shore-directed beach waves, swash, and breaker
  foam (`../Water/WaterBeach.h`) read B and A. The shadow elevation pass
  consumes elevation (`TerrainElevation.frag` owns shader reuse and
  attachment-write details).
- Mesh vertices sample the composite elevation for surface alignment, then check
  their own island heightmap. Vertices below `fUnderwaterMaskThreshold` sink to
  sea floor so an overlapping taller island cannot raise and expose baked-black
  submerged terrain.
- Undersea compression is applied once to R in the elevation prepass; G passes
  through unchanged, `TerrainElevation.frag` derives B and A per island, and
  downstream users inherit that shaping.

## Island and Material Invariants

- The bindless island texture slot comes from instance layout, not
  `gl_InstanceIndex`; cells may mix island templates without per-instance
  pipeline state.
- Baked per-island UVs (`f2OutIslandTexcoord`) derive from the unrotated vertex
  position and do not rotate with world placement. Rotate mesh placement and
  decoded normal XY together; reconstructed normal Z is rotation-invariant.
  `Terrain.vert` forwards rotated island-local XY in meters
  (`f2OutIslandLocalPosition`) before adding the island center so material UVs,
  noise UVs, and island-local patch lattices (`MakeLocalPatchTriangle`, with
  weight selection tuned via `gTerrainPatchWeightThreshold`) stay invariant
  across camera-cell crossings. Both `Terrain.vert` and `Terrain.frag` read the
  composite elevation target (`elevationTextureSampler`) for surface height and
  also sample the island's own heightmap (`ownHeightmapSamplers` in both
  shaders, bound at `kiTerrainBindingOwnHeightmap` in `../ShaderLayoutsBase.h`)
  for per-island elevation (`fOwnElevation`): `Terrain.vert` applies the
  underwater vertex sink in `## Elevation Contract`, while `kPipelineTerrain`'s
  descriptor comment in `WorldLightingShadowPipelines.cpp` lists
  `Terrain.frag`'s uses.
- The packed material mask is R=Rock, G=Sand, B=Snow, A=Flow. Flow contains
  authored data that Terrain does not read today, reserved for future use
  (`Documents/Features/Graphics/IslandFlowMaskUsage.md`).
- Snow has priority over rock and sand, contributes its sun-oriented normal, and
  suppresses ambient-occlusion darkening. The CPU supplies rock and beach detail
  albedo and BC5 normal texture indices (`uiTerrainRockTextureIndex`,
  `puiTerrainRockNormalTextureIndices`, `uiTerrainBeachTextureIndex`,
  `puiTerrainBeachNormalTextureIndices` in `../ShaderGlobalLayout.h`) plus
  per-style mean color and luminance (`PopulateTerrainParameters` in
  `GlobalUniforms.cpp`, backed by `TextureManager` terrain catalogs), while
  grass and soil detail normals use pipeline samplers (`Terrain.frag` owns the
  bindings and sampling syntax). When an eligible read runs with positive patch
  blend strength, rock, beach, and vegetation/noise each build one island-local
  `PatchTriangle` via `MakeLocalPatchTriangle` and reuse it across their patched
  reads (`PopulateTerrainParameters` publishes effective
  `fTerrainRockPatchBlendStrength`, `fTerrainBeachPatchBlendStrength`, and
  `fTerrainVegetationPatchBlendStrength` in `../ShaderGlobalLayout.h`,
  `Terrain.frag` gates triangle construction, and `TextureGradPatched` in
  `../ShaderPatchBlending.h` selects the plain read at zero strength); each
  active rock or beach material samples patched albedo once for both height-lerp
  mask sharpening and albedo modulation (`Terrain.frag` owns the modulation
  formulas).
- Grass-versus-soil classification (`fGrassFraction`) runs before rock/beach
  modulation alters baked color or normals. Separately, `fLandWeight`
  (`Terrain.frag`, which owns the submerged-skirt and mask-sharpening rationale)
  gates `fVegetationArea` on positive own-island elevation (`fOwnElevation`) so
  shoreline coverage stays invariant across camera-cell crossings.
  `Terrain.frag` owns the noise and micro-normal calculations, reading
  `noiseTextureSampler` bound by `kPipelineTerrain` at `kiTerrainBindingNoise`
  (`../ShaderLayoutsBase.h`; `WorldLightingShadowPipelines.cpp` owns the asset
  and sampler descriptor). Framing-based height fading gates detail normals,
  grass/soil micro-detail albedo, and macro breakup CPU-side in
  `PopulateTerrainParameters`, while rock and beach color modulation remains
  mask-driven.
- Detail normals decode BC5 polarity via `DecodeTerrainNormal` and compose onto
  the macro normal via `TiltNormal` (`../ShaderFunctions.h`); `Terrain.frag`
  owns per-material normal aggregation and weighted Z scaling.
- Island normals, ambient occlusion, and masks use the clamp sampler, while
  detail textures use the repeat sampler.
- Beach-masked terrain gates procedural swash foam by the beach material mask
  (`BeachSwashFoamAlpha` in `../Water/WaterBeach.h` owns shared swash
  continuity; `../Water/Water.frag` owns water-side composition).
- Lighting samples the single lighting layer at the fragment XY (directional)
  and at the base-height projection (ambient); smoke lighting follows Smoke
  (`../Smoke/AGENTS.md`).
