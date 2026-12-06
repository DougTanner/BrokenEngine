<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T20:30:13.012Z","dependsOn":[],"tier":2} -->
# Sign Off Beach Surf Foam and Shore-Area Gating

## Context

Standing-landing follow-up. The change that removed beach breaker foam landed
without its visual sign-off because the user chose to land it and save the
remaining work for follow-up Plans. That change, reviewed against baseline
`d2d7902ff`, left this state in the tree:

- Breaker foam is gone. Beach foam exists only as retained foam, and new surf
  foam is emitted from the rendered centre beach vertical in
  `Engine/Data/Shaders/Water/WaterDisplacement.comp` `main`
  (`fBeachFoamCompress`), so at each mesh vertex new surf emission is nonzero
  only where the rendered beach profile is above rest.
- `BeachShoreAreaWeight` (`Engine/Data/Shaders/Water/WaterBeach.h:89-94`) is
  `BeachOffshoreFade` of the composite elevation's crop shore distance times
  its crop weight, so it is zero in open ocean. As the user directed, it limits
  two effects to the beach shore area:
  - the low-wave depth break: `fLowWeight` (`WaterDisplacement.comp:164-165`)
    is `mix(1, ComputeBreakWeight(...), BeachShoreAreaWeight(...))`, where
    baseline applied `ComputeBreakWeight` everywhere;
  - the skybox-lobe beach reductions: `ComposeWaterSpecular`
    (`Engine/Data/Shaders/Water/WaterSpecular.h:51`) multiplies its
    `fBeachBlend` by the shore-area weight `Water.frag:182` passes in, where
    baseline used the depth term alone.
- The user retuned 18 defaults live in `Engine/Source/Ui/WaterWrappersBase.h`
  (water break depths and blend curve, skybox-lobe beach reductions, and most
  `gWaterBeach*` wrappers, among them `gWaterBeachSurfFoamEmission`,
  `gWaterBeachSteepness`, `gWaterBeachCrestSharpness`,
  `gWaterBeachWaveAmplitude`, `gWaterBeachPhaseJitter`, and
  `gWaterBeachOffshoreFadeEnd`).

Three items remain open:

1. Visual sign-off never happened. Preparation predicted little or no new surf
   foam at 1920x1080 framing 450 under the earlier default Phase Jitter,
   because the jitter term in each beach component's effective wavenumber holds
   its Nyquist weight near zero there; the retuned defaults may change that.
2. `BeachShoreAreaWeight` gates the break weight and the lobe reductions
   whether or not beach waves are enabled: neither site reads
   `GlobalLayout.iWaterBeachEnabled` (published from `gWaterDisableBeachWaves`
   at `Engine/Source/Graphics/Render/WaterUniforms.cpp:628`), and
   `Engine/Data/Shaders/Water/AGENTS.md` `## Geometry and Shore Contracts`
   documents that. The user has not confirmed this.
3. Possible lighting artifact (observed symptom unconfirmed). The low-wave
   visual tangents (`fA`, `fB`, `fD`, `fG`, `fE` in the low-wave loop,
   `WaterDisplacement.comp:261-269`) differentiate only the wave phase and
   treat `fLowVisualWeight` as constant, though it varies across the shore
   area. Baseline already did this for the depth break weight (commit
   `797a6603e` `WaterDisplacement.comp:263`). A source calculation in review
   (15 seeded low waves travelling parallel to shore, 2 m wavelengths, slope
   0.1, a 1 m shore fade) gave a mesh slope of 0.058 m/m offshore at a crest
   where the shader reports zero. The shore-area fade under the retuned
   `gWaterBeachOffshoreFadeStart`/`gWaterBeachOffshoreFadeEnd` defaults is
   steeper than the baseline depth break, so lighting may be visibly wrong at
   the shore-band edge. No runtime capture exists.

## Unresolved decisions

1. User visual check (standalone; completion requires the user's observed
   result, never a default). Per `.agents/references/visual-verification.md`,
   Medium or High water quality, Graphics > Water Foam on:
   - Isolated pass: in the Tweaks Water section turn on Water Disable Low
     Waves and Water Disable Medium Waves; on the Foam subtab set Water Foam
     Low Spawn Noise Amount, Water Foam High Spawn Noise Amount, and Water
     Foam High Streak Strength to 0; on the Beach subtab set Water Beach Phase
     Jitter to 0; clear retained history by turning Graphics > Water Foam off
     and on. Expected: at framing 80 new beach foam appears on rendered crests
     through a beat and none starts over a rendered trough at a mesh vertex
     (at most one mesh square of soft spread toward a neighbouring trough
     vertex); at 1920x1080 framings 300-450 and 3840x1080 framings 200-250 the
     same holds at that scale.
   - Off case: Graphics > Water Foam off, and Water quality Low, each show no
     beach foam.
   - Default-settings shot with every control restored: trailing decay after
     crests pass and the framing fade are expected; the user judges the look,
     whether surf foam appears at the wider framings, and whether the surf
     foam amount needs retuning (Beach subtab: Water Beach Surf Foam Emission,
     Phase Jitter, Breaker Offshore End, Wave Amplitude, Crest Sharpness,
     Amplitude Fade Start and End).
   - Shore-band edge: at default settings with low waves on, the user looks
     along the outer edge of the beach shore area (Beach subtab Water Beach
     Offshore Fade Start and End) for low-wave lighting that does not follow
     the visible surface (item 3).
2. Shore-area gating when beach waves are disabled (item 2).
   - A. Keep it: the shore area gates the break weight and lobe reductions
     whether or not Water Disable Beach Waves is on. No change.
   - B. With beach waves disabled, treat the whole ocean as outside the shore
     area: low waves at full weight everywhere, no lobe reductions.
   - C. With beach waves disabled, treat the whole ocean as inside it: the
     baseline depth-only break and lobe reductions everywhere.

   Recommendation: A, because it is what the user directed and the documented
   behavior, and it keeps Water Disable Beach Waves an isolation control that
   leaves low-wave and lighting looks unchanged; B or C only if the user wants
   the toggle to restore a different look.
3. Low-wave lighting at the shore-band edge (item 3): fix only if the user sees
   the artifact in decision 1's shore-band check; otherwise no change.

## Design

Run the decision 1 check first, with decision 2 put to the user in the same
message, since a B or C answer changes what the default-settings shot shows;
repeat the affected parts of the check after any change.

Item 3 is an investigation portion: if the user reports the artifact, confirm
the root cause with `/external-diagnose-bug` (whether the omitted spatial
derivative of the low-wave weight explains the observed lighting), then make
the smallest fix inside the low-wave visual tangent accumulation and
`fLowWeight` in `WaterDisplacement.comp` `main`; surface a fix outside that
region for re-planning instead of widening scope. This Plan prescribes no
mechanism for decisions 2 or 3.

A shader edit needs `/compile` with DataPacker export before the visual
re-check. Update `Engine/Data/Shaders/Water/AGENTS.md`
`## Geometry and Shore Contracts` (and the `BeachShoreAreaWeight` comment)
only if decision 2 is B or C.

Tier 2 (Change Workflow): trigger is scoped behavior in one subsystem (client
water shading), shader-only. No determinism/CRC (render is outside the CRC),
serialization, `.pack` layout, `kiVersion`, replay, wire, threading,
allocation, or `GlobalLayout` change is expected; `iWaterBeachEnabled` is an
existing field.

## Critical files

- `Engine/Data/Shaders/Water/WaterBeach.h` — `BeachShoreAreaWeight`.
- `Engine/Data/Shaders/Water/WaterDisplacement.comp` — `main`: `fLowWeight`
  and the low-wave visual tangent accumulation.
- `Engine/Data/Shaders/Water/WaterSpecular.h` — `ComposeWaterSpecular`
  `fBeachBlend`.
- `Engine/Source/Ui/WaterWrappersBase.h` — beach and break defaults (retune
  only at the user's request).
- `Engine/Data/Shaders/Water/AGENTS.md` — `## Geometry and Shore Contracts`.

## In scope

- Before the user answers: running the decision 1 check and putting decision
  2 to the user; no edit is predetermined. All-pass with answer A completes
  with an empty realized change.
- After the answers: for decision 2 B or C, the shore-area weight's use in
  `fLowWeight` and in `ComposeWaterSpecular`'s `fBeachBlend` (or
  `BeachShoreAreaWeight` itself), plus the `AGENTS.md` update; for a confirmed
  item 3 artifact, the low-wave visual tangent accumulation and `fLowWeight`
  in `WaterDisplacement.comp` `main`; default retunes in
  `WaterWrappersBase.h` the user requests during the check.

## Out of scope

- Surf foam emission (`fBeachFoamCompress`), `EvaluateBeachDisplacement`,
  `HasBeachTapSupport`, and retained foam (`WaterFoam.comp`).
- Restoring breaker foam.
- Medium (FFT) and beach-wave normals; the beach finite-difference stencil.
- `GlobalLayout`, `MainLayout`, bindings, and CPU publication in
  `WaterUniforms.cpp`.

## Acceptance criteria

- The user's observed results for each part of decision 1 are recorded in the
  completion, and the user signs off on the final state.
- Decision 2's answer is recorded; for B or C the diff realizes it at both
  sites and the docs match.
- Item 3: either the user reports no shore-band lighting artifact, or, after a
  confirmed root cause and fix, the recorded symptom no longer reproduces in
  the user's re-check.
- The supplied evidence records no `/agent-harness` setup; every check here is
  human visual verification.
