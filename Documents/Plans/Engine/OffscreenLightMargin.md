<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T16:00:52.407Z","dependsOn":[],"tier":2} -->
# Light From Just Outside the View

## Context

A light outside the screen still lights the sea and land inside it only within a
narrow margin, although its glow would reach much farther into view. The light
dims progressively toward the margin's outer edge and adds nothing beyond it, so
its glow dies soon after the light leaves the screen, and comes back only when
the camera pans toward it. This was proven from code and arithmetic; it has not
been recorded on screen.

Cause, confirmed in the code:

- Deposits of off-screen lights are sent to the GPU, but clipped to
  `GlobalLayout::f4LightingArea` (`PointLightsInterpolate` and
  `AreaLightsInterpolate` rendering, `PointLightsRender.cpp` and
  `AreaLightsRender.cpp`). Anything outside that area is lost.
- `PopulateLightingParameters` (`LightingUniforms.cpp`) sizes the area as the
  view times `gExtraArea` (`MiscWrappersBase.h`).
- `LightingDepositEdgeFade` (`ShaderFunctions.h`) also dims deposits over the
  outer 5 percent of the area on every side.

Numbers at 16:9 and the default zoom (framing 300), derived from the area size
unless marked simulated:

| Extra area | Lighting area, m | Margin left and right / top and bottom, m | Margin with no edge fade, m | Texels against today |
| --- | --- | --- | --- | --- |
| 1.1, today | 283 x 159 | 13 / 7 | none | 1.0 |
| 1.5 | 386 x 217 | 64 / 36 | 45 / 25 | 1.9 |

With the settings before the user's final tuning, half of a light's glow lay
within 14.5 m of it and 90 percent within 31 m (simulated, Medium, 4K). The
shipped settings change that reach and were not simulated, so measure it before
choosing a margin. The reach is in world meters and does not follow the zoom,
while the margin scales with the zoom. Fully zoomed out (framing 600) the
margins above double; zoomed in to framing 60 they are a fifth.

## Design

The author recommends option A of `## Unresolved decisions`. It gives lighting
its own coverage multiplier, so shadows and water foam keep their size and cost:

- Add `gLightingExtraArea` beside `gExtraArea`, with the chosen default and the
  same range, and a slider in the Lighting tab.
- `RenderTargetTextures::CreateLightingTextures` and
  `PopulateLightingParameters` use it in place of `gExtraArea`, for the texture
  sizes and the area alike. Texel size in the world then stays as it is, with
  the exceptions in `## Risk triggers and invariants`.
  `TextureManager::ExtraAreaDetailTextureSize` takes the multiplier as an
  argument; its object shadow callers pass `gExtraArea`.
- `Graphics.cpp` recreates the lighting textures when the new setting changes,
  and no longer when `gExtraArea` does.

## Unresolved decisions

How much margin is worth its cost? The user can preview it without a code
change: Ctrl+F3 Tweaks, `Misc`, `Extra Area`, up to 1.5. That slider also
enlarges the shadow and foam areas, so it shows the look but overstates the
cost.

- A. Lighting only, 1.5 (recommended). Covers the simulated half-light radius in
  both directions and the simulated 90 percent radius left and right, for about
  1.9 times the lighting texels, texture reads and memory.
- B. Raise the `gExtraArea` default. One number changes, but shadows, object
  shadows and foam grow as well without needing it.
- C. Keep today's margin. No cost; glows keep dying soon after their lights
  leave the screen.

## Critical files

- `Engine/Source/Ui/MiscWrappersBase.h`
- `Engine/Source/Graphics/Managers/TextureManager.cpp` and `.h`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Graphics.cpp`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenLighting.cpp`

## In scope

Pending the user's answer:

- A: the new setting and slider; the multiplier argument of
  `TextureManager::ExtraAreaDetailTextureSize` and its callers in
  `RenderTargetTextures.cpp`; `CreateLightingTextures`;
  `PopulateLightingParameters`; the `gExtraArea` change poll in `Graphics.cpp`;
  and the `AGENTS.md` sentences that say `gExtraArea` sets lighting coverage
  (`Engine/Source/Graphics/AGENTS.md` and
  `Engine/Data/Shaders/Lighting/AGENTS.md`).
- B: the `gExtraArea` default only.
- C: no change.

## Out of scope

- Shadow, object shadow, smoke and foam coverage under option A.
- The spread kernel, its reach and brightness, and the deposit edge fade.
- A margin fixed in meters: it would need textures that change size with zoom.

## Risk triggers and invariants

Tier 2: client-only visual behavior of one subsystem.

- The lighting textures and `f4LightingArea` always use the same multiplier, so
  the world size of a spread or combine texel does not change, apart from size
  rounding and the device's image size limit.
- The deposit's world texel size, and `gfMinimumLightingDepositMeters` with it,
  keeps its value on the same terms while `CreateLightingTextures` picks the
  same mip exponent. Rounding or the device limit can change that exponent, and
  each step doubles or halves both values.
- The area still snaps to whole spread pass 0 texels, and the deposit stays at
  least twice pass 0's size.
- No simulation, CRC, wire, save or replay effect.

## Acceptance criteria

- Client and ModelViewer Debug x64 build with no errors or warnings.
- By reading: every lighting texture size and the lighting area use one
  multiplier, and object shadow, shadow and foam sizes do not change under A.
- The user judges the look under
  `.agents/references/visual-verification.md`: at night over open sea, at
  default zoom and zoomed in, pan slowly until an explosion or a resting light
  leaves the screen on each side. Expected: its glow stays on the visible water
  until the light is farther off screen than before the change, and fades
  smoothly, with no pop.
- Report the lighting GPU time before and after at the user's resolution.

## Coordination

`Documents/Plans/Engine/LongRangeLightSpreadTrial.md` may lengthen the glow. If
the user adopts it first, recheck the margin against its reach (90 percent
within 41 m, simulated).
