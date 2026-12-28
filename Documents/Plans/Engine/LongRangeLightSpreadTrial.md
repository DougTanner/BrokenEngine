<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T16:00:57.327Z","dependsOn":["Documents/Plans/Engine/CompassNeutralSurfaceLightReads.md"],"tier":3} -->
# Long-Range Light Spread Trial

## Context

The user asked for a follow-up Plan to test a second spread design, called
Option 2 when the landed spread was planned, and to judge it against the landed
look. The landed spread is a soft glow: 16 passes whose blur distance grows
evenly. Its light falls off slowly near the light and ever faster far away, so
little is left past 50 m. Option 2 takes fewer passes, each reaching 1.45 times
farther than the one before, up to 40 m. Its light falls close to the inverse
square of the distance, as real light does.

The user's quality goals are the yardstick: low pixelation, proper diagonal
spread, a smooth far spread without bands, and light that holds steady while the
camera or the lights move.

All numbers are simulated for one white disc light of radius 2 m on flat ground
at Medium, 4K and the default zoom. The model of Option 2 did not include the
landed fixes to deposits, storage and texture snapping, so the trial decides.
The landed numbers, including those Option 2 is compared with, use the settings
from before the user's final tuning. The tuned look was not simulated.

| | Landed spread | Option 2 |
| --- | --- | --- |
| Slope of brightness against distance | steepens all the way | -2.0 to -2.4 from 5 to 40 m; the inverse square is -2 |
| Half / 90 percent of the light lies within | 14.5 / 31.2 m | 6.4 / 40.8 m |
| Diagonal over axis at 20 / 40 / 60 m | 1.00 / 1.00 / 1.02 | 1.005 / 1.006 / 1.009 |
| Wall facing the light over wall facing away, 40 m | 14 | 27 to 32 |
| Texture reads per refresh | 270M | 50M to 68M |

The tuned Medium settings need about as many reads as the landed ones above, and
Option 2 with the tuned texture sizes about a quarter of that (both computed
from texture sizes and tap counts).

Brightness against the spread before the landed one, which the landed spread
follows within 5 percent out to 40 m and which it drops below at 60 m (0.34):

| Distance, m | 2 | 5 | 10 | 15 | 20 | 30 | 40 | 60 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Option 2 | 4.7 | 1.3 | 0.54 | 0.41 | 0.39 | 0.52 | 0.96 | 7.1 |

The known risk is close to the light. "Crease" is the 99th percentile of the
slope change between neighboring texels, in percent of the local light; high
values look like facets or rings. All three rows use the same model and a late
texture multiplier of 0.05:

| Distance, m | 5-10 | 10-20 | 20-30 | 30-45 |
| --- | --- | --- | --- | --- |
| Near-landed settings | 0.37 | 0.21 | 0.26 | 0.56 |
| Option 2 | 3.64 | 1.23 | 0.41 | 0.24 |
| Option 2 with 16 taps in 3 rings, 202M reads | 3.52 | 1.00 | 0.36 | 0.20 |

So Option 2 is about ten times rougher at 5 to 10 m and smoother past 30 m, and
more taps do not cure the near part.

The Low lighting level is a second risk. Low has its own coarser textures (the
Low row of `kpLightingLevels` in `GraphicsQualityWrappersBase.cpp`), but it
shares the spread distances, directionality, tap counts, pass count and
`gCombineCurve` with Medium and High, so Option 2 changes Low too. A coarse pass
that pushes light along its tap directions can give equal lights unequal light,
and a moving light then pulses. The Low row was chosen to stop that with the
landed values, where pass 0 is the first pass that pushes light. With it, 16
equal blasters measured in the game at 1600x904 were 0.98 percent apart in
pass 0. In Option 2 pass 0 only filters and pass 1 is the first to push, so that
result says nothing about Option 2.

## Design

Build Option 2 on the landed shader and let the user compare two builds.

- `RenderLightingGlobal` (`LightingUniforms.cpp`) works out each pass's distance
  and publishes it in `SpreadPassNormalizationLayout`, which gains
  `float fSpreadDistance`. Pass 0 gets zero, so it only filters the deposit; at
  the shipped `gSpreadDistance` it also spreads. The last pass gets
  `gSpreadDistanceEnd`, and each pass before it the next one's distance divided
  by 1.45, a named constant. This replaces the even growth and its conversion by
  pass count.
- `LightingSpread.frag` reads that value in place of the mix of
  `fSpreadDistanceStart` and `fSpreadDistanceEnd`. Both `GlobalLayout` fields,
  `gSpreadDistance` and its slider then have no use and go.
- Settings in `LightingWrappersBase.h`: `gSpreadPassCount` 12,
  `gSpreadDistanceEnd` 40, `gSpreadDirectionCount` and `...End` 8,
  `gSpreadRingCount` and `...End` 2, `gSpreadDistanceFalloff` and `...End` 0.4,
  `gSpreadDirectionality` and `...End` 1. The landed ring rule adds a tap per
  ring, so the outer ring has 9 taps where the model had 8.
- Equal pass weights: `gCombineCurve` starts at zero, unlike the landed curve,
  so pass 0 stays out of the combine, and is flat at about 297 from the second
  of its 24 reference passes on, which keeps the sum of the weights. Letting the
  unspread deposit in would bring back flicker near small lights. The model gave
  pass 0 an equal share. The curve split gives pass 1 a little more than the
  others and the last pass a little less.
- Brightness: the author suggests starting with `gSpreadBrightness` doubled,
  which put 10 to 30 m at 0.8 to 1.1 of the landed light before the final
  tuning, and then tuning with the user. The combine already caps the brighter
  center.

If the creases show, the first thing to try is a smaller growth ratio with more
passes, since extra taps did not help in the model.

## Unresolved decisions

Which look stays? Only the user can decide, by looking at both builds; the
observed answer is the evidence that completes this Plan.

- A. Keep the landed spread. Nothing changes; the trial edits are removed and
  the Plan completes with no realized change.
- B. Adopt Option 2 with the settings the user tuned.

The author has no recommendation before the comparison: Option 2 is expected to
be better for long range and worse for smoothness near the light, which the user
put first.

## Critical files

- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Data/Shaders/Lighting/LightingSpread.frag`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Ui/LightingWrappersBase.h`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenLighting.cpp`

## In scope

- `RenderLightingGlobal`: pass distances, the spread distance fields and the
  comments that describe the conversion by pass count.
- `SpreadPassNormalizationLayout`, and `fSpreadDistanceStart` and
  `fSpreadDistanceEnd` in `GlobalLayout`.
- `LightingSpread.frag` `main`: where the pass distance comes from.
- The spread settings and `gCombineCurve` named above, and the
  `Spread Distance` slider.
- `Engine/Data/Shaders/Lighting/AGENTS.md` `## Pipeline Contracts`: the bullets
  on pass 0's distance and on the conversion.

These edits land only under decision B.

## Out of scope

- The tap weights and re-encoding in `LightingSpread.frag`, deposits, storage
  formats, texture sizes, snapping, and the temporal blend.
- The tone curve in `LightCombine.comp`, and how surfaces read the light.
- A switch between the two looks in the shipped game.
- The lighting area's margin.

## Risk triggers and invariants

Tier 3: `SpreadPassNormalizationLayout` and `GlobalLayout` change size on the
CPU and GPU sides.

- Both layouts keep the same members and order in C++ and GLSL.
- Taps per ring stay between `kuiMinRingDirectionCount` and
  `kuiMaxRingDirectionCount` at every slider value.
- Each pass's tap weights sum to one, and no value becomes NaN.
- Pass 0 has zero distance and no weight in the combine when there is another
  pass.
- No simulation, CRC, wire, save or replay effect.

## Acceptance criteria

- Client, Server and ModelViewer Debug x64 build with no errors or warnings.
- By reading: the pass distances are 0 for pass 0, 0.97 m for pass 1 and 40 m
  for pass 11, and each is 1.45 times the one before from pass 2 on.
- The user is the judge, under `.agents/references/visual-verification.md`.
  Run the landed look from the primary checkout and Option 2 from this worktree,
  one after the other, on the same quicksave of a fight at night (Ctrl+F5
  saves and Ctrl+F6 loads in the game; both builds use the same save folder).
  Look over open sea and beside an island, at default zoom and fully zoomed out,
  at:
  - pixelation: facets or rings within 10 m of a blaster, a beam impact and an
    explosion;
  - diagonal spread: the outline of a lone explosion;
  - far spread: a distant light's glow on dark water;
  - steadiness: a slow camera pan over a resting fight, and a slowly moving
    light.
- The user's choice between A and B is recorded, with the tuned settings if B.
- Under B, before landing, lights at Low are measured again with the tuned
  settings, on the Debug server and client through `/agent-harness` with fresh
  app data. The sum spread is at most 3 percent in pass 0 and in pass 1, or the
  user accepts the measured values. It is the largest minus the smallest summed
  light of 16 equal blasters, in percent of the mean:
  1. Client: `resize` to 1600x904 and keep the starting zoom. `key` `ESC`,
     `click` `GRAPHICS` in window `PauseMenu`, then `Low##Lighting` in window
     `GraphicsMenu`. `describe_ui` must show it `checked`. `click` `Back`, then
     `RESUME` in window `PauseMenu`.
  2. Server: `reset`, then at once `pause {"paused":true}`. Repeat until
     `status` shows `paused` true and `tick` below 5.
  3. Server, still paused: `inject_payload` with 16 `SpawnBlaster` entries,
     `coord` `[0,0]`, `vecPosition` on a 4 by 4 grid from (-90, -130), stepping
     7.137 m east and 7.291 m north, `vecVelocity` `[0.001,0]`, `alignment`
     `"fleet"`.
  4. Server: `pause_at_tick` at the current tick plus 1, then at tick 6, waiting
     each time until `status` shows `paused` at that tick. Then `save` to a
     `.save` file and `load` it with `"pauseAfterLoad":true`. The client runs
     behind the server and shows no blasters without the load.
  5. Client: poll `describe_scene {"unitTypes":["battleship","blaster"]}` until
     `gameFlags` has `kPaused`, `counts.blasters` is 16, cell `[0,0]` has
     `lastRenderedTick` 6, and the camera is the same in two replies and rests
     over the battleship.
  6. Client: `pin_graphics`, two `presentation_continuity_probe` calls,
     `dump_render_target` `Spread` with `raw:true` and `channel` 2 at `index` 0
     and at `index` 1 (the pass), and a third probe. The probes may differ only
     in `publishedFrames`.
  7. For each dump and blaster, add the four half-float values of every texel
     whose center lies within 3 m of the blaster in x and in y. Row 0 is the
     north edge, and the dump covers the probe's `lighting.currentArea` (left,
     top, right, bottom).

## Coordination

- This Plan waits for
  `Documents/Plans/Engine/CompassNeutralSurfaceLightReads.md`: both change how
  bright surfaces look, and tuning brightness twice would waste the user's time.
- `Documents/Plans/Engine/OffscreenLightMargin.md` sizes the lighting margin for
  the landed reach. Adopting Option 2 makes a wider margin more useful.

## Notes

`Documents/Investigations/Engine/RefactorCandidates.md` suggests publishing
finished per-pass directionality and falloff when this layout next changes. That
is not part of this trial.
