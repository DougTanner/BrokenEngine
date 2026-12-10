<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T17:16:25.845Z","dependsOn":[],"tier":3} -->
# Make beach waves follow the low-wave camera fade and give beach surf foam its own fade

## Context

- User request (the authoring agent's record of it): "Beach-wave fade height
  should follow Low waves fade (followup plan), their foam should have a
  seperate fade height slider". Read as two parts: (1) the beach-wave framing
  fade uses the same camera-height fade as the low-frequency Gerstner ("Low")
  waves instead of its own; (2) beach surf foam gets its own fade-height
  control, so surf foam generation fades by its own setting rather than
  following the beach-wave visual fade.
- Origin: the change that removed the camera-height retained-foam split and the
  foam generation fade (foam now generates the same at every camera height)
  kept the existing beach coupling and left this as a user-directed follow-up.
- Current beach fade (`PopulateWaves`,
  `Engine/Source/Graphics/Render/WaterMainUniforms.cpp:164-170`):
  `fBeachFramingFade` is a linear fade from `gWaterBeachAmplitudeFadeStart` to
  `gWaterBeachAmplitudeFadeEnd` (`Engine/Source/Ui/WaterWrappersBase.h:179-180`,
  defaults 101.49254 and 2400). `bBeachActive` also requires beach waves enabled
  (`gWaterDisableBeachWaves`), a positive wave amplitude or swash run-up, and
  more than two quads at the longest beach wavelength; the result publishes as
  `MainLayout.fWaterBeachAmplitudeScale`.
- Current low fade (same function, `:171-173`): `fLowAmplitudeScale` is the
  same linear formula over `gWaterLowAmplitudeFadeStart` /
  `gWaterLowAmplitudeFadeEnd` (`WaterWrappersBase.h:101-103`, defaults 100 and
  800). `PopulateGerstnerBand` publishes it as `fWaterLowAmplitudeScale`, zeroed
  further by `gWaterDisableLowWaves`, zero slope, or full Nyquist attenuation.
- Surf foam coupling: `EvaluateBeachDisplacement`
  (`Engine/Data/Shaders/Water/WaterDisplacement.comp`) multiplies every
  component weight by `mainLayout.fWaterBeachAmplitudeScale` (`f4SwashWeight`,
  `:117`), returns a zero crest when all those weights are zero (`:118-121`),
  and derives the surf crest `fSurfCrest` from those faded weights (`:156`).
  `main` evaluates the beach only under
  `bBeachActive = iWaterBeachEnabled != 0 && fWaterBeachAmplitudeScale > 0`
  (`:199-200`), and turns the crest into foam compression as
  `fWaterBeachSurfFoamEmission * fSurfZone * fSurfCrest` (`:329-340`). So surf
  foam generation scales linearly with the beach-wave framing fade and stops
  wherever that fade is zero. `Engine/Data/Shaders/Water/AGENTS.md`
  `## Retained Foam` records this ("pre-swash Nyquist- and framing-weighted
  positive beach crest `fSurfCrest`").
- `fSurfCrest` is linear in the amplitude scale: the scale is one non-negative
  scalar factor of every component weight, and the crest profile `f4Profile`
  does not read it, so `max(dot(w * s, p), 0) == s * max(dot(w, p), 0)` for
  `s >= 0`.
- Other readers of `fWaterBeachAmplitudeScale`, all visual or swash:
  `Water.vert:47-48` (displacement fetch gate and swash gate),
  `Engine/Data/Shaders/Water/WaterFoam.comp:77-86` (swash-band foam decay gate
  and weight), and the beach normal stencil and swash in
  `WaterDisplacement.comp`.
- `gWaterBeachSurfFoamEmission` (`WaterWrappersBase.h:182`) publishes unchanged
  to `GlobalLayout.water.fWaterBeachSurfFoamEmission`
  (`Engine/Source/Graphics/Render/WaterUniforms.cpp:483`,
  `Engine/Data/Shaders/ShaderWaterLayout.h:146`, no field comment).
  `PopulateWaterFoam` (`WaterFoamUniforms.cpp:172`) reads the wrapper to mark
  that history may hold beach foam; that read stays conservative under this
  change.
- Tweaks Beach sub-tab (`Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp:203-244`):
  the two beach fade sliders sit at the end of "Shore Waves" (`:230-231`);
  "Surf Foam" holds `Water Beach Breaker Offshore End` and
  `Water Beach Surf Foam Emission` (`:233-235`). The Low sub-tab's
  "Camera Fade" group holds the low fade sliders (`:130-132`).
- Persistence: no beach or water wrapper value is saved
  (`Engine/Source/Ui/TweaksSettings.cpp` holds Tweaks visibility and layout
  only). `git grep` finds no reference to the beach fade wrappers outside the
  files above.

## Design

1. Beach-wave framing fade: in `PopulateWaves`, the beach visual fade is the
   low-wave camera-height fade value (`fLowAmplitudeScale`, before
   `PopulateGerstnerBand`'s disable, slope, and Nyquist zeroing). Delete
   `gWaterBeachAmplitudeFadeStart` / `gWaterBeachAmplitudeFadeEnd`, their
   Tweaks sliders, and the `fBeachFadeStart` / `fBeachFadeEnd` /
   `fBeachFramingFade` locals. `bBeachActive`'s other conditions and the
   `fWaterBeachAmplitudeScale` publication are unchanged. Recommendation: use
   the fade value rather than the published `fWaterLowAmplitudeScale`, because
   the user asked for the same fade height, not for disabling low waves or zero
   low slope to remove beach waves.
2. Surf foam fade: add a camera-height fade for beach surf foam generation
   (shape and name per UD-1), declared after `gWaterBeachSurfFoamEmission` and
   drawn under the "Surf Foam" separator in declaration order, labels matching
   the wrapper words (`Engine/Source/Ui/AGENTS.md` `## Wrapper Contracts`).
   Recommendation: defaults and ranges equal to the deleted beach fade wrappers
   (start 101.49254 in `[0, 300]`, end 2400 in `[0, 2400]`), so surf foam
   generation at every framing equals today's.
3. Decouple the surf crest from the visual scale in `WaterDisplacement.comp`:
   compute the beach component weights without `fWaterBeachAmplitudeScale`,
   apply that scale only to the visual terms (slide, vertical displacement,
   swash run-up crest), and apply the surf foam fade only to the foam
   compression. Run the center beach evaluation when either the visual scale is
   positive or surf foam is active (foam computed, positive faded surf emission,
   positive `fWaterBeachWaveAmplitude`); the normal stencil, swash, and dry-land
   neutral-J early-out keep keying on the visual scale. Where the surf foam fade
   is published is UD-2. Recommendation: the executing session structures the
   shader edit; this item states the required outputs, not the code shape.
4. Docs and comments that would otherwise be false: the `## Retained Foam`
   first bullet of `Engine/Data/Shaders/Water/AGENTS.md` (surf crest weighted by
   the surf foam fade, not the beach-wave framing fade), the
   `WaterMainUniforms.cpp:152` "each band's AmplitudeFadeStart and
   AmplitudeFadeEnd settings" comment (beach shares the low fade), and the
   comment on whichever layout field UD-2 makes carry the fade
   (`Engine/Data/Shaders/AGENTS.md` `## Shared Contract`: shared layout field
   comments own what was merged CPU-side). Rewrite, do not append; rewrap only
   the edited paragraph at about 80 columns.

## Unresolved decisions

- UD-1 Surf foam fade control shape and names. (a) Start/end pair
  `gWaterBeachSurfFoamFadeStart` / `gWaterBeachSurfFoamFadeEnd` ("Water Beach
  Surf Foam Fade Start/End"), the same linear convention as the low, medium,
  and deleted beach amplitude fades. (b) One height
  `gWaterBeachSurfFoamFadeHeight` above which surf foam stops, as a hard step
  or with a fixed built-in ramp width. Recommend (a): it matches every existing
  camera-height fade in `WaterWrappersBase.h`, and with today's beach fade
  defaults it reproduces current surf foam exactly; (b) either pops foam on and
  off at one framing or hard-codes a width the user cannot tune. The user's
  words "a seperate fade height slider" fit either; confirm with the user.
- UD-2 Where the surf foam fade reaches the shader. (a) Fold it into
  `GlobalLayout.water.fWaterBeachSurfFoamEmission` in `WaterUniforms.cpp:483`
  (emission times fade, from `engine::gpCamera->RenderFraming()`), adding a
  field comment; no layout change. (b) New `MainLayout` float beside
  `fWaterBeachAmplitudeScale`, published in `PopulateWaves` and zeroed on every
  path that zeroes the beach scale (`PopulateWaves` Low-quality branch,
  `ClearWaterMain`). Recommend (a): the shader already multiplies by that
  field only for surf foam, so folding removes a layout change and keeps the
  surf-emission gate at `WaterDisplacement.comp:334` correct with no new read;
  verify at preparation that Global publication reads the same frame's
  `RenderFraming()` as `PopulateWaves`.
- UD-3 Swash-band foam decay (`WaterFoam.comp:77-86`) stays gated on and
  weighted by `fWaterBeachAmplitudeScale`, so it follows the low fade with the
  visible swash sheet. (a) Keep. (b) Weight it by the surf foam fade. Recommend
  (a): the decay belongs to the swash sheet, a visual beach term, and the user
  asked for a separate fade only for surf foam generation.

## Critical files

- `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp` (UD-2 (a))
- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Data/Shaders/ShaderWaterLayout.h` (UD-2 (a) field comment) or
  `Engine/Data/Shaders/ShaderMainLayout.h` (UD-2 (b))
- `Engine/Source/Ui/WaterWrappersBase.h`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp`
- `Engine/Data/Shaders/Water/AGENTS.md`

## In scope

1. `WaterMainUniforms.cpp` `PopulateWaves`: beach visual fade from the low fade
   value (Design 1), deletion of the beach fade locals, the `:152` comment, and
   under UD-2 (b) the new field's publication and zeroing in `PopulateWaves`
   and `ClearWaterMain`.
2. `WaterWrappersBase.h` Beach block: delete `gWaterBeachAmplitudeFadeStart` /
   `End`; add the surf foam fade wrapper(s) per UD-1 after
   `gWaterBeachSurfFoamEmission`.
3. `TweaksScreenWater.cpp` Beach sub-tab (index 4 unchanged): delete the two
   beach fade sliders; add the surf foam fade slider(s) under "Surf Foam" after
   `Water Beach Surf Foam Emission`.
4. `WaterDisplacement.comp` `EvaluateBeachDisplacement` and the `main` beach
   gate and surf foam compression region: Design 3.
5. UD-2's publication site: `WaterUniforms.cpp` `fWaterBeachSurfFoamEmission`
   and its `ShaderWaterLayout.h` field comment (a), or the new `MainLayout`
   field (b).
6. `WaterFoam.comp` swash decay gate only if UD-3 resolves to (b).
7. Docs per Design 4 (`Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam`;
   `Engine/Source/Graphics/Render/AGENTS.md` only if a statement there becomes
   false).
8. Builds through `/compile`: BrokenEngineSandbox Debug Client and Server in
   Local data mode (shader edits are DataPacker inputs,
   `.agents/skills/compile/references/runtime-data-mode.md`) and ModelViewer
   Debug (it compiles `WaterMainUniforms.cpp`, `WaterUniforms.cpp`, and
   `TweaksScreenWater.cpp`), plus every `recommendedTargets` row.

## Out of scope

- Low and medium wave fades themselves: `gWaterLowAmplitudeFadeStart` /
  `End` and `gWaterMediumAmplitudeFadeStart` / `End` keep their defaults,
  ranges, and Low/Medium sub-tab placement.
- Beach wave shape, shoaling, Nyquist filtering, slide, normal stencil, swash
  sheet, and the `Water.vert` gates, beyond the scale they read.
- Open-ocean retained foam (low-wave Jacobian, emission, thresholds, decay,
  presentation) and the world-space foam tile grid
  (`Documents/Plans/Engine/WaterFoamWorldTileGrid.md`).
- `PopulateWaterFoam`'s `sbHistoryMayContainBeachFoam` tracking.
- Retuning any default other than the new surf foam fade.
- Settings and Tweaks file formats; Tweaks section keys and sub-tab indices.

## Risk tier

Tier 3. Trigger: spans independently owned subsystems with their own
contracts — Render populators (`Engine/Source/Graphics/Render/AGENTS.md`),
the Water shader family (`Engine/Data/Shaders/Water/AGENTS.md`), and Ui
wrappers and Tweaks (`Engine/Source/Ui/AGENTS.md`,
`Engine/Source/Ui/Screens/TweaksScreen/AGENTS.md`) — and changes the meaning of
a CPU/GPU shared layout field (UD-2 (a)) or adds one (UD-2 (b)). Absent:
determinism/CRC (render is client-only and outside the CRC,
`Engine/Source/Graphics/Render/AGENTS.md`), wire, save, replay, and settings
formats (no wrapper value is persisted), threading, and trust boundaries.

## Acceptance criteria

- AC-1 (visual, human sign-off per `.agents/references/visual-verification.md`):
  BrokenEngineSandbox Debug client and server launched by the user, Water
  quality above Low, Water Foam on, Tweaks at defaults, a beach in view;
  wheel-zoom from framing 80 to 800 and back. Expected: beach waves fade out
  together with the low waves (both gone at the Low fade end); beach surf foam
  keeps forming along the shore after the beach waves have faded, thinning by
  the new surf foam fade; moving the new slider(s) changes surf foam without
  changing beach waves, and moving `Water Low Amplitude Fade Start/End` changes
  beach waves without changing surf foam. No harness setup reproduces this;
  visual criteria take user sign-off.
- AC-2 (static read): `PopulateWaves` derives the beach visual scale from the
  same low fade value that feeds `PopulateGerstnerBand`, and `git grep -n
  BeachAmplitudeFade -- Engine Projects .agents` finds nothing.
- AC-3 (static read, unchanged surf foam): for any framing and wrapper values,
  with the surf foam fade at the recommended defaults (or set equal to the
  deleted beach fade values), the surf foam compression in
  `WaterDisplacement.comp` equals the pre-change value
  `fWaterBeachSurfFoamEmission * fSurfZone * fSurfCrest` for every water texel
  where the pre-change beach evaluation ran, by the crest linearity in
  `## Context`; and with the visual beach scale zero, displacement, normals,
  swash, and dry-land neutral J equal the pre-change zero-scale output.
- AC-4 (static read, Tweaks): the Beach sub-tab has no beach amplitude fade
  sliders, the new fade slider(s) follow `Water Beach Surf Foam Emission` under
  "Surf Foam", labels match wrapper words, and wrapper declaration order matches
  slider order.
- AC-5 (compilation): every In scope item 8 build succeeds with zero errors,
  the game build in Local data mode with the shader export run.

## Notes

- Assumes the change removing the camera-height retained-foam split and the
  foam generation fade has landed. If `gWaterFoamGenerationFadeStart`,
  `ComputeWaterFoamEmissionRate`, or `fWaterFoamAltitudeBlend` still exists
  when this Plan is claimed, report it at preparation instead of folding that
  removal in.
- `Documents/Plans/Engine/WaterFoamWorldTileGrid.md` decisions 4 and 5 may move
  beach surf compression out of `WaterDisplacement.comp` into the foam pass. If
  that Plan lands first, apply Design 3 at the surf compression's new site; the
  required outputs are unchanged.
- Line citations are at commit 920b0a592; re-locate by symbol if they drift.
