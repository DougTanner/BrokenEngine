# Terrain Shaders - Island Elevation and Compositing

Terrain first composites island heightmaps into visible and shadow elevation
targets, then renders per-island meshes from bindless color, normal,
ambient-occlusion, and material-mask textures.

## Elevation Contract

- Overlapping island footprints use MAX blending because the bounds of the
  packed mip chain can overlap underwater. Island heightmaps and the visible
  composite elevation target share the elevation and shore-distance channel
  contract (`common::IslandHeader` in `Common/DataFile.h` and
  `shaders::kVkFormatTerrainElevationSdf` in `../ShaderLayoutsBase.h` own the
  packed layout and target format). MAX blending selects the highest terrain in
  R and the greatest sampled G per rasterized texel across overlapping islands.
  Because each island's source texture is linearly sampled before MAX and
  consumers bilinearly filter the composite target, G estimates nearest-shore
  distance approximately at both filtering stages for unsaturated offshore
  samples outside crop-edge taper bands; inside a crop-edge taper band, an
  untapered neighbor can override a nearer tapered border. R clears to
  sea-floor elevation and G clears to the negated offshore limit
  (`RenderTargetTextures::CreateTerrainTextures` owns the clear assignments),
  setting the lower bound for each channel under MAX blending so single-island
  samples pass through unchanged; raising a clear value clamps only
  contributions below it. Water, lighting, smoke, and particle consumers
  currently read R as their authoritative upstream height source, while G holds
  composited negated shore distance for deferred shore effects. The shadow
  elevation pass consumes elevation (`TerrainElevation.frag` owns shader reuse
  and attachment-write details).
- Mesh vertices sample the composite elevation for surface alignment, then check
  their own island heightmap. Vertices below the underwater cutoff sink to sea
  floor so an overlapping taller island cannot raise and expose baked-black
  submerged terrain.
- Undersea compression is applied once to R in the elevation prepass; G passes
  through unchanged, and downstream users inherit that shaping.

## Island and Material Invariants

- The bindless island texture slot comes from instance layout, not
  `gl_InstanceIndex`; cells may mix island templates without per-instance
  pipeline state.
- Island-local UVs do not rotate with world placement. Rotate mesh placement and
  decoded normal XY together; reconstructed normal Z is rotation-invariant.
- The packed material mask is R=Rock, G=Sand, B=Snow, A=Flow. Flow contains
  authored data that Terrain does not read today, reserved for future use
  (`Documents/Features/Graphics/IslandFlowMaskUsage.md`).
- Snow has priority over rock and sand, contributes its sun-oriented normal, and
  suppresses ambient-occlusion darkening. Height fading gates detail-normal
  samples only; material color remains mask-driven.
- Island normals, ambient occlusion, and masks use the clamp sampler, while
  detail normals use the repeat sampler.
- Lighting samples the single lighting layer at the fragment XY (directional)
  and at the base-height projection (ambient, also passed to smoke,
  `../Smoke/AGENTS.md`).
