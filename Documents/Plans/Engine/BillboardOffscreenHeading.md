<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:25:40.782Z","dependsOn":[],"tier":2} -->
# Point offscreen billboards at the target's screen bearing

## Context

`BillboardsInterpolate::Render`
(`Engine/Source/Frame/Collections/Billboards/BillboardsRender.cpp:44`) draws
edge arrows for offscreen targets. `Billboards/AGENTS.md` `## Unique Aspects`
says an offscreen-rotate indicator "rotates to point at the offscreen target".
It does not, for two reasons confirmed by reading the code:

- **Heading taken after the edge clamp.** Lines 84-88 clamp `f4Position` to the
  viewport edge, then line 93 computes the heading from that clamped position.
  The clamp has already discarded where the target was, so every target past
  the same corner gets the same heading.
- **No screen proportions.** Line 93 passes normalized device coordinates (NDC)
  to `common::RotationFromPosition` (`Common/Math/MathUtils.cpp:13`), a plain
  `atan2(y, x)`. One NDC unit in x covers the aspect ratio times as many pixels
  as one in y, so on a non-square screen the heading is wrong even before the
  clamp, except for a target straight along a screen axis.
  `Engine/Data/Shaders/Particles/Billboards.vert:37` corrects only the quad's
  width; neither shader corrects the angle.

Worked numbers, with `fSize` 0.1 and `fExtra` 0, both offscreen flags set, and
angles counterclockwise from screen right:

| Aspect | Projected target (NDC) | Clamped icon | Heading now | Centre bearing |
|---|---|---|---|---|
| 1 | (2, 1.5) | (0.9, 0.9) | 45.0 | 36.87 |
| 1 | (1.5, 2) | (0.9, 0.9) | 45.0 | 53.13 |
| 1 | (4, 2) | (0.9, 0.9) | 45.0 | 26.57 |
| 2 | (2, 1) | (0.95, 0.9) | 43.45 | 14.04 |

The `atan2(y, x)` of the unclamped (2, 1) is 26.57, so at aspect 2 moving the
calculation ahead of the clamp is not enough without the aspect correction.

Separately, `BillboardsType::iGameType`
(`Engine/Source/Frame/Collections/Billboards/Billboards.h:25`) is declared and
never read or written anywhere in the repository. `TypeRegistry::RegisterType`
(`Engine/Source/Frame/Collections/Collection.h`) copies the type and reads only
`uiCrc`; `Render` reads only `uiCrc`, `fSize`, and `fAlpha`. This is a setting
that does nothing, against root `AGENTS.md` `## Directives` (no speculative
configuration).

No game code uses Billboards today: nothing registers a type or calls `Add` or
`Sync`. There is therefore no visible failure yet; both defects would reach the
first consumer. They were found by a findings-only code analysis of the
collection, which changed no code, so both are existing debt.

## Design

- In `Render`, take the heading for `kOffscreenRotate` from the projected
  position as it is before the clamp, with x scaled by
  `gpSwapchainManager->mfAspectRatio` so the angle is in screen proportions.
  The bearing is measured from the screen centre.
- Keep the existing angle mapping, `3*pi/2 - theta`, offset and sign unchanged.
  It is consistent with the shader: GLSL fills `mat2` by columns, so `Rotate`
  in `Engine/Data/Shaders/ShaderFunctions.h:3` turns the texture coordinates by
  `-fRotation`, and an arrow authored pointing toward increasing V is displayed
  at heading `theta`.
- Delete the `iGameType` field.

Measuring from the screen centre is the author's recommendation, not an explicit
document requirement: `Billboards/AGENTS.md` does not name an origin. It is the
smallest consistent reading, because the current code already measures from the
centre and never subtracts the icon's position. Measuring from the clamped icon
to the target would be a different behavior.

Risk: Tier 2, for one subsystem's runtime behavior (client rendering). The
whole collection is `BT_CLIENT` only and the heading is a render-phase value
written to the GPU buffer, so determinism, CRC, replay, and wire are untouched.
`BillboardsType` lives in the in-memory type registry and is not among the
serialized columns in `Members()`, so no version changes. The shader layout,
threading, and allocation do not change.

## Critical files

- `Engine/Source/Frame/Collections/Billboards/BillboardsRender.cpp`
- `Engine/Source/Frame/Collections/Billboards/Billboards.h`

## In scope

- `BillboardsInterpolate::Render`: the source position of the
  `kOffscreenRotate` heading, and its aspect correction.
- `BillboardsType::iGameType`: delete the field only.

## Out of scope

- The angle mapping, the `kOffscreenOnly` visibility test, the clamp placement,
  `shaders::BillboardLayout`, and both Billboards shaders.
- Targets behind the camera. A clip `w` of zero or less, reachable only for
  far-south targets with a tilted camera, makes the existing perspective divide
  flip or lose the projected position. No document defines what an indicator
  should do then and no consumer submits one; it needs its own decision.
- Adding a consumer, a harness command, or a test to observe the result.
- Any other cleanup in the collection.

## Acceptance criteria

1. By code reading, the `kOffscreenRotate` heading comes from the projected
   position before the clamp, with x scaled by the aspect ratio, and working the
   four table rows through the changed code by hand gives the "Centre bearing"
   column, that is `fRotation` of 233.13, 216.87, 243.43, and 255.96 degrees.
2. The angle mapping, visibility test, clamp placement, layout, and shaders are
   unchanged in the diff.
3. `iGameType` no longer appears in any C++ source or header.
4. The BrokenEngineSandbox client and server build through `/compile`.

No live or visual check applies, because nothing submits a billboard.

## Notes

- The heading also applies to a billboard with `kOffscreenRotate` but not
  `kOffscreenOnly`. It is never clamped, so only the aspect correction changes
  its result.
