# Wind Shaders - Sparse Velocity Simulation

Wind is a client-only 2D world-space velocity field that ping-pongs between two
textures and drives Smoke (`../Smoke/AGENTS.md`). Objects deposit directional or
radial velocity; active tiles spread once per frame through hierarchical
indirect dispatch.

Wind is purely visual. Its step is scaled by wall-clock delta time
([Render pause policy](../../../Source/Graphics/Render/AGENTS.md#precision-and-history)),
never by the fixed simulation tick, so the field must never feed back into
deterministic frame state. Each positive-time step traces backward along the
current velocity to find where the flow came from (semi-Lagrangian advection),
with that backward step clamped to a maximum length in texels; then adds a swirl
from noise sampled by world position so the pattern stays anchored as the camera
moves, a simplified vorticity-confinement push sideways to the flow (it keeps
swirls from smearing away), diffusion against the four neighbors, and a
frame-rate-independent decay. Every behavior constant the kernel reads from
`GlobalLayout`, except `fWindConstantDecay`, is a Low/High pair blended by the
field's own magnitude — weak wind stays laminar (smooth), strong wind turns
turbulent (churning). Add a new behavior constant as a pair, or that split stops
working for its term. The blend weight is `WindMagnitudeFactor`
(`../ShaderFunctions.h`), set by the Wind Threshold Low/High sliders, and smoke
pass B uses the same weight to blend its curl strength Low/High, so retuning the
thresholds also changes smoke swirl.

## Sparse Dispatch Invariants

- Each texture has its own occupancy storage and active list. The dilate for a
  texture reads the other texture's occupancy and writes its own texture's
  active list; the spread for that texture reads the other texture's wind and
  marks its own texture's occupancy. Crossing those indices produces stale
  dispatch coverage.
- Dilation also visits every tile set in its output texture's own occupancy, and
  clears that bit, so wind left behind by camera movement is rewritten. Only the
  dilate for the texture being written dispatches; the other texture's occupancy
  must survive until that texture is written.
- A zero-time spread copies the exact source texel without filtering or field
  evolution, returning zero outside the source image. It still rebuilds output
  occupancy, preserving the retained field through ping-pong copies.
- Camera movement and zoom move the smoke area, so dilation remaps tile centers,
  and both spread variants remap samples, from current-area UV to previous-area
  UV through `SmokeUvToPreviousUv`.
- The spread marks a tile only when its output exceeds the cutoff in
  `WindSpread.comp`, so decay must reach that cutoff or sparse work becomes
  persistent. Values at or below it can stay in the texture.
- Stored velocity is world-oriented with +Y north. Every conversion between
  world velocity and texture UV flips Y, including advection and radial
  deposits.

Render owns the publication order of the smoke values wind reads
([Ordering and Publication](../../../Source/Graphics/Render/AGENTS.md#ordering-and-publication)).
Record-once command buffers submit both ping-pong variants; runtime texture
selection, occupancy, and GPU-written active lists determine which work
executes.
