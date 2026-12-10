<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T17:01:22.287Z","dependsOn":[],"tier":3} -->
# Convert retained water foam to a world-space grid of foam tiles

## Context

- Symptom: zoomed out, retained ocean foam renders as grid-locked fuzzy
  rectangles that stay a constant few pixels on screen and reshuffle whenever
  the water-mesh quad size re-latches on a new integer framing bucket
  (`CameraBase::` visible-area latch, `Engine/Source/Graphics/CameraBase.cpp`,
  `iZoomBucket` / `mf2LatchedQuadSize`).
- Proven root cause (code inspection): the foam emission source is one value
  per water-mesh vertex, not per coverage texel. `WaterDisplacement.comp`
  writes a Jacobian J into `normalImage.w` per mesh vertex, and
  `WaterFoam.comp` `NativeSource` reads it with `texelFetch`, thresholds it per
  vertex, and only then bilinearly interpolates across each quad
  (`main`, the `fSource` mix of four `NativeSource` calls). The mesh has a
  fixed quad count spread over the padded visible footprint
  (`BufferManager::CreateWaterMesh`, `CameraBase.cpp` `mf2LatchedQuadSize`),
  so the quad grows linearly with framing (about 0.3 m at framing 320, about
  0.65 m at 700). Once a quad exceeds half the shortest low wavelength
  (`gWaterLowWavelengthShortest`, `Engine/Source/Ui/WaterWrappersBase.h`),
  short waves are point-sampled below Nyquist, fold into grid-aligned
  patterns, and the per-vertex threshold turns them into soft squares a few
  quads wide.
- Current retained state: one camera-following R16F coverage texture pair
  (`RenderTargetTextures::CreateWaterFoamTextures`,
  `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`; size
  `gWaterFoamTextureSize`, `WaterWrappersBase.h`) whose world footprint
  `PopulateWaterFoam` (`Engine/Source/Graphics/Render/WaterFoamUniforms.cpp`)
  resizes to enclose the visible area every frame, so its texel size also
  grows with framing; zoom-out reprojects history through a mip read
  (`fWaterFoamHistoryMip`), adding blur. Only texels inside the visible area
  emit (`WaterFoam.comp` `bInVisibleArea`), so foam scrolled into view from
  off screen starts empty.
- Interim fix in the originating change: the low-wave foam coefficient
  `pf4LowWavesOne.w` (`Engine/Data/Shaders/ShaderMainLayout.h`, built in
  `PopulateGerstnerBand`, `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`)
  now uses the mesh-quad Nyquist-filtered amplitude, so zoomed out the
  too-short waves are filtered out of the foam source instead of aliasing.
  That keeps the per-vertex source and drops small-wave foam at altitude; it
  does not give zoom-independent foam quality.
- Assumed landed before this Plan runs: a concurrent change in the originating
  session removes the altitude-specific (low-level/high-level) foam tweaks so
  every camera height uses the low-level values, and also removes the foam
  generation fade with camera height and foam spawn noise.
- User direction (the authoring agent's record of the user's words): "convert
  the foam system to grid-based instead of single texture, then we won't need
  to height-blending between cascades, some foam will automatically be
  pre-generated in the offscreen part of the tiles, zooming out will keep the
  exact same system, just more tiles (so more CPU/GPU but quality will stay
  consistent), the tiles won't be repeats, they will use the real waves
  heights at their world-space locations to generate foam."

## Design

Replace the single camera-following coverage texture with fixed world-space
foam tiles, each holding its own retained coverage:

- Tiles are fixed in world space; a tile never moves or rescales with the
  camera, so panning and zooming never reproject or resample retained foam.
- Each tile generates foam from the real wave field evaluated at its own
  world-space texels (not a repeated or tiled pattern), at a fixed world
  resolution that does not depend on camera framing.
- Every resident tile overlapping the visible area simulates in full,
  including its off-screen part, so foam already exists when that part
  scrolls into view.
- Zooming out runs the same per-tile algorithm at the same world resolution
  with more tiles: cost grows with the covered area, quality stays constant.
  No altitude blending between cascades or material sets.
- Fragment presentation (`WaterFoamPresentation.h`
  `EvaluateWaterFoamPresentation`, called from `Water.frag`) looks up the tile
  holding each fragment's undisplaced world position and samples its coverage
  in place of the single `foamTextureSampler` footprint lookup.

The executing session resolves `## Unresolved decisions` with the user at its
preparation step (`/plan-alternatives`, then plan review and the Tier 3
`/external-grill-plan`), then implements the chosen design inside
`## In scope`. A required edit outside that boundary is surfaced for
re-planning instead of widening scope.

## Unresolved decisions

1. Tile lattice and the sparse cell grid. Cells are hexagonal
   (`kfCellApothem`, `Engine/Source/Frame/GridCoord.h`) and there is no
   absolute world position; each client conversion point rebases into the
   camera cell through a `RenderBasis` (`Engine/Source/Frame/AGENTS.md`
   `## Architecture`), and retained render rectangles carry the camera-cell
   frame through `RetainedAreaBasis` (`Engine/Source/Graphics/Render/Render.h`).
   Options: (a) a per-cell square lattice anchored at each cell's local origin,
   keyed by (`GridCoord`, tile index), with tiles clipped or overlapping at hex
   edges; (b) one global square lattice keyed by integer tile coordinates
   derived from the camera cell plus local position in `double`, the way wave
   phase already rebuilds the camera position (`PopulateWaves`,
   `WaterMainUniforms.cpp`). Recommendation: (b), because wave phase is already
   continuous in that double-reconstructed frame and a square lattice avoids
   seams at hex boundaries; each tile's position is still converted into the
   camera cell's frame at the point of use.
2. Tile size and texel spacing. The low band's shortest default wavelength is
   0.6 m, so a texel spacing at or below 0.3 m resolves every default low wave
   without aliasing; at the gameplay zoom ceiling (`kfFramingMaximum`,
   `Engine/Source/Graphics/CameraBase.h`) the untilted visible area is on the
   order of 600 m by 350 m, about 2000 by 1200 texels at 0.3 m. Options: fixed
   tile world size and texel count as constants, or tunables. Recommendation:
   constants sized so the maximum-zoom tile count stays within the budget of
   decision 3, with the texel spacing tied to the shortest low wavelength.
3. Tile residency, budget, and eviction. Options: a fixed-capacity tile pool
   (texture array or atlas) sized for the maximum framing plus a margin ring,
   evicting tiles farthest from the view; or a growable pool. Also decide
   whether an evicted tile that re-enters starts empty or is pre-warmed for a
   few seconds of simulated foam. Recommendation: fixed pool sized for
   `kfFramingMaximum` plus one ring, least-recently-visible eviction, re-entry
   starts empty (the margin ring supplies the user's off-screen pre-generation).
4. Wave-source evaluation per tile. The visible-area mesh J (`normalImage.w`)
   covers only the visible area at mesh-quad resolution, so per-tile foam needs
   its own source. Options: evaluate the low Gerstner band's compression terms
   directly in the foam compute pass at each tile texel (reusing the
   `MainLayout` low-wave arrays and phase), or render a tile-resolution J pass
   first. Either way decide the Nyquist filter for the tile texel spacing
   (replacing the mesh-quad filter on `pf4LowWavesOne.w`) and whether the
   per-vertex foam terms in `WaterDisplacement.comp` (`bComputeFoam`, the
   `fFoamA`/`fFoamB`/`fFoamD` accumulation, and the J write) are removed.
   Recommendation: evaluate in the foam pass at tile texels with a fixed
   tile-texel Nyquist filter, and remove the per-vertex foam terms that become
   unread.
5. Off-screen inputs. Terrain rejection, beach surf compression, and swash
   decay currently read the visible-area elevation crop
   (`elevationTextureSampler`) or native vertices. Decide the source for tile
   texels outside the visible area: per-cell terrain elevation data, or
   open-ocean-only generation outside the visible area. Recommendation: decide
   after reading the terrain elevation owners in
   `Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation`; never emit over
   dry land.
6. Presentation lookup and filtering. Options: an indirection texture mapping
   world tile coordinates to pool slots, or a per-frame uniform table of
   resident visible tiles. Decide mip generation per tile so far-zoom
   `textureGrad` reads stay filtered and tile borders do not seam.
   Recommendation: indirection texture plus per-tile mips with a one-texel
   border.

## Critical files

- `Engine/Data/Shaders/Water/WaterFoam.comp`
- `Engine/Data/Shaders/Water/WaterFoamPresentation.h`
- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Data/Shaders/ShaderMainLayout.h`
- `Engine/Data/Shaders/ShaderWaterLayout.h`
- `Engine/Source/Graphics/Render/WaterFoamUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Source/Graphics/Render/Render.h`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp` and its header
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp` and
  `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp` (foam
  dispatch, history copy, and descriptor bindings of the foam textures)
- `Engine/Source/Ui/WaterWrappersBase.h`
- `Engine/Data/Shaders/Water/AGENTS.md`
- `Engine/Source/Graphics/Render/AGENTS.md`

## In scope

- `PopulateWaterFoam` and its footprint sizing, snapping, shrink-settle,
  previous-area, and history-mip publication (`WaterFoamUniforms.cpp`):
  replaced by tile residency and per-tile publication.
- `RenderTargetTextures::CreateWaterFoamTextures` and the
  `mWaterFoamCurrentTexture` / `mWaterFoamHistoryTexture` pair: replaced by
  the tile pool and, per decision 6, its indirection resource; the foam
  compute dispatch, descriptor bindings, and history copy that consume them.
- `WaterFoam.comp`: per-tile integration (emission, decay, swash decay, reset)
  with the source chosen in decision 4; `NativeSource` and the visible-area
  footprint reprojection removed.
- `WaterDisplacement.comp` foam terms and the `pf4LowWavesOne.w` coefficient
  (`ShaderMainLayout.h`, `PopulateGerstnerBand`) as decision 4 resolves them.
- `WaterFoamPresentation.h` `EvaluateWaterFoamPresentation` coverage lookup
  and the `Water.frag` foam coverage binding.
- `ShaderWaterLayout.h` foam footprint fields (`f4WaterFoamArea`,
  `f4WaterFoamPreviousArea`, `f2WaterFoamAreaSize`, their inverses,
  `fWaterFoamHistoryMip`) replaced by the tile fields the design needs.
- `gWaterFoamTextureSize` (`WaterWrappersBase.h`).
- Documentation that would otherwise be false:
  `Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam` and
  `Engine/Source/Graphics/Render/AGENTS.md` `## Area Roles` and
  `## Precision and History` (foam footprint and history bullets), plus the
  `RetainedAreaBasis` comment in `Render.h` if the foam area leaves its list.
- Builds through `/compile`: BrokenEngineSandbox Debug Client and Server in
  Local data mode (shader edits are DataPacker inputs) plus every
  `recommendedTargets` row (ModelViewer calls `RenderWaterMain`).

## Out of scope

- Foam material appearance: lace texture, breakup, erosion, edge softness,
  and patch blending in `EvaluateFoamMaterial`, beyond the coverage lookup
  change.
- Visual water displacement, normals, and their mesh-quad Nyquist filtering
  and camera-framing fades (`pf4LowWavesTwo`, `fWaterLowAmplitudeScale`), the
  FFT band, and the water mesh and its LODs.
- Retuning foam tweak defaults.
- Smoke, wind, lighting, and shadow retained areas.
- Any simulation, CRC, wire, or save state: foam stays client-only render
  state outside the CRC.

## Risk tier

Tier 3. Trigger: changes the CPU/GPU shared data layout
(`ShaderWaterLayout.h` foam fields, descriptor bindings, and render-target
resources) and spans independently owned subsystems (Render populators,
Graphics Managers resources, and the Water shader family). Render is
client-only and outside the CRC (`Engine/Source/Graphics/Render/AGENTS.md`),
so determinism, wire, and save surfaces are untouched.

## Acceptance criteria

- AC-1 (visual, human sign-off per
  `.agents/references/visual-verification.md`): BrokenEngineSandbox client and
  server, Water quality above Low, Water Foam on, Tweaks at defaults, open
  ocean in view; wheel-zoom from about framing 300 to `kfFramingMaximum` and
  pan. Expected: no grid-aligned square or rectangular foam blocks at any
  zoom, no pattern reshuffle on zoom, foam detail per world area the same at
  every zoom, and foam already present on water panned in from just off
  screen. The supplied evidence records no harness setup for the original
  symptom; the pre-change observation is the user's report.
- AC-2 (static read): no retained foam state resizes or reprojects with
  camera framing; tile world size and texel spacing are independent of
  framing, and no foam code reads an altitude blend.
- AC-3 (static read): each tile's foam source evaluates the wave field at the
  tile texel's own world position, not a repeated pattern.
- AC-4 (compilation): every `/compile` build in `## In scope` succeeds with
  zero errors.

## Notes

- If the altitude-specific foam tweak removal has not landed when this Plan is
  claimed (`ComputeWaterFoamAltitudeBlend`, `fWaterFoamAltitudeBlend`, or the
  high-level foam tweaks still exist), report it at preparation instead of
  folding that removal in.
- Cost grows with the covered area by the user's choice; decision 3 bounds it.
