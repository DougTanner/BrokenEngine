<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:55:01.432Z","dependsOn":[],"tier":2} -->
# Define Repeated Frame Rules Once

## Context

A user-requested deep analysis of
`Projects/BrokenEngineSandbox/Source/Frame` accepted six findings, each
confirmed by an independent second read. The analysis changed no code, so all
six exist in the source today. Five are one rule or value written in more than
one form inside the game Frame code; the sixth is a false comment. None is a
wrong result today: every copy agrees. No acceptance criterion of another
change was unmet.

Paths below are relative to `Projects/BrokenEngineSandbox/Source/Frame/`
unless they start at the repository root.

1. Fleet ownership is classified twice. `IsOwnedEntityTransfer`
   (`StatusChange.cpp:70-83`) visits the payload, recognizes a ship through
   `IsShipSpawnInfo` (`StatusChange.cpp:12-14`), and tests
   `eController == ShipController::kFleet`. `AdmitFrameInputStatusChange`
   (`FrameInput.cpp:31-41`) writes its own `std::visit` that recognizes a ship
   by the presence of `eController` and repeats the same test before checking
   for a zero `globalId`, which `OwnedSpawnGlobalId` (`StatusChange.cpp:86`)
   already returns.
2. The comment on `StatusChangeType` (`StatusChange.h:16-17`) says its values
   are "wire, replay, and save bytes". No save holds one. The grid save
   (`Engine/Source/File/GridSave.cpp:21-42`) writes the game save state and
   frames; the fleet save state
   (`Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetSerialization.cpp`)
   holds no status tag; and `FramePostRenderBase::transferRequests` is not
   serialized (`Engine/Source/Frame/FrameBase.h:234-235`). The replay does
   write the tag (`WriteFrameInput`,
   `Engine/Source/Frame/FrameBase.cpp:340-353`), and so does the wire.
3. `IsAdoptableStatusChange` (`StatusChange.cpp:127-143`) turns the concrete
   payload type into a `ShipType` constant, `keShipType`, through two nested
   conditional expressions, then immediately branches on that constant to get
   back to the concrete type's check. The variant has exactly three ship
   alternatives (`StatusChange.h:138-147`).
4. `SpawnRandomShipWave` (`Frame.cpp:447-514`) has the winning anchor's
   coordinates in hand while scoring (`fAnchorX`, `fAnchorY`, lines 456-457)
   but stores a grid index (line 499), then decodes the index and recomputes
   the same two expressions (lines 511-514). `iBestAnchorIndex = -1` also
   serves as a failure marker, although `iBestScore` stays 0 exactly when no
   candidate won: a zero score is skipped at line 489.
5. The same function writes the chevron rotation and translation twice with the
   same local offsets: once to score a candidate (`Frame.cpp:474-477`) and once
   to place the ships (`Frame.cpp:517-520`). The copies must agree for the
   scored formation to be the placed one.
6. `namespace CollidesWith` (`HealthDamage.h:27-41`) declares five masks with
   two distinct values. `kuiBlaster` and `kuiMissile` are aliases of
   `CollisionCategory::kuiShips`; `kuiFighter`, `kuiOmni`, and `kuiBattleship`
   are each `CollisionCategory::kuiBlaster | CollisionCategory::kuiMissile`.
   All three callers of `AddShipCollisionLayer`
   (`Collections/Fighters/FightersCombat.cpp:143`,
   `Collections/Omnis/Omnis.cpp:321`,
   `Collections/Battleships/BattleshipsCombat.cpp:89`) therefore pass the same
   value through a parameter the helper only forwards
   (`Collections/Ships/ShipHitboxes.h:83-93`).

## Design

These are the author's recommendations.

1. Move the visitor out of `IsOwnedEntityTransfer` into a payload-only
   predicate in `StatusChange.cpp`, declared in `StatusChange.h` beside the
   other payload accessors (suggested name `IsFleetOwnedPayload`).
   `IsOwnedEntityTransfer` becomes `IsTransferType` and that predicate. The
   zero-ID test in `AdmitFrameInputStatusChange` becomes, in this order,
   `IsSpawnType`, the predicate, and `OwnedSpawnGlobalId(...).iValue == 0`;
   the order matters because `OwnedSpawnGlobalId` asserts on a payload that is
   not a ship. The adoptability check stays first, and both exception messages
   and the comment explaining the zero-ID rule stay.
2. Drop "save" from the `StatusChangeType` comment and keep its wire and replay
   version guidance.
3. Delete `keShipType` and branch on
   `std::is_same_v<Data, ...::SpawnInfo>` for each ship type, keeping the
   enclosing `IsShipSpawnInfo` branch, the three checks, their evaluation order,
   and the shared controller check.
4. Record the winning anchor X and Y beside the winning facing values, return
   early when `iBestScore == 0`, and delete `iBestAnchorIndex`, the index
   decode, and the coordinate recomputation.
5. Use one local lambda in `SpawnRandomShipWave` that returns the world XY of
   ship `k` for a given anchor and facing, called by both loops. Keep the
   `float` operands and the order of operations exactly as written, and leave
   the grid lookup, the `IsSpawnPositionValid` test, and the coin toss where
   they are.
6. Add one projectile mask beside `CollisionCategory::kuiShips` (suggested name
   `kuiProjectiles`), use it directly inside `AddShipCollisionLayer`, remove the
   `uiCollidesWith` parameter and its three arguments, use
   `CollisionCategory::kuiShips` in the Blaster and Missile layer registrations,
   and delete `namespace CollidesWith`. Keep the fact in its comment, that
   alignment filters same-team collisions, with the remaining masks.

Risk trigger: Tier 2. The edits cross the signature of a shared helper and run
in deterministic simulation and replay admission code, so they are not Tier 1
work without invariant exposure. They change nothing those surfaces compute,
carry, or trust, so no Tier 3 trigger applies.

Invariants: simulation results, wire bytes, replay bytes, and the order and
count of random draws stay bit-identical. `Frame::kiVersion`,
`FrameInput::kiVersion`, and `engine::kiProtocolVersion` take no bump. An edit
that cannot keep a result bit-identical is dropped and reported instead.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/StatusChange.h`
- `Projects/BrokenEngineSandbox/Source/Frame/StatusChange.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/FrameInput.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/HealthDamage.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/FightersCombat.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/Omnis.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/BattleshipsCombat.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Blasters/BlastersUpdate.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/MissilesUpdate.cpp`

## In scope

- `StatusChange.h`: the comment on `StatusChangeType` and one new predicate
  declaration with its comment.
- `StatusChange.cpp`: `IsOwnedEntityTransfer`, the new predicate, and the ship
  branch of `IsAdoptableStatusChange`.
- `FrameInput.cpp`: the zero-ID condition in `AdmitFrameInputStatusChange`.
- `Frame.cpp`: steps 3 and 4 of `SpawnRandomShipWave`, for the anchor
  bookkeeping and the chevron transform only.
- `HealthDamage.h`: `namespace CollidesWith` and one new constant in
  `namespace CollisionCategory`.
- `ShipHitboxes.h`: the `uiCollidesWith` parameter of `AddShipCollisionLayer`
  and the layer field it fills.
- The three `AddShipCollisionLayer` calls and the `.uiCollidesWith` field of the
  Blaster and Missile layer registrations.

## Out of scope

- The five collision category bits, each layer's `uiCategory`, and
  `namespace BlastCategory` with its two helpers.
- The other `std::visit` accessors in `StatusChange.cpp`, `StatusChangeType`
  itself, and every payload layout.
- `IsSpawnPositionValid`, the validity grid, the scoring rule, and
  `SpawnRandomShipGroup`.
- `Engine/` code, including the callers of `IsOwnedEntityTransfer`.

## Acceptance criteria

- The BrokenEngineSandbox client and server build.
- Fleet ownership of a payload, the chevron transform, and each collision mask
  value are each written once; `iBestAnchorIndex`, `keShipType`, and
  `namespace CollidesWith` are gone.
- The diff keeps every condition, its evaluation order, and every arithmetic
  expression listed under `## Design`, and changes no version constant.
- A replay recorded by a build without this change, with a fleet in a cell so
  that `SpawnRandomShipWave` places a wave while recording, plays one full loop
  in the changed build with no checksum mismatch, desync, or replay read error.
  Follow `.agents/skills/agent-harness/references/replay.md`
  `### Replay determinism acceptance` for the log checks. The analysis was
  static, so no earlier run records a harness setup for this.

## Notes

- `/compile` builds both executables; the source files stay in their current
  projects, so no project membership changes.
