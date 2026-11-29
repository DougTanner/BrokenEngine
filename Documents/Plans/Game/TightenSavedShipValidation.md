<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T19:55:56.572Z","dependsOn":[]} -->
# Tighten Saved Ship Kinematics and Navigation Validation

## Context

Build-local `Frame` reads (`operator>>` in
`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:870-888`) are the
server-side grid-save trust boundary (`Engine/Source/File/AGENTS.md`
`## Grid Saves`). Four pre-existing ship-validation gaps at that boundary were
surfaced during code review of grid-index guarding:

1. **Unbounded live ship speed (`ValidateShipKinematics`, `Frame.cpp:65`)**:
   `ValidateShipKinematics` rejects only speeds whose `4.0f * XMVector3LengthSq`
   overflows `float`. A live ship (for example, an Omni at the center of an
   island-free cell) can pass load with a huge finite horizontal speed, travel
   more than one cell in a single tick in `OmnisInterpolate::Update`
   (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp:54-56`),
   be marked `kTransfer` in `OmnisPostRender::PostCollision`
   (`OmnisCombat.cpp:151`), and reach
   `FramePostRenderBase::PrepareTransferRequest`
   (`Engine/Source/Frame/FrameBase.cpp:116-126`). `PrepareTransferRequest`
   subtracts one neighbor offset (`kCellDirections`) and hits
   `ASSERT(IsInsideCell(rVecPosition))` at line 126 because the shifted position
   still lies outside the destination cell.
2. **Unchecked W lanes on ship positions and velocities (`ValidateShipKinematics`,
   `Frame.cpp:41-68`)**: `ValidateShipKinematics` checks finiteness on X, Y, and
   Z without calling `common::IsValidVector`. A saved velocity with nonzero W is
   admitted, survives `OmnisPostRender::Update` while `transferLockTimer` is
   positive (`OmnisUpdate.cpp:271-274`) when no terrain push, pusher push, or
   terrain contact occurs (`OmnisUpdate.cpp:377-394`, where `XMVectorSetZ`
   preserves W) into `rCurrent.pVecVelocities[i]` (`OmnisUpdate.cpp:401`), and
   is forwarded by `OmnisPostRender::Transfer` (`OmnisNavigation.cpp:28`) into
   `FramePostRenderBase::PushTransferRequest` (`FrameBase.cpp:134`) and
   `ValidateSpawnVectors` (`StatusChange.cpp:47-61`), where
   `common::ValidateVector<false>` asserts.
3. **Unchecked Fighter damage direction (`ValidateShipKinematics`,
   `Frame.cpp:35-71`)**: `pVecDamageDirections` is not validated at load. In
   `FightersPostRender::Update` (`Fighters.cpp:664-667`), a dying Fighter sets
   velocity to the negated `pVecDamageDirections[i]` scaled by
   `kfDeathKnockbackSpeed`: a sufficiently large finite horizontal component
   overflows that product to infinity, while a non-finite horizontal component
   propagates directly into `vecVelocity`. When no terrain contact occurs in
   `ApplyTerrainBounce` (`Fighters.cpp:669-672`), `Fighters.cpp:680` clears
   only velocity Z before storing `rCurrent.pVecVelocities[i]`
   (`Fighters.cpp:688`); if `pDestroyedTimes[i]` stays positive past tick 1's
   `FightersPostRender::Destroy` (`Fighters.cpp:401`), that non-finite velocity
   reaches `FightersInterpolate::Update` (`Fighters.cpp:270`) on tick 2.
4. **Unchecked ship island destination (`ValidateShipKinematics`,
   `Frame.cpp:35-71`)**: `pVecIslandDestinations` is not validated at load for
   any ship type. For example, in mode 6 (`ShipNavigationUtils.cpp:302-422`), a
   non-Patrol-Follower row with a saved destination whose W is nonzero, X is
   `NaN`, and Y lies inside the navigation grid slab (`[fMinY, fMaxY]`)
   bypasses both the unset-sentinel check (`ShipNavigationUtils.cpp:327`) and
   the blocked-destination snap (`ShipNavigationUtils.cpp:405`). When a path
   recompute is due (`ShipNavigationUtils.cpp:419`) in a cell with nonempty
   obstacle vertices and the ship starts outside every obstacle polygon with
   its Y inside `[fMinY, fMaxY]`, `RecomputeNavigationPath`
   (`ShipNavigationUtils.cpp:421`) skips the escape return (`NavQuery.cpp:715`),
   enters `SegmentBlockedByObstacle` (`NavQuery.cpp:732`), passes the finite-Y
   slab test (`NavQuery.cpp:53-77`), and passes `NaN` `fP0x` into `NavGridCell`
   (`Engine/Source/Frame/NavQuery.cpp:88`), tripping `common::ClampGridIndex`'s
   assertion.

All four gaps are pre-existing in `Projects/BrokenEngineSandbox/Source/Frame/`
and lie outside the engine/game `ClampGridIndex` scope where they were observed.

## Design

Recommendation: tighten the build-local `Frame` read checks in
`ValidateShipKinematics`
(`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:35-71`) so corrupt saved
ship vectors and speeds fail load with `std::ios_base::failure` before adoption,
matching `ValidateProjectileKinematics` (`Frame.cpp:140-191`) and the grid-save
trust-boundary contract without running on `ServerRead` network frames
(`Frame.cpp:830`, `Collection.h:358`):

1. **Canonical vectors in `ValidateShipKinematics` (`Frame.cpp:35-71`)**:
   - Replace the per-lane finiteness checks on `vecPosition` and `vecVelocity`
     with `common::IsValidVector<true>(vecPosition)` and
     `common::IsValidVector<false>(vecVelocity)`.
   - Retain the existing cell-containment check for living ships, per-type
     height checks against `EffectiveShipFlightHeight`, and zero vertical
     velocity check (`XMVectorGetZ(vecVelocity) != 0.0f`).
2. **Transfer-safe speed envelope in `ValidateShipKinematics` (`Frame.cpp:65`)**:
   - Reject any live ship whose horizontal speed can move it past an adjacent
     neighbor cell in one fixed tick (`engine::kiTickRate`), accounting for
     terrain push, bounce, and pusher adjustments, while staying well above
     every legitimate ship speed and retaining the finite squared-speed guard
     for dying ships.
   - Derive the bound from existing engine cell geometry constants (such as
     `engine::kfCellApothem` and `engine::kiTickRate`) rather than an unrelated
     magic literal so normal live ships always pass and single-tick multi-cell
     overshoot into `PrepareTransferRequest` is rejected at load.
3. **Validate `FightersPostRender::pVecDamageDirections` at build-local read**:
   - Audit every write site of `pVecDamageDirections` (`Fighters.cpp:509`,
     `FightersCombat.cpp:50`, and all `BeginExplosion` callers) to confirm the
     exact domain the simulation produces (zero vector or bounded unit-length
     damage direction).
   - Reject Fighter rows in `ValidateShipKinematics` (`Frame.cpp:35-71`) whose
     `pVecDamageDirections[i]` fails `common::IsValidVector<false>` or exceeds
     the confirmed safe magnitude bound so scaling by `kfDeathKnockbackSpeed`
     stays finite and bounded.
4. **Validate `pVecIslandDestinations` across all three ship types**:
   - Audit every write site of `pVecIslandDestinations` (`ShipNavigationUtils.cpp`,
     `Fighters.cpp`, `Omnis.cpp`, `OmnisUpdate.cpp:414`, `OmnisCombat.cpp:112`,
     `Battleships.cpp`, `ShipStatusChanges.cpp`) to confirm every legitimate
     saved state (the `XMVectorZero()` unset sentinel or an in-cell position).
   - In `ValidateShipKinematics` (`Frame.cpp:35-71`), admit only the exact unset
     sentinel (`XMVectorZero()`) or a valid in-cell position
     (`common::IsValidVector<true>` and `engine::IsInsideCell`), rejecting any
     other value with `std::ios_base::failure`.
5. **Documentation sync**:
   - Update `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`
     and `Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md` if their
     `ValidateShipKinematics` summary changes.

Rationale: validating all four columns at the existing build-local frame read
boundary (`ValidateShipKinematics`, called only from `operator>>` at
`Frame.cpp:882`) removes the corrupt-save assertions at the trust boundary
without running on `ServerRead` network frames, adding hot-path tick overhead,
changing normal simulation arithmetic, or altering the save format.

Exposure:

- Determinism/CRC: unchanged for valid saves; read validation runs only on
  deserialization and rejects corrupt streams before adoption.
- Serialization / `.pack` / `kiVersion` / wire: no format, `Frame::kiVersion`,
  or wire layout change.
- Client/server affinity: `Frame.cpp` compiles into both `BrokenEngineSandbox`
  and `BrokenEngineSandboxServer`; `ValidateShipKinematics` runs only on
  build-local `operator>>` streams (grid saves and replays), not `ServerRead`
  network frames.
- Build: `BrokenEngineSandbox` and `BrokenEngineSandboxServer` (Debug and
  Release).
- Live verification: corrupt-save rejection paths are not triggered by ordinary
  harness commands and are verified by code inspection plus clean builds and
  normal save/load checks if desired.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`
  (`ValidateShipKinematics`, lines 35-71)
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`
  (read-validation summary, if updated)

## In scope

- `ValidateShipKinematics` in
  `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp` (lines 35-71): enforce
  `common::IsValidVector<true>` on ship positions, `common::IsValidVector<false>`
  on ship velocities, a transfer-safe speed bound for live ships,
  `pVecDamageDirections` validation on Fighters, and `pVecIslandDestinations`
  validation across all three ship types.
- Synchronizing the read-validation description in
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md` and
  `Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md` where affected.

## Out of scope

- Changing normal ship movement, steering, knockback, transfer, or navigation
  simulation math in `Fighters.cpp`, `OmnisUpdate.cpp`, `Battleships.cpp`,
  `ShipNavigationUtils.cpp`, `Engine/Source/Frame/FrameBase.cpp`, or
  `Engine/Source/Frame/NavQuery.cpp`.
- Changing `Frame::kiVersion`, serialization wire layout, or projectile/pusher
  validation (`ValidateProjectileKinematics`, `ValidatePushers`).
- Adding new harness commands or hand-edited test save fixtures solely to
  trigger the rejection paths.

## Acceptance criteria

1. `ValidateShipKinematics` rejects any ship position failing
   `common::IsValidVector<true>` and any ship velocity failing
   `common::IsValidVector<false>`, while preserving all existing containment,
   height, and vertical-velocity checks.
2. `ValidateShipKinematics` rejects any live ship whose saved horizontal speed
   could overshoot an adjacent neighbor cell in one tick (accounting for terrain
   and pusher adjustments) and trip `PrepareTransferRequest`'s destination
   containment assertion, while accepting every speed normal simulation can
   produce.
3. Saved Fighter rows with non-finite, non-canonical-W, or out-of-range
   `pVecDamageDirections` are rejected at load before
   `FightersPostRender::Update` can overflow velocity or position.
4. Saved Fighter, Omni, and Battleship rows with `pVecIslandDestinations`
   outside the valid unset sentinel (`XMVectorZero()`) or a valid in-cell
   position (`common::IsValidVector<true>` and `engine::IsInsideCell`) are
   rejected at load before `ShipNavigationUtils.cpp` can pass `NaN` into
   `NavQuery.cpp`.
5. `BrokenEngineSandbox` and `BrokenEngineSandboxServer` build cleanly in Debug
   and Release with no `Frame::kiVersion` or CRC change for valid saves.

## Notes

- Change Workflow risk tier: **Tier 2** — scoped behavior tightening validation
  checks inside one unit (`Projects/BrokenEngineSandbox/Source/Frame/`) at an
  existing trust boundary (build-local `Frame` / grid-save read), with format,
  CRC, and trust policy unchanged (`.agents/references/risk-tiers.md`).
- Dependencies: none.
- Coordination: none.
