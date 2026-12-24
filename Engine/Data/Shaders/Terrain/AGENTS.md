# Terrain Shaders - Island Elevation and Compositing

Terrain composites island heightmaps into visible and shadow elevation targets,
then renders per-island meshes from bindless island textures.

## Elevation Contract

- Island footprints can overlap underwater, so both elevation targets blend
  them with MAX. In the visible composite, R holds the highest terrain, G the
  greatest raw negated shore distance, B the unwarped crop-eligible negated
  shore distance, and A the crop-edge fade weight. Islands are linearly
  sampled before MAX and consumers filter the composite bilinearly, so G only
  approximates nearest-shore distance for unsaturated offshore samples outside
  crop-edge taper bands; inside a taper band an untapered neighbor can override
  a nearer tapered border. B and A blend independently, so the per-island A
  margin isolates a single island's B cutoff, but an overlapping island can
  keep composite A positive where a stencil straddles another island's B
  cutoff.
- Each channel's clear value is its lower bound under MAX, so single-island
  samples pass through unchanged; raising a clear value clamps only
  contributions below it.
- Water, lighting, smoke, and particles read R as the authoritative height.
  Water's shore-directed beach waves read B (shore distance) and A (crop
  weight); `BeachShoreAreaWeight` (`../Water/WaterBeach.h`) is the shared B/A
  reader for the other shore effects [Water](../Water/AGENTS.md) documents.
- Mesh vertices take surface height from the composite, but a vertex whose own
  island heightmap is below `fUnderwaterMaskThreshold` sinks to the sea floor,
  so an overlapping taller island cannot raise and expose baked-black
  submerged terrain.
- The elevation prepass applies undersea compression once, to R; G passes
  through, B and A are derived per island, and downstream users inherit that
  shaping.

## Island and Material Invariants

- The bindless island texture slot comes from instance layout, not
  `gl_InstanceIndex`, so cells may mix island templates without per-instance
  pipeline state.
- Baked island UVs derive from the unrotated vertex position and do not rotate
  with placement. Rotate mesh placement and decoded normal XY together;
  reconstructed normal Z is rotation-invariant.
- Tiled material, noise, and patch-lattice UVs come from rotated island-local XY
  before the island center is added, so they stay invariant across camera-cell
  crossings. When its patch-blend bit is set and it has an active read, each of
  rock, beach, macro breakup, grass, and soil builds one island-local patch
  triangle at one of its scales and reuses it for all of its tiled reads,
  including any at other scales. Rock and beach each sample albedo once for both
  mask sharpening and modulation.
- The material mask is R=Rock, G=Sand, B=Snow, A=Flow. Terrain does not read
  the authored Flow data, which is reserved for future use
  (`Documents/Features/Graphics/IslandFlowMaskUsage.md`).
- Snow has priority over rock and sand, adds its sun-oriented normal, and
  suppresses ambient-occlusion darkening.
- Grass-versus-soil classification runs before rock and beach modulation alter
  baked color or normals. Grass, soil, and macro breakup are gated on positive
  own-island elevation so shoreline coverage stays invariant across camera-cell
  crossings.
- `PopulateTerrainParameters` applies framing-based height fading CPU-side to
  detail normals, the canopy normal, grass and soil micro-detail albedo, and
  macro breakup; rock and beach color modulation stays mask-driven.
- The canopy normal tilts grass from the vegetation noise height like a detail
  normal. It adds no lighting term; terrain lighting shades the tilted normal.
- Island normals, ambient occlusion, and masks use the clamp sampler; detail
  textures use the repeat sampler.
- Lighting samples the single lighting layer at the fragment XY (directional)
  and at the base-height projection (ambient); smoke lighting follows Smoke
  (`../Smoke/AGENTS.md`).
