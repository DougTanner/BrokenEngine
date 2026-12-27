# AreaLights - Quad-Based Area Lights

Owner-driven quad lights producing two GPU outputs per light: a lighting deposit
quad projected through `ProjectToBaseHeight`
(`../../../Graphics/GraphicsUtils.h`, blurred texture variant) and a world-space
visible-light quad (unblurred).

## Unique Behaviors

- Externally-supplied geometry: owners `Sync` four visible corner positions plus
  a per-light intensity multiplier every frame — the geometry itself is
  parent-supplied, not just a position; type index selects baked appearance.
- Independent culling and single deposit buffer: the visible-light quad tests
  an AABB over all 8 visible + lighting vertices, the latter taken before the
  minimum deposit size, against the live visible area, while deposits bypass
  that cull (see `AreaLightsRender.cpp` for off-area clipping) and pack into one
  deposit buffer, pipeline, and cursor (`kuiCrc`) separate from the
  visible-light cursor, so deposit and visible buffers are not index-aligned.
  Deposits are emitted only when `gbLightingRefreshFrame` (`Render.h`) is true;
  when it is false, deposit buffer resizing and emission are skipped and the
  deposit indirect count is zero, while visible-light draws keep their full
  rendered count.
- Orientation and deposit expansion: the visible quad uses raw corners, and
  `AreaLightsType::bExpandLength` (`AreaLights.h` owns its default) selects
  4-direction expansion (`true`) or 2-direction width-only expansion (`false`)
  under `fLightingSize`, `gAreaLightAreaMultiplier`, and
  `gAreaLightForcedSquare` while preserving corner Z/W before
  `ProjectToBaseHeight`. `AreaLightsInterpolate::Render`
  (`AreaLightsRender.cpp`) owns the expansion, squaring, and minimum-size math
  and the deposit intensity compensation that keeps
  `gAreaLightAreaMultiplier`, squaring, and the minimum from changing the total
  light cast before projection. Each side it expands is at least
  `gfMinimumLightingDepositMeters` (`Render.h`). A type with
  `AreaLightsTypeFlags::kDivideLightingByLength` also divides deposit intensity
  by the light's length. None of these touches the visible intensity. Deposit
  corners project individually through `ProjectToBaseHeight`, so differing
  corner heights or terrain elevations can make the projected footprint
  nonsquare.
- Per-type render-time overrides: visible intensity, lighting size, and
  lighting intensity each read an optional `Wrapper*` on the type (live UI
  tuning) falling back to the baked value. The per-light size scale from
  `SyncData` multiplies the lighting size; the per-light intensity multiplier
  scales both intensities but never the size. `gVisibleLightIntensity`
  (`../../../Ui/PbrWrappersBase.h`) scales only visible intensity, and zero
  visible intensity before the per-light multiplier (including zero
  `gVisibleLightIntensity`) suppresses visible-quad emission; lighting
  deposits are unchanged by either.
