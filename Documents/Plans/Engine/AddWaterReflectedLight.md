<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T00:19:49.202Z","dependsOn":[],"tier":3} -->
# Add an Additive Water Reflected Light

## Context

Deferred capability: an additive water reflected light, a new lighting term
added on top of the existing water lighting that reads the direction-averaged
lighting where the camera's view ray, reflected off the wave surface, meets the
base-height plane.

Baseline behavior (commit `68b5f13d4`):

- `Engine/Data/Shaders/Water/Water.frag` `main` samples the directional (EWNS)
  lighting texture at `ProjectWaterReflection`'s position (`Water.frag:343-348`)
  and the precomputed direction-averaged ambient lighting texture
  (`ReadAmbientLighting`, `ambientLightingSampler`) at `BaseHeightPosition`
  (`Water.frag:350-353`), adding the directional term at `Water.frag:373-383`
  and the ambient term at `Water.frag:385-387`.
- `ProjectWaterReflection`
  (`Engine/Data/Shaders/Water/WaterReflectionProjection.h:13-51`) blends the
  directional sample position from `BaseHeightPosition` toward a reflected
  position by `Lighting Water Reflected Amount` x `Intensity` x Fresnel. The
  reflected position reflects the ray from the stand-in water eye
  `MainLayout.f4WaterEyePosition` (straight above the look-at at any tilt)
  through the undisplaced point about a normal blended toward the low-wave
  normal (`Normal Blend Wave`) and tilt-scaled by `Distortion`.
- `BaseHeightPosition` (`Engine/Data/Shaders/ShaderFunctions.h:56-61`) follows
  the true eye line (`ToEyeLine`) from the undisplaced point to `fBaseHeight`
  (`game::kfBaseHeightMeters`, 10 m in BrokenEngineSandbox). With camera tilt
  the eye is south of the look-at, so that sample point lies south of the
  pixel and a light at L lights pixels north of L.
- The skybox reflection and specular reflect about `f3SkyboxWaveNormal`, a
  local of `ComposeWaterSpecular`
  (`Engine/Data/Shaders/Water/WaterSpecular.h:43`), using `f3ToEyeNormal`
  derived from `f4WaterEyePosition` (`Water.frag:159-165`).

Originating work and finding: a Change Workflow session replaced the
directional reflection blend with a physical reflected sample taken from the
real rendered eye. Code trace proved that sample moved correctly: at the default
perspective tilt of 20 degrees (`gCameraTilt`) the eye sits at -y sin(tilt), so
a flat-normal pixel at the look-at reflects along (0, +0.342, +0.940), reaches
`fBaseHeight` 10 m at +3.64 m north, and a light at L reaches pixels 3.64 m
south of L (10 m at 45 degrees). The user nevertheless saw the light move
north, because at the default Water Lighting sliders the ambient term is about
5-40x brighter than the directional term and moves north with tilt (above).

The user then gave this design, recorded verbatim:

> The reflected light eye-south to water to lighting-texture-north, modulated
> by the final normal at that point in the water (use the same normal used for
> the 'specular' skybox sampling as the reflection pivot), samples from the
> lighting texture at base-height intersection of the reflected ray using the
> average brightness of all directions. So an extra lighting texture read.

and added: "This reflected light should be in addition to what is already there
(an add not a multiply)". On the Tweaks sliders the user said: "Having tweaks
for a system are always good, if any could be adapted to the new system to
change it in some way (like softening normals based on some factors), keep
them or add new ones". Switching the skybox reflection, specular, and
reflection Fresnel to the real eye "broke the water specular" and was reverted.

The user chose to park that session's code beside this Plan rather than land
it. The session's tree was then verified identical to the baseline (empty
`git status --porcelain` and empty `git diff` against `68b5f13d4`). Its full
diff is `AddWaterReflectedLight/SessionReference.patch` (13 files, applies
cleanly to `68b5f13d4`). It implements the replaced-directional-sample design,
not this one; reuse only the parts `## Design` names.

Lessons the session recorded:

1. The patch's reflect and base-height intersection math, its hit test before
   falloff compression, and its direct offset construction
   (`ProjectWaterReflection` in the patch) are correct.
2. The real eye must stay camera-relative, or the velocity-correlated low-bit
   loss `Water.frag:159-165` describes returns. The patch publishes
   `MainLayout.f4WaterOriginToEye` from `RenderWaterMain` (perspective: eye
   minus the water origin at z 0; orthographic: the view axis of the view the
   host draws with, camera shake included, which is the shaken view in the
   engine and `mMatView` in ModelViewer) and reads it through
   `WaterToEyeNormal`.
3. The skybox reflection, specular, and reflection Fresnel stay on
   `f4WaterEyePosition`.
4. Reviewers classified adding or removing a `MainLayout` field as the
   data-layout surface of `.agents/references/risk-tiers.md`; this Plan's tier
   follows that (`## Risk`).
5. Review rounds churned on the `Engine/Data/Shaders/Water/AGENTS.md`
   `## Lighting Contracts` view-dependent bullet; keep that edit the smallest
   accurate change near the baseline wording.

## Design

Choices below are the author's recommendations with their rationale unless the
`## Context` user record fixes them.

1. Real eye (reuse the patch): add `vec4 f4WaterOriginToEye` to `MainLayout`
   after `f4WaterEyePosition`; change `RenderWaterMain` to
   `void XM_CALLCONV RenderWaterMain(int64_t iCommandBuffer, FXMMATRIX matView,
   std::chrono::duration<double> currentTime)` and publish the field there as
   the patch does; in the engine `RenderFrameMain` hoist the camera-shake matrix
   above `RenderWaterMain`, form the shaken view once, and use it for both
   `RenderWaterMain` and the view-projection; ModelViewer's `RenderFrameMain`
   passes `engine::gpCamera->mMatView`. Add `WaterToEyeNormal` to
   `WaterReflectionProjection.h` as the patch does.
2. Pivot normal: add `vec3 f3SkyboxWaveNormal` to `WaterSpecularResult` and set
   it in `ComposeWaterSpecular` from its existing local, so the reflection pivot
   is exactly the skybox-sampling normal. `Distortion` scales that normal's xy
   before renormalization (1 = physical tilt).
3. Reflected ray: `reflect(-WaterToEyeNormal(f2InInitialPosition), pivot)`
   leaving the displaced surface point `f3InPosition`. When
   `(fBaseHeight - f3InPosition.z) * ray.z > 0`, the xy offset to the
   intersection is `|delta| / max(|ray.z|, 1e-4) * ray.xy`, compressed above
   `Falloff Start` by `Falloff Power` (the patch's code); otherwise the ray
   never reaches `fBaseHeight` and the term adds nothing.
4. Extra read: one `ReadAmbientLighting` of `ambientLightingSampler` at
   `WorldToVisibleArea(vec3(f3InPosition.xy + offset, 0), lightingAreaToUv)`.
   The border sampler already returns zero outside the lighting footprint.
5. Add: `f4OutColor.xyz += fLightingTimeOfDayMultiplier * Amount *
   mix(1, Fresnel(f3ToEyeNormal, pivot), Lighting Water Reflected Fresnel) *
   sample`, beside the water ambient add and also inside the
   `DT_LIGHTING_ONLY` output. Recommend the time-of-day multiplier because the
   ambient term, which reads the same texture, takes it; recommend no
   water-color tint, no shadow, and no depth attenuation, matching the ambient
   term and the user's "add not a multiply". `Fresnel` keeps `f3ToEyeNormal`
   (`f4WaterEyePosition`) and takes the patch's simplified
   `Fresnel(vec3 f3ToEyeNormal, vec3 f3InNormal)` form.
6. Existing directional lighting: remove the reflection blend so the
   directional EWNS sample reads `f2PositionAtBaseHeight` exactly as the
   ambient sample does. Recommended because the old blend is the fixed offset
   the user disliked and the new term carries the reflection.
   `ProjectWaterReflection` becomes the function that returns the reflected
   hit position and whether it exists.
7. Tweaks (recommendation): keep `Amount` as the brightness of the added light
   (default 1), `Distortion` as the pivot tilt scale (default 1),
   `Falloff Start` and `Falloff Power` as offset compression (Power default 1 =
   passthrough), and `Fresnel` as the Fresnel weight on the added light
   (default 0 = off), keeping their current bounds. Remove `Intensity` (it only
   multiplied `Amount`) and `Normal Blend Wave` (the pivot is the specular
   normal, already controlled by `Skybox Normal Blend Wave`), with their
   wrappers, sliders, `MainLayout` fields, and `RenderLightingMain` writes.
   Amount 0 is the off switch.
8. Comments and docs: drop "reflected ray" from the `f4WaterEyePosition`
   comment (`ShaderMainLayout.h:15-16`) and the `mVecWaterEyePosition` comment
   (`CameraBase.h:122-124`); in `Water/AGENTS.md` `## Lighting Contracts`, make
   the smallest edits to the view-dependent bullet (the reflected ray follows
   the true eye) and the lighting-samples bullet (directional and ambient both
   at `BaseHeightPosition`, plus the reflected light's single ambient read).
   Do not reuse the patch's `Engine/Source/Graphics/AGENTS.md` edit.

Exposure: render-only and outside the CRC (no determinism, replay, wire, or
save effect). `MainLayout` is a CPU/GLSL shared uniform layout, so the shaders
must be re-exported through DataPacker with the C++ build. Wrappers are not
persisted, and ModelViewer presets do not include these sliders. Affinity:
client-only files plus shared shader headers.

## Critical files

- `Engine/Data/Shaders/Water/Water.frag` — `main` lighting reads and adds
  (`:342-393`)
- `Engine/Data/Shaders/Water/WaterReflectionProjection.h` — `Fresnel`,
  `ProjectWaterReflection`, new `WaterToEyeNormal`
- `Engine/Data/Shaders/Water/WaterSpecular.h` — `WaterSpecularResult`,
  `ComposeWaterSpecular` (`f3SkyboxWaveNormal`, `:43`)
- `Engine/Data/Shaders/ShaderMainLayout.h` — `f4WaterEyePosition` comment,
  new `f4WaterOriginToEye`, `fLightingWaterReflected*` fields (`:106-112`)
- `Engine/Source/Graphics/Render/WaterUniforms.cpp` — `RenderWaterMain`
- `Engine/Source/Graphics/Render/Render.h` — `RenderWaterMain` declaration
- `Engine/Source/Graphics/Render/MainUniforms.cpp` — `RenderFrameMain` shake and
  view ordering
- `Engine/Source/Graphics/Render/LightingUniforms.cpp` — `RenderLightingMain`
  reflected writes (`:263-269`)
- `Engine/Source/Graphics/CameraBase.h` — `mVecWaterEyePosition` comment
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp` — `RenderFrameMain`
  `RenderWaterMain` call
- `Engine/Source/Ui/LightingWrappersBase.h` — Water Reflected wrappers
  (`:107-114`)
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenLighting.cpp` — Water
  Reflected sliders (`:172-179`)
- `Engine/Data/Shaders/Water/AGENTS.md` — `## Lighting Contracts`
- `AddWaterReflectedLight/SessionReference.patch` — reference only

## In scope

- `Water.frag` `main`: directional sample position, the extra ambient read, and
  the added term (including the `DT_LIGHTING_ONLY` output).
- `WaterReflectionProjection.h`: `Fresnel` signature, `ProjectWaterReflection`
  rewrite, `WaterToEyeNormal`.
- `WaterSpecular.h`: `WaterSpecularResult` gains `f3SkyboxWaveNormal`, set in
  `ComposeWaterSpecular`.
- `ShaderMainLayout.h`: add `f4WaterOriginToEye`; remove
  `fLightingWaterReflectedNormalBlendWave` and
  `fLightingWaterReflectedIntensity`; the `f4WaterEyePosition` comment.
- `WaterUniforms.cpp` `RenderWaterMain`, `Render.h` declaration,
  `MainUniforms.cpp` `RenderFrameMain` shake/view ordering, and the ModelViewer
  `RenderFrameMain` call.
- `LightingUniforms.cpp` `RenderLightingMain` Water Reflected writes.
- `LightingWrappersBase.h` Water Reflected wrappers and
  `TweaksScreenLighting.cpp` `RenderLightingSection` Water Reflected sliders.
- `CameraBase.h` `mVecWaterEyePosition` comment.
- `Water/AGENTS.md` `## Lighting Contracts` view-dependent and lighting-samples
  bullets.

## Out of scope

- The skybox reflection, specular, reflection Fresnel eye, and
  `ComposeWaterSpecular`'s math (only the result field is added).
- The water ambient term, its sliders, and `BaseHeightPosition`.
- Water color, shadow, smoke, foam, and `Water Lighting` slider defaults.
- `CameraBase` eye computation and `Engine/Source/Graphics/AGENTS.md`.
- Other shaders reading `MainLayout` beyond rebuilding them.

## Risk

Tier 3. Trigger: data layout — the change adds and removes fields of the
CPU/GLSL shared `MainLayout` uniform layout (`.agents/references/risk-tiers.md`
excludes data layout from Tier 2). Invariants: the real eye stays
camera-relative; the specular path keeps `f4WaterEyePosition`.

## Acceptance criteria

- With `Lighting Water Reflected Amount` 0 the water is identical to the
  baseline with that slider at 0 (no added light, directional and ambient
  samples at `BaseHeightPosition`).
- With Amount above 0 the added glow from a light sits south of the light and
  moves further south as `Camera Tilt` increases (about 3.64 m at 20 degrees and
  10 m at 45 degrees for flat water at the Sandbox base height).
- The water specular and skybox reflection look unchanged from the baseline.
- Distortion, Falloff Start, Falloff Power, and Fresnel each visibly change the
  added light; the Intensity and Normal Blend Wave sliders are gone.
- Client, Server, and ModelViewer Debug x64 build cleanly, and the DataPacker
  shader export succeeds.

## Verification

Visual: `.agents/references/visual-verification.md`, with the user's sign-off
on the acceptance criteria above. The supplied evidence records no harness
setup for the observed north-moving light.

## Notes

- No dependency on another Plan.
