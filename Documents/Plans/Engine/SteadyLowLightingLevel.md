<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T20:27:11.855Z","dependsOn":[],"tier":2} -->
# Steady Lights at the Low Lighting Level

## Context

At the Low lighting level, equal lights do not give equal light. How much a
light adds depends on where it falls between the texels of the first spread
pass, so a moving light pulses.

The user tuned the lighting values at Medium. The spread distances,
directionality, tap counts and combine curve are shared by all three levels, and
so is the deposit size, because `ApplyLightingLevel`
(`GraphicsQualityWrappersBase.cpp`) has the line that sets it per level
commented out. Only the texture and blur values in `kpLightingLevels` differ by
level, and the Low row was not tuned with the rest: its Start value is still
0.09, while Medium and High use 0.2.

All numbers here are simulated unless marked otherwise, with the shipped values.
"Sum spread" is the largest minus the smallest deposited light of 16 identical
blasters, in percent of the mean; the spread change aimed for at most 3.

The numbers come from two zooms, and a wider view makes every texel larger. Sum
spread, here and below, uses the scene in `## Acceptance criteria`, at the zoom
a new client starts with (`CameraBase::kfCameraFramingInitial`). The swing of a
moving light uses the closer `game::kfCameraFramingDefault`.

| 1600x904 | Low | Medium | High |
| --- | --- | --- | --- |
| Pass 0 size, both zooms | 152x86 | 338x191 | 338x191 |
| Starting zoom: pass 0 texel, m | 2.14 | 0.96 | 0.96 |
| Starting zoom: sum spread, percent | 40.2 | 2.0 | 1.7 |
| Closer zoom: pass 0 texel, m | 1.85 | 0.83 | 0.83 |
| Closer zoom: blaster at 2 m/s, swing at 0.5 / 1 / 4 / 10 m, percent | 53 / 79 / 38 / 32 | 15 / 14 / 3 / 2 | 13 / 13 / 3 / 2 |

At 4K and the closer zoom the same swing is 26 / 24 / 9 / 7 at Low and
13 / 19 / 2 / 2 at Medium.

Cause: coarse first-pass textures together with the shared start distance
(`gSpreadDistance`) and start directionality (`gSpreadDirectionality`). Pass 0
pushes the raw deposit along its direction. Each pass 0 texel takes many samples
of the deposit, one per tap of every ring, but all texels use the same tap
pattern. Each tap therefore samples the deposit only at pass 0's coarse texel
spacing, and what it finds depends on where the light falls between those
points. The simulation separated the causes at 1600x904 Medium:

| Settings | Sum spread, percent |
| --- | --- |
| Shipped values, but Start at 0.102766 | 30.0 |
| Same, start directionality 0 | 0.30 |
| Same, start distance 0 | 0.35 |
| Shipped values, Start at 0.2 | 2.0 |

The shared deposit size makes Low somewhat worse: with the Low row's own 0.5 in
effect the sum spread is 34.4.

Low is also not cheaper than Medium in everything. At 4K it uses 71M texture
reads per refresh against Medium's 246M, but 162 MB against 97 MB.
`RenderTargetTextures::CreateLightingTextures` rounds the deposit to a power of
two times pass 0's size, and Low's small pass 0 rounds up to 8 times, Medium's
down to 2.

## Design

Change only what Low uses, so that Low meets the 3 percent mark and costs less
than Medium in texture reads and in memory. Medium and High keep the user's
values.

Start and End are the two spread texture multipliers in `kpLightingLevels`. The
recommended values below follow from the code and the table above:

- Start 0.185 rounds the deposit down to 2 times pass 0's size at 4K and at
  1600x904. Values from 0.1 to about 0.18 round to 4 times, and at 4K the memory
  passes Medium's somewhere above 0.13.
- End 0 is what Medium uses. It keeps the last passes at the smallest size and
  pays back part of the reads.

The simulation did not run any Start value between 0.102766 and 0.2, so measure
the sum spread before settling on one.

## Unresolved decisions

How should Low become steady? The look is the user's to judge. All three can be
shown to the user with the F3 Tweaks sliders before any code changes: `Spread
Texture Multiplier Start` and `End`, and the start directionality slider.

- A. Start 0.185, End 0 (recommended, because quality comes first). Low then
  looks close to Medium near a light. Low loses most of its speed advantage:
  about 210M reads at 4K, 86 percent of Medium's (estimated by scaling the
  simulated reads with the square of Start).
- B. A Start value between 0.1 and 0.13, End 0. About 60M to 105M reads at 4K by
  the same estimate. The lights probably still miss the 3 percent mark, since
  0.102766 gave 30.
- C. Keep Low's textures and give Low its own start directionality of 0, through
  a new value per level in `kpLightingLevels`. It adds no reads and simulated
  best on the sum spread, but the coarse look near a light stays, light at Low
  leaves its source less directionally, and Low keeps using more memory than
  Medium.

## Critical files

- `Engine/Source/Ui/GraphicsQualityWrappersBase.cpp`

## In scope

Pending the user's answer:

- A or B: `fSpreadTextureMultiplierStart` and `fSpreadTextureMultiplierEnd` in
  the Low row of `kpLightingLevels`.
- C: one new member of `LightingLevelValues`, its value in the three rows (0 at
  Low, the `gSpreadDirectionality` default at Medium and High), and the line in
  `ApplyLightingLevel` that sets it.

## Out of scope

- The Medium and High rows, and every default in `LightingWrappersBase.h`: these
  are the user's tuned values.
- The commented-out deposit line in `ApplyLightingLevel`. Restoring it would
  change Medium and High.
- Shaders, the deposit rounding in `CreateLightingTextures`, and the pass count.

## Risk triggers and invariants

Tier 2: scoped rendering behavior of one quality level.

- Medium and High look and cost the same as before.
- Low needs fewer texture reads than Medium. Under A or B it also needs less
  memory at 4K.
- Client-only rendering: no simulation, CRC, wire, save or replay effect.

## Acceptance criteria

- TestGame Client Debug x64 builds with no errors or warnings.
- Sum spread at Low, measured in the game through `/agent-harness`, is at most
  3 percent under A or C; under B the user accepts the measured value:
  1. Start the Debug server and client with fresh app data, `resize` the client
     to 1600x904, keep the zoom it starts with, and choose Low for `Lighting` in
     the graphics menu. The scene below was recorded at Medium, so the supplied
     evidence has no command for that choice.
  2. Server `reset`, then `pause {"paused":true}` at once. Server `status` must
     show `paused` true and `tick` below 5, because step 3 advances one tick and
     then needs tick 6 to be still ahead; otherwise repeat this step from
     `reset`. Then wait until the client camera rests over the flagship, at
     (-130, -130).
  3. While paused, inject 16 `SpawnBlaster` entries on a 4 by 4 grid from
     (-90, -130), stepping 7.137 m east and 7.291 m north, `vecVelocity`
     `[0.001,0]`, `alignment` `"fleet"`. `pause_at_tick` at the current tick
     plus 1, then at tick 6. Client `describe_scene` shows `counts.blasters` 16.
  4. `pin_graphics`, two `presentation_continuity_probe` calls that differ only
     in `publishedFrames`, then `dump_render_target` `Spread` with `raw:true`,
     `index` 0, `channel` 2, and a third equal probe.
  5. Sum the four direction values over the 6 m square around each blaster,
     placed through `lighting.currentArea`, and compare the 16 sums.

  Run it on the unedited tree first. It should show a large spread there, near
  the simulated 40 percent. On the game before the spread change the simulation
  gave 43 percent where the game measured 51, so expect the numbers to differ
  somewhat.
- The user accepts the look at Low, under
  `.agents/references/visual-verification.md`: a slowly moving blaster and a
  sweeping beam at night, beside the same scene at Medium.

## Notes

`Documents/Plans/Engine/LongRangeLightSpreadTrial.md` tries other shared spread
values, with no distance in pass 0. If the user adopts that look, measure Low
again, because one of the causes above is then gone.
