<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T16:00:54.901Z","dependsOn":[],"tier":2} -->
# Surface Light Reads That Ignore the Compass

## Context

Slopes, water and model highlights read the directional light texture in a way
that depends on the compass. The same light on the same slope gives another
brightness when both are turned by 45 degrees. The light spread itself is now
round, so this is the compass bias that remains. The user asked for light with
proper diagonal behavior, and agreed that these reads come next.

The texture holds four values per color, the light arriving from east, west,
north and south, in a `cos^2` encoding (`Engine/Data/Shaders/AGENTS.md`).
Causes, confirmed in the code:

- `DirectionalLighting` and `WaterLighting` (`ShaderFunctions.h`) weight each
  value by the plain cosine of the surface normal. For the `cos^2` encoding that
  is wrong in both directions: a single ray loses light on the diagonal, and
  light from all around gains it.
- `Model.frag` treats the four values as four fixed lights (`kCardinalDirs`), so
  a highlight can only sit on facets that face near a compass direction.

Brightness of a surface facing the light, on the diagonal over on an axis
(1 is right):

| Case | Terrain today | Water today, dim / 5 times brighter |
| --- | --- | --- |
| Single ray, computed, before the brightness curve | 0.71 | not computed |
| Light from all around, computed, before the curve | 1.41 | not computed |
| Landed spread, 5 m from the light, simulated | 1.17 | 1.17 / 1.22 |
| 10 m, simulated | 1.12 | 1.13 / 1.17 |
| 20 m, simulated | 1.06 | 1.09 / 1.12 |
| 30 m, simulated | 1.01 | 1.06 / 1.08 |
| 40 m, simulated | 1.01 | 1.04 / 1.07 |

A slope turned 90 degrees away from a diagonal ray should read nothing and reads
0.35 of the light today (computed). A highlight on a facet facing a diagonal ray
is 0.025, 0.17 and 0.45 of the axis one at roughness 0.3, 0.5 and 0.7
(computed; GGX distribution and N dot L only, view straight down, facet tilted
45 degrees).

The simulation is a small model of the landed spread (16 passes, a 2 m square
light, a uniform 0.4 m grid, exact arithmetic) followed by the shader's read
formulas. The game was not measured. It used the settings from before the user's
final tuning, so every simulated number here and in `## Design` is for those
settings, not the shipped ones.

At the shipped `gLightingWaterNormalSoften` of 1 (it was 0.5 in the model),
`WaterLighting` gives all four values equal weight and ignores the normal. So
the water columns and the water part of the first cause apply only when that
setting is below 1.

## Design

Add one read function in `ShaderFunctions.h`, used per color by all three. It
takes the four values E, W, N, S and the unit horizontal normal `m`:

- The ray part, which `LightCombine.comp` already rebuilds:
  `d = (sqrt(E) - sqrt(W), sqrt(N) - sqrt(S))`. Its light is `|d|^2`, and the
  surface reads `|d| * max(0, dot(d, m))`.
- The rest: take `d.x^2` from the larger of E and W, and `d.y^2` from the larger
  of N and S. Nothing goes below zero, because `E - (sqrt(E) - sqrt(W))^2` is at
  least W when E is the larger. The surface reads what is left of the value on
  its side of each axis times the square of that component of `m`.
- The result is the sum. A zero normal reads zero, as today.

Then:

- `DirectionalLighting` uses it in place of the four cosine weights.
- `WaterLighting` mixes it with a quarter of the four values' sum by `fSoften`,
  which is what its softened weights do today.
- `Model.frag` replaces the loop over `kCardinalDirs` with one light along the
  normal's horizontal direction, with this read as its color. A facet and its
  light that share a compass direction keep today's result, because the other
  three lights do not reach the facet. One light also costs less than four.

Result of the same model with the new read (1 is right):

| Case | Terrain | Water, dim / 5 times brighter |
| --- | --- | --- |
| Single ray, and light from all around, computed | 1.00 | not computed |
| Landed spread, 5 m, simulated | 0.96 | 0.98 / 0.98 |
| 10 m, simulated | 0.96 | 0.97 / 0.97 |
| 20 m, simulated | 0.98 | 0.98 / 0.97 |
| 30 m, simulated | 0.99 | 0.99 / 0.98 |
| 40 m, simulated | 1.05 | 1.04 / 1.01 |

- A surface facing a light in a compass direction keeps today's brightness, so
  terrain needs no new settings. Water looks the same as today at the shipped
  `gLightingWaterNormalSoften`; at 0.5, averaged over all ripple directions, it
  gets 3 to 14 percent darker (simulated).
- The per-value power loop in `Water.frag` stays. At the shipped settings it is
  the only compass bias left on water: before the brightness curve, a single
  diagonal ray reads 32 percent brighter than one on an axis (computed). With
  the settings before the final tuning, the ripple average after the landed
  spread was about 2 percent off even with the loop in place (simulated). Taking
  one ratio from the sum of the four values instead would have darkened that
  average by 13 to 54 percent (simulated) and forced a retune for no gain.
- A simpler rest term, today's cosine weights scaled by the share that is not a
  ray, was also tried: it leaves 1.14 at 5 m and 1.09 at 10 m on terrain
  (simulated), so the author does not recommend it.

## Critical files

- `Engine/Data/Shaders/ShaderFunctions.h`
- `Engine/Data/Shaders/Model/Model.frag`
- `Engine/Data/Shaders/AGENTS.md`

## In scope

- `ShaderFunctions.h`: the new read function, the weights and `f3Result` in
  `DirectionalLighting`, and the same in `WaterLighting`.
- `Model.frag`: the `ENABLE_SPECULAR_LIGHTING` block that loops over
  `kCardinalDirs`.
- `Engine/Data/Shaders/AGENTS.md` `## Lighting and Vector Invariants`: how
  surfaces read the four values.

## Out of scope

- Deposit, spread, combine and temporal shaders, and the texture layout.
- The per-value power loop in `Water.frag`, unless the user finds water uneven.
- Water reflection and smoke lighting, which use only the sum.
- The brightness curves and their settings, and the rule that a slope's
  steepness does not change its read.

## Risk triggers and invariants

Tier 2: shader-only visual behavior of the renderer, with no layout or binding
change.

- No square root or power takes a negative value, and a zero-length horizontal
  normal gives zero, never NaN.
- Slot order east, west, north, south, and the sign convention that an east
  normal reads the east value, stay.
- Two opposing lights still light both sides.
- No simulation, CRC, wire, save or replay effect.

## Acceptance criteria

- Client and ModelViewer Debug x64 build with no errors or warnings.
- By evaluating the landed formula by hand: a single ray at 0, 22.5 and 45
  degrees reads the same on a surface facing it and zero on one turned 90
  degrees; four equal values read the same for an east and a northeast normal;
  `E = W = 0.5` reads 0.5 for an east and for a west normal.
- By reading: terrain, water and model all use the one function, and
  `kCardinalDirs` is gone.
- The user judges the look under
  `.agents/references/visual-verification.md`, in game at night: an explosion
  beside a round hill and over open water, and a ship turning slowly near a
  steady light. Expected: no brighter arms toward the diagonals or the compass
  directions, highlights that slide smoothly around the hull instead of jumping
  between four places, and overall brightness the user accepts.

## Notes

Four values cannot hold two opposing diagonal lights: northeast plus southwest
stores the same values as light from all around. That limit stays.

## Coordination

`Documents/Plans/Engine/LongRangeLightSpreadTrial.md` depends on this Plan, so
the user compares spread looks with the final surface reads.
