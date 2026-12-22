# HexShields - Geodesic Shield Meshes

Client-only geodesic shield meshes with directional damage visualization. Fully
owner-driven — no autonomous simulation; a game-layer collection owns lifetime,
per-frame `Sync` data, and damage-channel writes (including the slot-recycling
policy).

## Unique Aspects

- Directional damage channels: pointer-array count matches the shader-side
  direction constant — keep header in sync. Independent vertex-stage and
  fragment-stage intensities per direction.
- Full carry-forward: every column carries to the next frame, then `Sync`
  overwrites all but the type index. A shield whose owner skips `Sync` keeps
  its last values.
- Dual pipeline, shared buffer: the main and lighting pipelines (`kuiCrc`) share
  one dynamic storage buffer and both rebind on resize. `EndRender` always
  publishes the main count so shield geometry stays visible, and publishes the
  same count to the lighting pipeline when `gbLightingRefreshFrame` (`Render.h`)
  is true or zero when it is false.
- Culled-packed GPU buffer: per-element visibility test with margin; culled
  elements do not advance the write cursor, keeping the buffer tightly packed.
- Type-registry colors: `TypeRegistry<HexShieldsType>` holds the per-type-index
  main + lighting colors (packed ABGR uint32) and minimum intensity; both colors
  decode to float4 inside the render loop.
