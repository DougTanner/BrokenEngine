<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:02:14.953Z","dependsOn":[],"tier":2} -->
# Size ModelViewer orbit shadow and lighting grids to the view

## Context

In ModelViewer orbit mode the world camera shares the engine's camera contract
(`Projects/ModelViewer/AGENTS.md` `## Engine integration`). That contract says
the shadow and lighting texel references never fall below rendered framing times
`mfTexelCoverageRatio`, expand at once, and contract at their own rates
(`Engine/Source/Graphics/AGENTS.md` `## World and Camera Contracts`). Orbit
breaks it.

**Root cause.** `Camera::Update`
(`Projects/ModelViewer/Source/Graphics/Camera.cpp:28-30`) sets
`mfShadowTexelFraming` and `mfLightingTexelFraming` to the raw framing every
update, then calls `CalculateMatricesAndVisibleArea`, which computes the
coverage ratio nothing in orbit then reads. The code that applies the ratio sits
inline in `CameraBase::Update`
(`Engine/Source/Graphics/CameraBase.cpp:501-516`), which orbit does not call.
Flight does, through `Camera::UpdateFlight`, so flight is correct.

`PopulateShadowArea` (`Engine/Source/Graphics/Render/ShadowUniforms.cpp:65`) and
the lighting area (`Engine/Source/Graphics/Render/LightingUniforms.cpp:31`) size
their grids from these references times Extra Area.

**Size of the shortfall.** It is small at the defaults (300 m framing, 20 degree
tilt, 15 degree field of view, Extra Area 1.1):

- The view's ground footprint is 147.085 m tall and each grid is 146.318 m tall:
  0.766 m short vertically, about 0.38 m per edge before texel snapping. The
  width has margin.
- The shortfall grows with tilt: about 7.4 m at 25 degrees, 15.8 m at 30, and
  58 m at the 45 degree maximum.
- It also grows as Extra Area is lowered. At 1.0 both grids are 133.017 m tall
  and fall short on both axes.
- The contract's reference at the defaults is 331.729 m, not 300 m.

**Visual effect, inferred only.** The effect was read from code, with no live
capture. Uncovered samples lose terrain shadow or deposited lighting, so with
the world visible the north edge could brighten where a terrain shadow crosses it
and the south edge could lose lighting. Unlit, unshadowed water may show no
seam. The orbit model's own shading is isolated from both grids.

This is pre-existing: the raw assignments are older than the coverage ratio.

## Design

Recommended: share the engine's existing calculation instead of repeating it.

1. Move the `CalculateMatricesAndVisibleArea` call and the texel-reference block
   that follows it in `CameraBase::Update`, with its comments, unchanged into one
   protected `CameraBase` member taking the display delta and the subscription
   center that call passes on, for example
   `UpdateMatricesAndTexelFraming(float fDeltaTime, std::optional<XMVECTOR>
   optionalSubscriptionCenter = std::nullopt)`. `CameraBase::Update` calls it at
   the same place with its own center; orbit passes none.
2. `Camera::Update` takes `float fDeltaTime`, drops both raw assignments, and
   calls the shared member in place of `CalculateMatricesAndVisibleArea()`.
3. `ModelViewerApplication::Render` passes its existing `fDeltaTime` at the
   orbit call (`ModelViewerApplication.cpp:418`), as it does for flight.

Multiplying by the ratio in the viewer alone would cover the view but would
still skip the contraction rates. That matters on leaving flight: flight starts
at the engine's wider initial framing (`ToggleFlight`), so the references must
contract on return to orbit.

## Critical files

- `Engine/Source/Graphics/CameraBase.h`
- `Engine/Source/Graphics/CameraBase.cpp`
- `Projects/ModelViewer/Source/Graphics/Camera.h`
- `Projects/ModelViewer/Source/Graphics/Camera.cpp`
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp`

## In scope

- `CameraBase::Update`: extraction of the matrix call and texel-reference block
  only, and the new protected member's declaration and definition.
- ModelViewer `Camera::Update`: its signature, the two texel-reference
  assignments, and the matrix call.
- The one `Camera::Update` call in `ModelViewerApplication::Render`.

## Out of scope

- The coverage-ratio formula, contraction rates, Extra Area, tilt, field of view
  and framing defaults.
- The shadow and lighting area code, grid snapping, and object shadows.
- The model orbit matrices, orbit fitting, sun rotation, and flight behavior.
- Any change to the game client's camera behavior.

## Acceptance criteria

- In settled orbit both references equal rendered framing times
  `mfTexelCoverageRatio`, at the defaults and after a tilt change. At Extra Area
  1.0 or above, neither unsnapped grid is smaller than the raw footprint on
  either axis.
- After leaving flight, both references contract toward the orbit value at their
  own rates instead of jumping down.
- The extracted statements run in the same order in `CameraBase::Update`, so the
  game client and viewer flight are unchanged.
- ModelViewer and the BrokenEngineSandbox client compile.
- Any visual check follows `.agents/references/visual-verification.md`. The
  evidence behind this Plan records no live setup; world background on in orbit
  with Camera Tilt raised in Tweaks makes the shortfall largest.

## Notes

- Risk tier 2: scoped rendering-camera behavior in ModelViewer, with a
  behavior-preserving extraction in its engine base class.
- Client-only render state: no determinism, CRC, serialization, `.pack`, replay,
  wire, threading or shader exposure.
