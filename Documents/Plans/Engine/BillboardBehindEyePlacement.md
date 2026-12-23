<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T17:14:46.877Z","dependsOn":[],"tier":2} -->
# Draw offscreen billboards whose target is behind the eye

## Context

`Engine/Source/Frame/Collections/Billboards/AGENTS.md` `## Unique Aspects` says
offscreen-only indicators are "clamped to the viewport edge (aspect-corrected)
rather than hidden, producing edge arrows". For a target behind the eye plane
that is false: the arrow is placed on the opposite edge and is never drawn.
Confirmed by reading `BillboardsInterpolate::Render`
(`Engine/Source/Frame/Collections/Billboards/BillboardsRender.cpp:44`):

- **Mirrored placement.** Lines 73-76 divide x, y, and z by clip `w`. Behind
  the eye `w` is negative, so x and y change sign, and the edge clamp at lines
  85-89 puts the icon on the mirrored edge.
- **Depth outside the clip range.** Line 75 keeps the target's own depth.
  Behind the eye it comes out above 1 while line 76 sets `w` to 1, and the
  pipeline has depth clamping off
  (`Engine/Source/Graphics/Objects/PipelineCreator.cpp:309`), so the whole quad
  is clipped. The same line also clips the arrow of a target in front of the
  eye but past the far plane.
- **Wrong visibility result.** The `kOffscreenOnly` test at line 78 reads the
  mirrored position, so a target behind the eye can count as on screen and be
  skipped.

The `kOffscreenRotate` heading is already right for these targets, because it
reads the view-space position (line 95).

The camera reaches this state with the allowed settings. For a target at the
look-at's height, clip `w` is `d + y * sin(tilt)`, where `d` is the eye distance
`CameraBase::CalculateMatricesAndVisibleArea`
(`Engine/Source/Graphics/CameraBase.cpp:725`) derives and `y` is the target's
north offset from the look-at. With the Sandbox tuning
(`Projects/BrokenEngineSandbox/Data/TuningConstants.json`: `kfFramingMinimum`
60, `kfFramingFieldOfView` 25, `kfCellApothem` 450) and the ranges in
`Engine/Source/Ui/GraphicsSettingsWrappersBase.h:29`:

- at the default field of view 15 and tilt 20, zoomed fully in, `d` is about
  101 and a target more than about 295 m south is behind the eye;
- at field of view 25 and tilt 45, `d` is 60 and the limit is about 85 m.

A cell is 900 m from south to north, so such a target can lie in the camera's
own cell and does not depend on which other cells are loaded. At the default
framing of 300 with the default field of view and tilt, the limit is about
1477 m.

Worked numbers from the code, for aspect 2, field of view 25, tilt 45, framing
60, `fSize` 0.1, `fExtra` 0, and both offscreen flags. Offsets are east, north,
up in meters from the look-at; near is 0.4 and far is 400
(`Engine/Source/Graphics/CameraBase.cpp:748`):

| Row | Offset | Clip `w` | NDC now | Result now | Icon wanted |
|---|---|---|---|---|---|
| 1 | (20, -200, 0) | -81.4 | (-0.55, 7.83) | at (-0.55, 0.9), clipped, depth above 1 | (0.55, -0.9) |
| 2 | (0, -66, 60) | -29.1 | (0, 0.66) | skipped as on screen | (0, -0.9) |
| 3 | (400, 600, 0) | 484.3 | (1.86, 3.95) | at (0.95, 0.9), clipped, depth above 1 | (0.95, 0.9) |

Nothing in this repository registers a billboard type or calls `Add` or `Sync`,
so there is no visible failure yet; the first consumer would meet it. The fault
predates the heading fix that found it, and that fix left placement out of its
scope.

## Design

Every choice here is the author's recommendation, not a user decision.

All in `BillboardsInterpolate::Render`:

- Decide "behind the eye" from clip `w` being zero or less, read before line 76
  overwrites it. Clip `w`, not view depth, because an orthographic projection
  has `w` 1 everywhere and mirrors nothing.
- For a `kOffscreenOnly` billboard behind the eye, treat it as offscreen
  whatever its projected position is, and divide clip x and y by
  `min(-w, max(abs(x), abs(y)))` instead of by `w`. That keeps the true
  direction, joins the in-front result as `w` passes zero, and always puts the
  position on or past a viewport edge, so the existing clamp does the rest.
- For every `kOffscreenOnly` billboard that is drawn, write depth 0. The
  billboard pipeline has no depth test or write
  (`Engine/Source/Graphics/Managers/DynamicPipelines.cpp:253`), so the value
  only has to lie inside the clip range.
- Leave a billboard without `kOffscreenOnly` as it is. It marks the target's own
  position, so being clipped behind the eye is correct.

A target exactly on the view axis behind the eye has no direction. It needs no
handling: the position is not a number and nothing is drawn, as today.

Risk: Tier 2, one subsystem's runtime behavior (client rendering). The
collection is `BT_CLIENT` only and the changed values go only to the GPU buffer,
so determinism, CRC, replay, save, and wire are untouched. The shader layout,
shaders, threading, and allocation do not change.

## Critical files

- `Engine/Source/Frame/Collections/Billboards/BillboardsRender.cpp`

## In scope

- `BillboardsInterpolate::Render`: the perspective divide, the `kOffscreenOnly`
  visibility test, and the depth written, for `kOffscreenOnly` billboards only.

## Out of scope

- The `kOffscreenRotate` heading and its angle mapping.
- The two edge clamp expressions, which stay in lockstep with
  `Engine/Data/Shaders/Particles/Billboards.vert`.
- Billboards without `kOffscreenOnly`.
- `shaders::BillboardLayout`, both Billboards shaders, and the pipeline state.
- The camera, its tilt and field of view ranges, and cell loading.
- Adding a consumer, a harness command, or a test to observe the result.

## Acceptance criteria

1. Working the three table rows through the changed function by hand gives the
   "Icon wanted" column, with none skipped and depth 0.
2. For a `kOffscreenOnly` target in front of the eye, the visibility result and
   the x and y written are unchanged; for a billboard without `kOffscreenOnly`,
   everything written is unchanged.
3. The heading, both clamp expressions, the layout, and the shaders are
   unchanged in the diff.
4. The BrokenEngineSandbox client builds through `/compile`.

No live or visual check applies, because nothing submits a billboard.

## Notes

- If a consumer exists when this Plan is claimed, add a visual check through
  `.agents/references/visual-verification.md` with the camera zoomed fully in
  and tilted, and the target far to the south.
