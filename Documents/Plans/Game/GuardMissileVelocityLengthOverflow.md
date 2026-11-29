<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T16:32:13.028Z","dependsOn":[]} -->
# Guard Missile Velocity Length Overflow in MissilesPostRender::Update

## Context

In `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/MissilesUpdate.cpp`,
`MissilesPostRender::Update` integrates horizontal velocity for every flying
missile (neither `kDying` nor `kFalling`, with `missileTime < kMissileLifetime`)
at lines 103-179. Line 115 recomputes `vecVelocity` from its Euclidean length
and normalized direction:

```cpp
vecVelocity = XMVectorMultiply(
    XMVector3Length(vecVelocity),
    common::LerpDirection(
        rCurrentInterpolate.pVecDirections[i],
        XMVector3Normalize(vecVelocity),
        fVelocityToDirectionPercent));
```

`XMVector3Length` and `XMVector3Normalize` sum the squares of the X, Y, and Z
lanes in `float`. When a flying missile enters `MissilesPostRender::Update`
with a huge finite horizontal velocity whose squared magnitude exceeds
`FLT_MAX` (for example, `1e25f`, which passes four-lane finiteness and
canonical-W validation in `ValidateProjectileKinematics` at
`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:128-179` and was
previously unchecked before that validation existed), `XMVector3Length`
overflows to `+inf` in all four lanes. Multiplying `+inf` by the result of
`common::LerpDirection` — whose Z and W lanes are `0.0f` — yields `+inf` in
nonzero X/Y lanes and `NaN` (`+inf * 0.0f`) in Z and W. That trips
`common::ValidateVector<false>(vecVelocity)` at `MissilesUpdate.cpp:131` (when
the jitter roll selects `iRandom == 0`) and unconditionally at
`MissilesUpdate.cpp:188` in `kbDebugBreak` builds, and writes non-finite
velocity into `rCurrent.pVecVelocities[i]` at line 190 in Release builds.

This defect is pre-existing in `MissilesPostRender::Update` and was surfaced
during adversarial review as outside the frame-load validation boundary.

## Design

Recommendation: guard the `XMVector3Length` / `XMVector3Normalize` step at
`MissilesUpdate.cpp:115` so normal-speed missiles execute the exact existing
floating-point operations (preserving bit-identical simulation and replay CRCs),
while overflowing velocities avoid `+inf`/`NaN` propagation:

1. Compute `XMVECTOR vecLength = XMVector3Length(vecVelocity);` once before
   line 115.
2. On the normal finite path (`std::isfinite(XMVectorGetX(vecLength))`),
   preserve the existing `XMVectorMultiply(vecLength, common::LerpDirection(...))`
   expression unchanged so normal gameplay and existing replays remain
   bit-identical.
3. When `XMVectorGetX(vecLength)` is non-finite (overflow from huge finite
   horizontal velocity components), rescale `vecVelocity` by its maximum
   absolute horizontal component `fMaxAbs` (`std::max(std::abs(fX), std::abs(fY))`)
   to compute a finite unit direction `XMVector3Normalize(vecScaled)` and a
   hypot-style length `fSpeed = fMaxAbs * XMVectorGetX(XMVector3Length(vecScaled))`.
   - If `std::isfinite(fSpeed)`, steer the unit direction with
     `common::LerpDirection` and multiply by `XMVectorReplicate(fSpeed)`, then
     keep the existing Z=0 and W=0 invariants (ensuring W is explicitly `0.0f`
     so `fSpeed * 0.0f` cannot produce `NaN` or lose canonical W).
   - If `fSpeed` itself overflows `FLT_MAX` (for example, `(3e38f, 3e38f, 0, 0)`),
     zero `vecVelocity` and mark the missile `kDestroy` via
     `engine::MarkDestroy(rCurrent.pLifecycleFlags[i])`, matching how
     `MissilesPostRender::PostCollision` (`MissilesUpdate.cpp:254-258`)
     destroys missiles whose integrated position becomes non-finite.

Rationale: rescaling only on the non-finite `vecLength` fallback adds no
floating-point difference on the normal path, avoids introducing an arbitrary
speed cap at the save-load boundary, and handles both squared-sum overflow
(`1e25f`) and true-length overflow (`3e38f`) without tripping
`ValidateVector<false>` or poisoning `pVecVelocities`.

Exposure:

- Determinism/CRC: `MissilesPostRender::Update` writes CRC-checked
  `FramePostRender` velocity and lifecycle state on both client and server
  builds under `/fp:strict`.
- Serialization / `.pack` / `kiVersion` / wire: no format, version, or wire
  layout change.
- Client/server affinity: shared simulation code compiled into both
  `BrokenEngineSandbox` and `BrokenEngineSandboxServer`.
- Build: `BrokenEngineSandbox` and `BrokenEngineSandboxServer` (Debug and
  Release).

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/MissilesUpdate.cpp`
  (`MissilesPostRender::Update`, lines 103-190)

## In scope

- `MissilesPostRender::Update` in
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/MissilesUpdate.cpp`
  around lines 114-190: guard the `XMVector3Length` / `XMVector3Normalize`
  velocity-steering step against floating-point overflow so finite flying
  missile velocities never produce `+inf` or `NaN` in `vecVelocity` or trip
  `common::ValidateVector<false>(vecVelocity)`.

## Out of scope

- Adding a velocity magnitude cap to `ValidateProjectileKinematics` in
  `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`.
- Changing normal-speed missile flight physics, steering constants, jitter,
  targeting, or `MissilesInterpolate::Update`.
- Changing `Blasters`, ship collections, or `Common/Math/MathUtils.h`.

## Acceptance criteria

1. A flying missile in `MissilesPostRender::Update` with a huge finite
   horizontal velocity whose squared magnitude overflows `float` (such as
   `(1e25f, 0, 0, 0)`) and one whose true Euclidean length overflows `float`
   (such as `(3e38f, 3e38f, 0, 0)`) neither produces non-finite lanes in
   `vecVelocity` nor trips `common::ValidateVector<false>(vecVelocity)` at
   `MissilesUpdate.cpp:131` or `MissilesUpdate.cpp:188`.
2. Normal-speed flying missiles take the unchanged arithmetic path with
   bit-identical velocity results and client/server CRC parity.
3. Both `BrokenEngineSandbox` and `BrokenEngineSandboxServer` build cleanly.

## Notes

- Change Workflow risk tier: **Tier 3** — modifies CRC-checked deterministic
  simulation math in `MissilesPostRender::Update` (`.agents/references/risk-tiers.md`,
  `determinism/CRC` trigger).
- Dependencies: none.
- Coordination: none.
