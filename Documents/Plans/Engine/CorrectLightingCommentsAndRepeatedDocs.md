<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-25T21:19:44.075Z","dependsOn":[],"tier":1} -->
# Correct Lighting Comments and Remove Repeated Lighting Doc Text

## Context

The last review round of the change that set effect sizes per model and
rebalanced light spreading (baseline
`b8ac2242989e8680a1571e6b2521cc9ed2282441`) left these findings. The manager
accepted each one and deferred it here because all are wording only: comments
and `AGENTS.md` text, with no code, value, or behavior change. No acceptance
criterion of that change is unmet. PD001-PD003 and F1-F3 concern text that
change wrote or edited; L1 is older and unchanged by it.

Documentation that repeats its owner:

- PD001 — `Engine/Data/Shaders/Lighting/AGENTS.md:31-32`, the sentence
  "`gSpreadPassCount` mainly sets smoothness; brightness and reach stay about
  the same only at counts near `kiSpreadReferencePassCount`." repeats the
  comments at `kiSpreadReferencePassCount`
  (`Engine/Source/Graphics/Render/LightingUniforms.cpp:18-20`) and
  `gSpreadPassCount` (`Engine/Source/Ui/LightingWrappersBase.h:24`).
- PD002 — `Engine/Data/Shaders/Lighting/AGENTS.md:37-38`, "scales the sum by
  `gSpreadBrightness` over `kiSpreadReferencePassCount`" repeats the formula in
  the field comment of `fCombinePassTotalScale`
  (`Engine/Data/Shaders/ShaderGlobalLayout.h:181`).
- PD003 —
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/AGENTS.md:179-180`,
  "The light it casts is divided by its current length, so a longer beam casts
  no more light; the visible line is not." repeats the
  `AreaLightsTypeFlags::kDivideLightingByLength` contract in
  `Engine/Source/Frame/Collections/AreaLights/AGENTS.md:31-34`. The beam's
  `RegisterType` call in `Fighters.cpp` already shows the flag.

Comments that state something false:

- F1 — `Engine/Data/Shaders/Particles/FlipbookParticlesLighting.frag:39` says
  dividing by the size "evens out the glow of small and large explosions". The
  quad's area grows with the square of the size and the code divides by
  `fInSizePercent` once, so the total light still grows with the size.
- F3 — `Engine/Data/Shaders/ShaderGlobalLayout.h:195-196` says
  `LightingUniforms.cpp` converts the directionality, distance, and height
  multiplier "below", but `fSpreadDirectionalityStart` is declared above the
  comment.
- F2 — `Engine/Data/Shaders/Particles/FlipbookParticlesRender.frag:22` says the
  unread input `fInSizePercentUnused` is declared "so SPIR-V interface
  validation passes".
- L1 — the same false reason, at `uiInTextureSlotUnused` in
  `Engine/Data/Shaders/Lighting/AreaLight.frag:34`,
  `Engine/Data/Shaders/Lighting/PointLight.frag:34`,
  `Engine/Data/Shaders/Smoke/Smoke.frag:19`, and
  `Engine/Data/Shaders/Wind/WindDeposit.frag:18`; and
  `Engine/Data/Shaders/Quads/AGENTS.md:21-23` calls an unread vertex output
  "only an informational message".

The verified facts behind F2 and L1: Vulkan 1.2 lets a vertex shader write an
output the fragment shader does not declare
([specification, interfaces chapter](https://github.com/KhronosGroup/Vulkan-Docs/blob/v1.2.203/chapters/interfaces.txt#L159-L160)),
so no interface rule needs the declaration. The validation layer still reports
it as the warning `WARNING-Shader-OutputNotConsumed`
([layer source](https://github.com/KhronosGroup/Vulkan-ValidationLayers/blob/0f428195cb9611e92f0f46905d2b005fef7089f8/layers/core_checks/cc_shader_interface.cpp#L655)).
`DebugUtilsCallback`
(`Engine/Source/Graphics/Managers/InstanceManager.cpp:82-88`) returns early only
for verbose and info severities, so with `kbVulkanDebugLayers` on, this warning
is logged as an error and reaches `DEBUG_BREAK()`. The declarations are
therefore needed; only their stated reason is wrong.
`Engine/Data/Shaders/Clear.frag:12` already gives the right reason.

## Design

Recommended edits; each corrects the text where it stands. Find each site by the
quoted text, since line numbers may have moved, and skip a site whose text is
already correct or gone.

- PD001: delete the quoted sentence and start the bullet at
  "`RenderLightingGlobal` (`LightingUniforms.cpp`) converts". Keep the rest,
  including the rule that a new per-pass effect that compounds along the chain
  needs its own conversion.
- PD002: write "scales the sum by `fCombinePassTotalScale`".
- PD003: delete the quoted sentence.
- F1: "The quad's area grows with the square of the picture size, so dividing by
  the size makes the total light grow with the size instead of its square."
- F2 and the four L1 shader comments: "Declared so the validation layer's
  WARNING-Shader-OutputNotConsumed stays quiet; not read here."
- F3, as two comment lines: "Spread Start (radial directional spread).
  LightingUniforms.cpp converts the directionality pair, distance, and the
  height multiplier from their settings to the active pass count."
- L1 in `Quads/AGENTS.md`: replace "is only an informational message
  (`WARNING-Shader-OutputNotConsumed`)" with wording that says such an output is
  valid but raises the validation-layer warning
  `WARNING-Shader-OutputNotConsumed`, which `DebugUtilsCallback` logs as an
  error and breaks on. Keep the bullet's statement that only the missing vertex
  output fails pipeline creation, the location 7 mirroring rule, and the closing
  sentence that deleting the unread fragment input is the wrong fix.

Risk trigger: Tier 1, documentation and comments with no signature, layout, or
invariant exposure. `ShaderGlobalLayout.h` is shared by C++ and GLSL, but only a
comment changes, so the layout, `.pack` format, wire, replay, and CRC are
untouched.

## Critical files

- `Engine/Data/Shaders/Lighting/AGENTS.md`
- `Engine/Data/Shaders/Lighting/AreaLight.frag`
- `Engine/Data/Shaders/Lighting/PointLight.frag`
- `Engine/Data/Shaders/Particles/FlipbookParticlesLighting.frag`
- `Engine/Data/Shaders/Particles/FlipbookParticlesRender.frag`
- `Engine/Data/Shaders/Quads/AGENTS.md`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Data/Shaders/Smoke/Smoke.frag`
- `Engine/Data/Shaders/Wind/WindDeposit.frag`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/AGENTS.md`

## In scope

- `Lighting/AGENTS.md`: the `gSpreadPassCount` bullet's first sentence and the
  scale phrase in the Combine (`LightCombine.comp`) bullet.
- `Fighters/AGENTS.md`: the quoted sentence in the beam line bullet.
- `FlipbookParticlesLighting.frag`: the comment above `f4Base`.
- `FlipbookParticlesRender.frag`: the comment above `fInSizePercentUnused`.
- `AreaLight.frag`, `PointLight.frag`, `Smoke.frag`, `WindDeposit.frag`: the
  comment above `uiInTextureSlotUnused`.
- `ShaderGlobalLayout.h`: the "Spread Start" comment.
- `Quads/AGENTS.md`: the unread vertex output statement in the shared fragment
  inputs bullet.

## Out of scope

- Any code, declaration, layout, or value. The unread input declarations stay.
- Tuned values and slider ranges, which are the user's.
- The validation callback in `InstanceManager.cpp` and the comment in
  `Clear.frag`.
- The owning comments and `AreaLights/AGENTS.md` text the removed sentences
  repeated.

## Acceptance criteria

- The diff touches only the comments and `AGENTS.md` text named in
  `## In scope`; no shader or header line outside a comment changes.
- Under `Engine/Data/Shaders`, no text says an unread input is declared so
  "SPIR-V interface validation passes", and none calls
  `WARNING-Shader-OutputNotConsumed` informational.

## Notes

No live or visual check is needed: nothing that runs changes.
