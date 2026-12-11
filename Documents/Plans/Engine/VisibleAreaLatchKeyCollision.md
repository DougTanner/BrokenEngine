<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T03:13:09.392Z","dependsOn":[],"tier":2} -->
# Compare visible-area latch inputs separately instead of XOR-combining them

## Context

`CameraBase::CalculateMatricesAndVisibleArea`
(`Engine/Source/Graphics/CameraBase.cpp`) latches the snapped visible-area
quad size (`mf2LatchedQuadSize`) and re-latches it only when the zoom bucket,
the level of detail, or `muiVisibleAreaLatchKey` (`CameraBase.h`) changes.
The key is one `uint32_t` built by XOR of the level of detail's quad counts,
the framebuffer extent, the float bit patterns (`std::bit_cast<uint32_t>`) of
`gFieldOfView.mfCurrent`, `fTiltDegrees` (`gCameraTilt.mfCurrent`, or 0 when
orthographic), and `fLookAtHeight`, and the orthographic flag. The comment
above it states that field of view, projection, tilt, and look-at height must
re-latch the quad size because they move the ground area at a fixed framing.

Verified root cause: XOR of the field of view and tilt bit patterns is
commutative and collides for distinct settings. Swapping the two values always
gives the same key, and other pairs collide too: 20°/15°, 31°/10.5°, and 30°/10°
all XOR to `0x00D00000`. The defaults in
`Engine/Source/Ui/GraphicsSettingsWrappersBase.h` are `gFieldOfView` 15° and
`gCameraTilt` 20°, so field of view 20° with tilt 15° (both in range) collides
with the defaults. `ResetGraphicsSettings`
(`Engine/Source/Ui/GraphicsSettings.cpp`, the Graphics Defaults reset) writes
both settings in one call, as does the saved-settings load there, so the reset
from a colliding pair leaves the key unchanged, skips the re-latch, and keeps
the old snapped span until the next zoom-bucket or level-of-detail change.

Observed effects:

- When the new settings give a larger ground area, the stale span is too small
  and the visible area loses the padding the latch sizes for.
- The water foam tile storage is rebuilt for the new settings (`gFieldOfView`,
  `gCameraTilt`, and `gOrthographicProjection` are polled with
  `DestroyFlags::kWaterFoamTextures` in `Engine/Source/Graphics/Graphics.cpp`,
  and `RenderTargetTextures.cpp` sizes it from
  `CameraBase::GameplayCeilingVisibleSpan`) as for a fresh re-latch, so when the
  new settings give a smaller ground area the stale span can exceed it. The
  kept rectangle is then clamped to the allocated tiles (`ClampToAllocated` in
  `Engine/Source/Graphics/Render/WaterFoamUniforms.cpp`) and foam fades at the
  kept edge (`fEdgeWeight` in
  `Engine/Data/Shaders/Water/WaterFoamPresentation.h`). How much of that fade
  reaches the screen depends on the foam tile size, the framebuffer aspect
  ratio, and the view's alignment to the tile grid.

Pre-existing: the key line is unchanged since commit `13e4ae197b`
(2026-11-03). Found as an accepted, deferred correctness-review finding during
a water foam change, which carries a caveat about it.

## Design

Recommended: replace the single XOR key with the separately stored previous
value of each input the key combines today (quad counts, framebuffer width and
height, field of view, tilt, look-at height, orthographic flag), and re-latch
when any one of them differs from its stored value. Exact comparison of each
float keeps the current behavior of re-latching on any change, without the
collisions. Rationale: comparing values directly removes every collision rather
than lowering their odds, as a hash would.

Client-only render state: the visible area is not part of PostRender state or
the per-tick CRC, and no serialization, `.pack`, replay, or wire format is
affected.

Risk tier: Tier 2 — scoped client render behavior in one subsystem (camera
visible-area latching), with no determinism, data-layout, or threading
exposure.

## Critical files

- `Engine/Source/Graphics/CameraBase.cpp`
- `Engine/Source/Graphics/CameraBase.h`

## In scope

- The `uiLatchKey` computation and the re-latch condition in
  `CameraBase::CalculateMatricesAndVisibleArea`, plus the comment above them.
- Replacing the `muiVisibleAreaLatchKey` member in `CameraBase.h` with the
  per-input previous-value members the comparison needs.

## Out of scope

- Zoom-bucket hysteresis, the level-of-detail comparison, and the latched
  quad-size formula.
- Water foam tile storage sizing, the kept-rectangle clamp, and the foam edge
  fade.
- `ResetGraphicsSettings` and the saved-settings load in
  `Engine/Source/Ui/GraphicsSettings.cpp`.

## Acceptance criteria

- Changing any one latch input re-latches the quad size; in particular, with
  field of view 20° and tilt 15°, a Graphics Defaults reset (to 15° and 20°)
  re-latches on the next frame, so the snapped visible area matches what a
  fresh latch at the default settings gives.
- With no input changed, the quad size stays latched within a zoom bucket and
  level of detail as before.
- The supplied evidence records no live harness reproduction; verify on screen
  under `.agents/references/visual-verification.md` if a visual check is
  wanted.

## Notes

- The colliding values were confirmed by computing the IEEE-754 bit patterns:
  20.0f is `0x41A00000` and 15.0f is `0x41700000`, whose XOR is `0x00D00000`.
