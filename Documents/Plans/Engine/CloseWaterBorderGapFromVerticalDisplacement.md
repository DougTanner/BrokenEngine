<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T04:03:14.005Z","dependsOn":[],"tier":3} -->
# Close the Water Border Gap Opened by Vertical Wave Displacement

## User reproduction check

The gap `## Context` describes comes from a source model, not a capture.
Before any design decision or edit, the claiming session stops and gives the
user these steps, then waits for the user to report whether the gap is real:

1. Run the BrokenEngineSandbox client (`BrokenEngineSandbox.sln`) with a local
   server (`BrokenEngineSandboxServer.sln`), both in a Debug or Profile build
   (Release has no Tweaks or debug keys). Launch the client with
   `--windowed 2160x2160`, or any window at least as tall as it is wide: a
   wider-than-tall window hides the gap in its extra padding.
2. Open the Graphics menu (from the Main Menu or the pause menu) and set Water
   to High. The saved Water setting carries into the launch, and Low turns off
   every wave displacement, which hides the gap.
3. Press F3 to open Tweaks. In the Misc section, leave Orthographic Projection
   off, set Field of View to 25 and Camera Tilt to 45 (both their maximums).
4. In the Water section, Isolation group, turn on Water Disable Low Waves and
   Water Disable Medium Waves; leave Water Disable Beach Waves off.
5. In the Water section's Beach tab, Shore Waves group, set Water Beach Wave
   Amplitude to its maximum (0.375), Water Beach Wavelength Offshore and Water
   Beach Wavelength Nearshore to 4, and Water Beach Phase Jitter, Water Beach
   Steepness, and Water Beach Crest Sharpness to 0.
6. Zoom all the way in with the mouse wheel. Pan so an island's shore lies just
   past the top edge of the screen, with the water at the top edge a few meters
   from the shore, where the beach waves are tallest. Pan north and south in
   small steps: the gap appears only at some camera positions.
7. Watch the top edge of the screen. The gap is a thin strip, about 2 pixels
   tall, along the top edge where the water surface is missing, so the color
   there differs from the water just below it; it comes and goes as wave
   troughs pass the edge. Also watch the bottom, left, and right edges, which
   the source model did not check. To hold a frame still, set Water Beach Wave
   Speed and Water Beach Set Speed to 0, which stops the beach waves, or press
   Space to pause gameplay.
8. Repeat with Water Disable Low Waves and Water Disable Medium Waves off and
   Water Disable Beach Waves on, to check whether Low and Medium waves open the
   gap on their own.

If the user confirms the gap, the session continues with
`## Unresolved decisions`. If the user cannot reproduce it, the session asks
the user to authorize rejecting this Plan (`plan reject`) with no code change.

## Context

Review and resolve correctness wrap-up deferral, filed under standing landing
confirmation, of adversarial-review finding ADV007 (reviewed at
`b956670a369a2a3f9cc40fc81af7460ea5a6a691`; source model and arithmetic, no
runtime capture). At the Review and resolve correctness user escalation the
user chose to land the verified beach-wave core and file the remaining border
work as follow-up Plans. This Plan carries the broader cause: vertical (Z)
water displacement at the visible-area border ring, from every wave band.

Observed failure (source model): 2160x2160 framebuffer, camera framing 80,
field of view 25 degrees, tilt 45 degrees, look-at Y=19.89836 m, look-at
height Z=10 m, beach waves on with pinned phases, 4 m wavelengths, amplitude
0.375 m, zero jitter, steepness, and crest sharpness, full crop weight and
framing fade, composite depth 4 m at the ring, shore at Y=63.77251 m, Low and
Medium bands off. The snapped north ring sits at Y=67.82251 m against the
Z=0 viewport-top limit of Y=67.82151 m (margin 0.001 m). The beach profile
puts the ring at Z of about -0.058 m, which projects at least 1.7 px below
the viewport top, so a strip of the viewport top shows no water. Rows inside
the ring project farther inside.

Root cause (confirmed by source inspection):

- The visible-area padding `PadArea` in
  `CameraBase::CalculateMatricesAndVisibleArea`
  (`Engine/Source/Graphics/CameraBase.cpp:758-770`) widens the area only when
  the framebuffer width exceeds its height (`gVisibleAreaExtraTop`,
  `gVisibleAreaExtraBottom`). For a square or portrait framebuffer the raw
  footprint, computed for an undisplaced surface, is the render area.
- Snapping (`CameraBase.cpp:832-836`) places the north edge at
  `RoundDown(y + quad, quad)`, so its margin over the raw edge lies anywhere in
  `[0, quad)` depending on the look-at position modulo the quad size. Baseline
  `14afeb3af` snaps the same way (`RoundDown` at its `CameraBase.cpp:823-824`),
  so a near-zero margin was already reachable there. The session's bucket-max
  latch (`CameraBase.cpp:816-830`) changes the quad size, and therefore which
  poses get a near-zero margin (at the pose above the baseline north ring sits
  at Y=67.91771 m, margin about 0.096 m, versus 0.001 m now), but not that
  bound. The latch is not the cause.
- Every band adds Z at the ring with no border handling:
  `EvaluateBeachDisplacement` returns `fVertical`
  (`Engine/Data/Shaders/Water/WaterDisplacement.comp:130-131`); its border cap
  (`:120-129`, `f2WaterBeachBorderSlidePerUv`) scales only the horizontal slide.
  The Low Gerstner loop adds `fVisualAmplitude * fSin` (`:265`) and the Medium
  FFT adds `fMediumScale * f3FftDisplacement` (`:337`) with no border term,
  so they open the same gap. Low and Medium Z predate this session (baseline
  `14afeb3af`), as does the beach `fVertical`.
- `Engine/Data/Shaders/Water/Water.vert:72` writes the displaced Z into the
  vertex position and `:92` projects it. In a tilted view a lowered ring vertex
  projects lower on screen, pulling the north ring inside the viewport; the
  same Z shift can move the other three rings inward, which the source model
  did not evaluate.

## Unresolved decisions

Which fix shape closes the vertical-displacement gap for every band? Options:

- **A. Fade Z toward the border ring (author's recommendation).** In
  `WaterDisplacement.comp` `main`, after all bands are summed and before the
  `imageStore` of `f3Displacement` (`:346`), cap `|f3Displacement.z|` at a
  positive slope times the world distance to the nearest visible-area edge, as
  the beach horizontal cap does from `f2Texcoord` and the visible-area size.
  The ring then stays at Z=0, so vertical displacement cannot open the gap in
  any aspect ratio or at any amplitude. Horizontal Low Gerstner and Medium FFT
  displacement (`:266`, `:338`) still moves the ring and, with a near-zero snap
  margin, can still pull an edge inside the viewport (about 0.15 m southward
  at the Context pose in a strong-Low-wave source model); that motion is out
  of scope, so Option A closes only the vertical cause. Cost: a flattened
  strip next to each edge; in
  landscape it lies mostly in the padding, in square and portrait views it is
  on screen. The low-wave normal and Jacobian stay those of the uncapped
  field inside that strip. Rationale: it matches the user's earlier choice of
  a border cap over camera padding for the beach horizontal slide.
- **B. Reserve a vertical-displacement margin.** Apply `PadArea` in every
  aspect ratio, or add a margin sized to the largest projected Z of all bands.
  Cost: larger render area and coarser mesh per meter in square and portrait
  views; the Medium FFT has no tight Z bound, so a fixed margin can still fall
  short at large amplitudes or close framing, the same limit landscape padding
  already has.

## Design

The claiming session first runs `## User reproduction check`. Only after the
user confirms the gap does it present `## Unresolved decisions`, then
implement only the chosen option inside the regions `## In scope` lists for
it. A fix that needs a region outside that list is surfaced for re-planning
instead of widening scope.

## Critical files

- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Data/Shaders/Water/Water.vert`
- `Engine/Source/Graphics/CameraBase.cpp`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`

## In scope

No edit is predetermined before the user answers `## Unresolved decisions`.
The chosen option authorizes only its own regions:

- Option A: `WaterDisplacement.comp` `main` between the Medium band sum and the
  displacement `imageStore`; when the cap needs a new uniform, one
  `GlobalLayout` member in `ShaderGlobalLayout.h` and its fill in
  `WaterUniforms.cpp` beside `f2WaterBeachBorderSlidePerUv`.
- Option B: `CameraBase::CalculateMatricesAndVisibleArea`'s `PadArea` and the
  latch sizing that calls it (`CameraBase.cpp:758-830`).
- Either option: the `AGENTS.md` and comment text that describes the changed
  region.

## Out of scope

- The beach horizontal border cap (`WaterDisplacement.comp:120-129`) and the
  uncapped Q/k beach slide, both user decisions; the beach tuning in
  `Engine/Source/Ui/WaterWrappersBase.h`.
- Horizontal Low Gerstner and Medium FFT displacement at the border.
- Visible-area snapping, the zoom-bucket latch key, and level-of-detail
  selection, except as Option B lists.
- Beach breaker foam alignment and beach normal-stencil reads, which other
  Plans own.

## Acceptance criteria

- At the Context pose, with Water Low Choppiness, Water Medium Choppiness, and
  Water Medium Asymmetry Skew at 0 so only vertical displacement moves the
  ring, and with beach waves alone and then with Low and Medium on, water
  covers the viewport top edge in every frame; verify by the route in
  `.agents/references/visual-verification.md`. The supplied evidence records
  no harness command sequence for this pose; it came from a source model.
- The south, east, and west viewport edges also stay covered at that pose and
  those settings.
- A landscape view at default tuning shows no new visible change at the
  viewport edges.

## Notes

- Change Workflow tier, classified once the user chooses the option: Option A
  with a new `GlobalLayout` member is Tier 3, trigger: a CPU/GPU data layout
  change in the dual-language `ShaderGlobalLayout.h`
  (`.agents/references/risk-tiers.md` `### Risk tiers`). Option A without a
  new member, and Option B, are Tier 2, trigger: scoped client water-rendering
  behavior in one subsystem. Client-only visuals: no simulation, CRC, replay,
  wire, serialization, `.pack`, or `kiVersion` exposure.
