# Island Octahedral Impostor Forests

Revisit When: authored 3D tree models are available to bake octahedral impostor
atlases from (instead of procedural blobs) and a forest-density and
cluster-coverage design is ready.

## Context

The core idea — client-only GPU-scattered octahedral impostor trees on islands
with zero `DataPacker`, `.pack`-format, `BT_SERVER`, or deterministic CRC
impact — is worth revisiting once real tree art exists.

An earlier prototype built on a procedural canopy atlas was rejected after
visual review. Its findings should shape any future plan:

- **Bake from authored 3D tree models.** Never generate the octahedral impostor
  atlas from procedural blobs; bake it offline or from real authored 3D tree
  assets so silhouettes, branching, foliage breakup, and normals read as real
  trees.
- **Much smaller tree scale.** Trees need to be much smaller relative to the
  island scale than the 2 m lower slider bound tested in the rejected
  prototype.
- **Cohesive forests, not sparse random individuals.** Placement needs actual
  forests — dense forest canopy patches with believable tree grouping,
  edge-to-interior density falloff, and species/scale/orientation variation —
  rather than isolated random trees scattered across slopes.

## Scope

- Bake upper-hemisphere octahedral impostor atlases from authored 3D tree
  models (multiple tree variants for forest variety).
- Client-only GPU scatter on visible, mesh-resident islands that produces
  cohesive forest patches (grouped stands, dense interior canopy coverage,
  natural forest edges, and slope/biome/elevation gating).
- Client-only indirect rendering pass for scattered forest impostors integrated
  with terrain lighting, depth, shadows, and RTS framing distances.
- Live Tweaks controls for forest scale, density, clustering, and fade
  parameters, supporting tree scales well below 2 m.

## Out of scope

- Procedural blob or synthetic placeholder impostor atlases.
- Changes to simulation state, `BT_SERVER`, deterministic CRC, or gameplay
  pathing/collision.
- Full-detail individual 3D tree mesh instancing across whole islands.

## Invariants

- **Client-only visual state:** All scatter buffers, impostor atlases,
  pipelines, uniforms, and Tweaks controls stay strictly client-side
  (`BT_CLIENT`) with zero `BT_SERVER`, simulation, or deterministic CRC impact.
- **Zero island-pack format churn:** Keep existing island `.pack` chunks and
  `DataPacker` island export format unchanged unless a separate authored-asset
  pipeline plan explicitly owns baking the impostor atlas as a client texture
  asset.
- **Bounded GPU memory and draw cost:** Scatter capacity and indirect draw
  counts remain strictly bounded and fade cleanly across RTS framing distances.

## Acceptance criteria

1. **Authored impostor quality:** Octahedral impostor atlases are baked from
   authored 3D tree models and render cleanly across camera tilt and yaw angles
   without procedural-blob artifacts.
2. **Scale and forest cohesion:** Human visual verification
   (`.agents/references/visual-verification.md`) confirms trees read at a
   realistic small scale (well below 2 m where appropriate for island scale)
   and form dense, cohesive forest patches with natural grouping and variation
   rather than sparse random dots.
3. **Client-only isolation:** Client and server build cleanly, and replay /
   simulation CRC behavior is unchanged.
