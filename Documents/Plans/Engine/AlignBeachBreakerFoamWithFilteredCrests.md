<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T03:27:18.901Z","dependsOn":[],"tier":2} -->
# Align Beach Breaker Foam With the Nyquist-Filtered Beach Crests

## Context

Review and resolve correctness wrap-up deferral of adversarial-review finding
ADV006 (Critical, source-derived, no runtime capture): breaker foam can mark a
rendered trough of the multi-wave Gerstner beach waves. The finding was
reviewed at source revision `a5be41ce3dafdf655c3d59fe9c691af5977366a4`. Under
standing landing confirmation the user chose to land the multi-wave beach core
and file this remainder as a follow-up Plan. The originating change's
acceptance criterion V1 item (1) checks isolated breaker foam on crests through
a beat at framing 80.

Root cause (confirmed by source inspection and a numeric reach model of the
shader formulas):

- `BeachCrestSignal` (`Engine/Data/Shaders/Water/WaterBeach.h:85-88`) returns
  the raw four-component sum `dot(kf4BeachAmplitudeWeights, sin(f4Phase))`.
  `BeachBreakerFoamCoverage` (`WaterBeach.h:92-108`) thresholds it with
  `smoothstep(0.30, 0.92, ...)` at `WaterBeach.h:105`, and `Water.frag`'s
  breaker-foam branch (`Engine/Data/Shaders/Water/Water.frag:229-240`) calls it
  at the undisplaced position `f2WorldInitialPosition`.
- The rendered beach profile in `EvaluateBeachDisplacement`
  (`Engine/Data/Shaders/Water/WaterDisplacement.comp:50`) weights each
  component by its own mesh Nyquist factor `f4NyquistWeight`
  (`WaterDisplacement.comp:96-102`, from `MainLayout.fWaterActiveQuadWavenumber`,
  `GlobalLayout.fWaterBeachJitterMaxWavenumber`, `shoal.fWavenumber`, and
  `max(|grad s|, 1)`), and its crest-sharpening harmonic by
  `f4HarmonicNyquistWeight` (`:100`, `:117-118`). When the shorter components
  are filtered and the longer ones are not, the raw crest sum can be above the
  foam threshold where the filtered profile is below rest.
- Surf foam emission (`WaterDisplacement.comp:318`, `fBeachFoamCompress`) reads
  the same raw `BeachCrestSignal` with no threshold (`max(crest, 0)`), so it
  has the same mismatch. Emitted surf coverage is retained and decays in place
  (`WaterFoam.comp:98-104`) while the crests move on.

Reviewer's worked case: 3840x1080, perspective framing 550, High water
quality, both beach wavelengths 2 m, Phase Jitter 0, Wave Speed 4 rad/s, a
straight shore 2.92 m from a mesh vertex, 117.425 s after phase reset: crest
signal +0.483 (foam on) while the filtered profile at that vertex is -0.091 and
lower than both adjacent vertices. Limiting quad size 1.058-1.060 m.

Reach (numeric model of the latched quad size and the shader formulas at the
user-tuned defaults, 200k samples; share of breaker foam drawn over a beach
profile below rest):

- 1920x1080: 0.0% at framing 80-250, 0.6% at 300, 3.3% at 350, 7.5% at 400,
  6.8% at 450. Beach displacement turns off at about framing 480; from there
  all breaker foam sits on flat (undisplaced) beach water.
- 3440x1440: up to 7.5% at framing 350; displacement off from 450.
- 3840x1080: 2.2% at framing 200, 7.9% at 250; displacement off from 300.
- Visibility is low: beach amplitude is the `gWaterBeachWaveAmplitude` default
  times the framing fade, and Medium FFT waves render to the shore, which
  likely hides it further (not measured).

Origin: the filtering mismatch was introduced by the multi-wave foam design
as planned: foam reads the unfiltered crest sum, and per-component Nyquist
filtering applies to displacement only. Baseline `14afeb3af` displaced one
sinusoid with no per-component Nyquist filtering, so this mismatch did not
exist there; with Amplitude Fade End 291 then, all breaker foam sat on flat
beach water from framing 291 up. Baseline breaker foam was evaluated at the
displaced position (baseline `Water.frag:235`), while the current branch
evaluates it at the undisplaced position (`Water.frag:238`); where baseline
foam sat against the baseline crests was not measured. The breaker foam
position choice (computed at the undisplaced position, like the other foam)
is a prior user decision and stays.

Where no component is filtered, breaker foam cannot sit over a trough of the
analytic profile: with Crest Sharpness `c <= 1` the harmonic term is at most
`0.25` times the summed amplitude, so the analytic profile is at least
`crest - 0.25`, which is above `0.05` wherever breaker foam starts
(`crest > 0.30`). This bound uses the breaker threshold; surf emission has no
threshold, so it does not cover surf foam.

## Unresolved decisions

The fix changes how foam looks, so the claiming session's preparation puts
these three choices to the user. Decisions 2 and 3 apply only to answer B or C
of decision 1.

1. Breaker foam behaviour.
   - A. Keep raw crests. No shader change; the mismatch (about 8% of breaker
     foam at its peak in the sampled default-tuning model above, in a narrow
     framing band, at low amplitude) is accepted and the Plan completes with an
     empty realized change.
   - B. Follow the displacement. Weight each component's `sin` by the same
     per-component Nyquist weight the displacement uses and renormalise the
     thresholded signal by the summed weighted amplitudes, so the `0.30`
     threshold keeps its meaning. Breaker foam disappears wherever local beach
     displacement is inactive (`## Design`), including where every component
     is filtered and where `MainLayout.fWaterBeachAmplitudeScale == 0`, which
     at 1920x1080 is framing above about 480; the user-tuned foam strengths
     may need retuning.
   - C. Hybrid. As B wherever local beach displacement is active, and the raw
     crest where it is inactive, so far-framing foam keeps today's look (foam
     on flat water). Risk: a visible seam or pop where the last component
     filters out, judged in the visual check.

   Recommendation: C, because it removes the only defect (foam over a rendered
   trough) while keeping the far-framing look the user tuned; B if the visual
   check shows a seam.
2. Gradient scale for the fragment-stage weights. The displacement scales
   `k_eff` by `max(|grad s|, 1)` from four shore-distance taps
   (`WaterDisplacement.comp:76-82`, `:96`).
   - Exact: take the same four taps around the fragment's elevation UV, so the
     weights match the displacement's at that point. Cost: four extra
     elevation reads per near-shore pixel.
   - Scale 1: no extra taps, but where the gradient exceeds 1 a component the
     displacement filtered keeps its full weight. With the worked case's
     phases, a 0.5295 m quad and a true gradient of 2 give a crest of +0.479
     with scale 1 and a displacement profile of -0.091 with the actual weights,
     so foam stays over that trough.

   Recommendation: Exact, the only choice that meets the breaker acceptance
   criterion below everywhere.
3. Surf emission (`fBeachFoamCompress`). Its weights can be computed locally in
   `WaterDisplacement.comp` `main`.
   - S1. Same renormalised weights, keeping `max(crest, 0)`, and no new
     emission where local beach displacement is inactive: new emission still
     starts where the analytic profile is below rest while the renormalised
     crest is at most the harmonic margin `0.25 * fWaterBeachCrestSharpness`.
   - S2. Same renormalised weights, emitting only where local beach
     displacement is active and the renormalised crest is above that harmonic
     margin (`max(crest - 0.25 * fWaterBeachCrestSharpness, 0)`), so new
     emission starts only where the analytic profile is above rest. Emission
     can rise as well as fall: with the worked case's settings 313 s after
     phase reset and a 1.059 m quad, the raw crest is 0.012 and the
     renormalised crest 0.879, so at Crest Sharpness 1 the emission factor
     rises from 0.012 to 0.629. `gWaterBeachSurfFoamEmission` may need
     retuning.
   - S3. Leave surf emission on the raw crest.

   Recommendation: S2, the only choice under which new surf emission never
   starts over a trough of the analytic profile. Retained coverage decays in
   place as the crests move under every choice.

## Design

Settled parts for answer B or C:

- Local beach displacement is active at a point when
  `EvaluateBeachDisplacement` would weight it with nonzero amplitude:
  `HasBeachTapSupport` passes, `MainLayout.fWaterBeachAmplitudeScale > 0`, the
  common factors (set envelope, envelope, gradient weight, crop weight) are
  all positive, and `dot(kf4BeachAmplitudeWeights, f4NyquistWeight) > 0`.
  Nyquist weights alone do not decide it: offshore of Offshore Fade End with
  Reef Boost 0 (`WaterDisplacement.comp:34-41`), or at zero Beach Wave
  Amplitude, displacement is zero while surf emission stays eligible
  (`:311-318`) and the Nyquist weights can stay positive. Where it is
  inactive, the renormalised crest is undefined and the decisions above say
  what each answer does instead.
- Compute the weights in `Water.frag`'s breaker-foam branch, passing them into
  `BeachBreakerFoamCoverage` or a weighted `BeachCrestSignal` overload; they
  cannot be folded on the CPU because `k(s)` varies per pixel. `Water.frag`
  already declares `MainLayout` and `GlobalLayout`, so no layout or binding
  change is needed. Where local beach displacement is active, the factors
  common to every component (set envelope, envelope, gradient weight, crop
  weight, amplitude scale) are positive and cancel in the renormalisation, so
  only `kf4BeachAmplitudeWeights` times `f4NyquistWeight` enters it.
- Where local beach displacement is active and Crest Sharpness `c <= 1`, each
  harmonic Nyquist weight is at most its component's Nyquist weight, so the
  analytic profile is at least `(crest - 0.25 * c)` times the positive active
  amplitude sum; at the breaker threshold that is above rest wherever breaker
  foam starts.
- Update `Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam` and the
  `ShaderMainLayout.h` comment on `fWaterActiveQuadWavenumber` (today naming
  only `WaterDisplacement.comp`) to match the chosen behaviour.

Tier 2 (Change Workflow): trigger is scoped behavior in one subsystem (client
water shading). No determinism/CRC, serialization, `.pack`, `kiVersion`,
replay, wire, threading, or allocation exposure; shader-only, client-only.

## Critical files

- `Engine/Data/Shaders/Water/WaterBeach.h` — `BeachCrestSignal`,
  `BeachBreakerFoamCoverage`.
- `Engine/Data/Shaders/Water/Water.frag` — breaker-foam branch in `main`.
- `Engine/Data/Shaders/Water/WaterDisplacement.comp` — surf emission
  (`fBeachFoamCompress`) in `main`; `EvaluateBeachDisplacement` weights as the
  reference.
- `Engine/Data/Shaders/Water/AGENTS.md` — `## Retained Foam`.
- `Engine/Data/Shaders/ShaderMainLayout.h` — `fWaterActiveQuadWavenumber`
  comment.

## In scope

- Before the user answers: resolving the three `## Unresolved decisions` with
  the user; no edit is predetermined. Answer A completes with an empty
  realized change.
- After answer B or C, the proposed scope: the crest signal used by
  `BeachBreakerFoamCoverage` and `Water.frag`'s breaker-foam branch (with the
  shore-distance taps if decision 2 is Exact), the surf-emission crest read in
  `WaterDisplacement.comp` `main` (unless decision 3 is S3), any shared weight
  helper in `WaterBeach.h` the two sites need, and the two documentation
  updates in `## Design`.

## Out of scope

- The beach displacement profile, its Nyquist weights, amplitude scale, and
  framing fades (`EvaluateBeachDisplacement`, `WaterUniforms.cpp`).
- Where breaker foam is evaluated (stays at the undisplaced position).
- Retained-foam Jacobian emission from raw open-ocean amplitudes.
- Surf coverage already emitted and retained (`WaterFoam.comp`).
- Crest Sharpness above 1 (extra crest and trough per period), and user tuning
  defaults in `Engine/Source/Ui/WaterWrappersBase.h` unless the user retunes
  them.

## Acceptance criteria

- Answer A: the user's choice is recorded in the completion; no diff.
- Breaker foam, answer B or C: from the diff, wherever breaker foam is nonzero
  and local beach displacement is active (`## Design`), the thresholded signal
  is the crest renormalised by the per-component Nyquist weights
  `EvaluateBeachDisplacement` computes at the same point, so with Crest
  Sharpness `<= 1` the analytic beach profile at that point is above rest.
  With decision 2 answered Scale 1 this holds only where `|grad s| <= 1`. The
  rasterized surface interpolates heights fetched at mesh vertices
  (`Water.vert:65-72`), so between vertices only the visual check covers it.
- Surf emission, answer B or C: with S2, from the diff, new surf emission is
  nonzero only where local beach displacement is active and the renormalised
  crest exceeds the harmonic margin, so the analytic profile at the emitting
  point is above rest; with S1, emission reads the renormalised crest where
  local beach displacement is active and is zero elsewhere; with S3, the diff
  leaves it unchanged.
- Visual check per `.agents/references/visual-verification.md`: at 1920x1080
  framings 300-450 and 3840x1080 framings 200-250, default tuning, breaker foam
  stays on crests; for C, no seam where beach displacement fades out; and the
  originating criterion still holds: isolated breaker foam on crests through a
  beat at framing 80. The supplied evidence records no harness setup
  reproducing the trough case; the reviewer's worked case above gives its
  slider values.

## Notes

- The `c <= 1` bounds above do not cover Crest Sharpness above 1 (up to the
  `gWaterBeachCrestSharpness` maximum), where the harmonic term can reach
  `0.25 * c` times the amplitude sum; that margin is not part of this finding.
