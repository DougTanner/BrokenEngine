<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:47:09.026Z","dependsOn":[],"tier":2} -->
# Face Debug Circles Toward the Camera

## Context

Debug circles are drawn squashed whenever the camera is tilted, and at the
largest tilt they collapse to a line. `Engine/Data/Shaders/Debug/AGENTS.md`
requires circles to rebuild a camera-facing basis while preserving center and
uniform scale.

Root cause, confirmed by reading the code:

- `main` in `Engine/Data/Shaders/Debug/DebugRenderBillboard.vert` (lines 40-45)
  stores the scaled `right`, `up`, and `forward` vectors as the three rows of
  `f3x4Billboard`, then calls `Transform`.
- `Transform` (`Engine/Data/Shaders/ShaderFunctions.h`, lines 16-19) dots the
  input position with each row, so the axes must be the columns, not the rows.
  The circle is therefore turned by the transpose (the inverse) of the intended
  rotation.
- The center is stored in the `w` components, as `Transform` expects, so it is
  already correct.

The circle mesh lies in its local XY plane (`BufferManager.cpp`, the "Circle"
block), so only where local X and Y land matters. For tilt `t`,
`CameraBase::CalculateMatricesAndVisibleArea` sets the direction toward the eye
to `(0, -sin t, cos t)`, and `MainUniforms.cpp` (lines 327-330) derives right
`(1, 0, 0)` and up `(0, cos t, sin t)` from it. The shader instead sends local Y
to `(0, cos t, -sin t)`. The circle's screen height is then `cos 2t` of its
width:

| Camera Tilt | Height / width now | Required |
|---|---|---|
| 0 degrees | 1 | 1 |
| 20 degrees (default) | about 0.77 | 1 |
| 45 degrees (maximum) | 0, a line | 1 |

The fault does not show straight down, because the circle is only rotated within
its own plane there. It affects every `DebugRender::Circle` caller: navigation
vertices, waypoint and destination markers, and the Omni aiming reticle. Debug
rendering exists only in Debug client builds (`kbDebugRender`,
`Engine/Source/EngineSwitches.h`).

The fault predates the review that found it, a read-only analysis of
`Engine/Data/Shaders/Debug` that changed no files.

## Design

In `DebugRenderBillboard.vert`, replace the `f3x4Billboard` array and the
`Transform` call that uses it with a direct sum:

```glsl
vec3 f3WorldPosition = center + scale * (f3InPosition.x * right + f3InPosition.y * up + f3InPosition.z * forward);
```

The author recommends keeping the `forward` term although the circle mesh has
`z = 0`. The basis stays complete, and the comments that describe
`f4ToEyeNormal` as the forward axis (in this shader, `ShaderMainLayout.h` line
21, and `MainUniforms.cpp` line 325) stay true, so one file changes.

Risk trigger: Tier 2, because the change alters the runtime behavior of one
subsystem, debug rendering. It changes no data layout or binding, and nothing
here feeds the simulation, the Frame CRC, the network, saves, or replays.

Invariant: the switch from +Z to +X as the reference axis for a nearly vertical
view stays in `MainUniforms.cpp`, unchanged.

## Critical files

- `Engine/Data/Shaders/Debug/DebugRenderBillboard.vert`

## In scope

- In `main` of `DebugRenderBillboard.vert`, the `f3x4Billboard` declaration, its
  three assignments, and the `f3WorldPosition` statement.

## Out of scope

- `Transform` in `ShaderFunctions.h`, which its other callers use correctly.
- `DebugRender.vert`, and the box, sphere, and line primitives.
- The basis computed in `MainUniforms.cpp`, the `MainLayout` members, and the
  layout of `DebugRenderLayout`.
- Circle sizes, colors, and callers.

## Acceptance criteria

- The shader exports and the BrokenEngineSandbox Debug client builds.
- The user confirms the following in the Debug client, following
  `.agents/references/visual-verification.md`. Press Q to show debug rendering,
  with an island in view so the orange navigation-vertex circles show. Turn
  Orthographic Projection off, then set Camera Tilt in the graphics menu or in
  the Misc section of Tweaks:
  - At 0, 1, 20, and 45 degrees every circle is round, as wide as it is high.
    The 1 degree setting covers the +X reference axis under a tilted view.
  - At each of those tilts, every navigation-vertex circle stays centered on the
    corner where its outline's lines meet.
  - Debug boxes, spheres, and lines look the same as before.

## Notes

- The supplied evidence records no live run or harness commands; the table
  above is computed from the code.
- Camera shake rotates the view after the basis is computed, so judge roundness
  while the camera is not shaking.
