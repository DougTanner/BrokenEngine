# Same-Collection Collision

Ships live in the Fighters, Omnis, and Battleships Collections. Fleets mix
types, and bumping and pushers use 3D distance falloff. The engine only collides
different collision layers, so same-type ships are kept apart only by Pushers.

## Why same-layer collision is unsupported

- The rule is documented in `Engine/Source/Frame/AGENTS.md:103-104`, and
  `Engine/Source/Frame/Collision.cpp:355-359` asserts that no layer's
  `uiCollidesWith` contains its own `uiCategory`.
- Pairs are enumerated as `j = i + 1` (`Collision.cpp:362-364`), so the loop
  never reaches the diagonal. Each layer pair fills zone lists with layer B's
  objects only, and the narrowphase computes each layer-A object's zone range
  itself (`Collision.cpp:71-76`, `:392`, `:766`). If A were the same layer as B,
  the narrowphase walk (`:758-799`) would test each object against itself and
  test every unordered pair twice.
- Result routing is not the blocker: pending results are keyed by (layer,
  object) (`:442`, `:473`), and `CommitCandidate` already writes both sides
  (`:544-545`).
- The broadphase is an 8x8 grid in XY over the cell (`Collision.h:8-9`,
  `Collision.cpp:10-13`), while the narrowphase tests are 3D (`:298`, `:644`).
- Determinism comes from a global sort on (time, layer A, object A, layer B,
  object B) (`:426-429`). The order is total only while each (layer A, object A,
  layer B, object B) appears once.
- Alignment gate: `TestAndCollectPair` drops non-enemy pairs (`:616`) because
  `CanCollide` requires `kuiEnemies` (`Engine/Source/Frame/Alignments.cpp:46`);
  the game has two alignments
  (`Projects/BrokenEngineSandbox/Source/Game.cpp:24-27`). All ship layers share
  one category that collides only with projectiles
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.h:92-93`),
  so the missing case is enemy ships of the same or different types; friendly
  ships never collide under options (a)-(b) unless the alignment rules change.

## Pushers compared with collision

- A pusher is a radial field per entity, `(1 - d²/r²)^power * intensity`,
  measured in 3D and summed
  (`Engine/Source/Frame/Collections/Pushers/PushersUpdate.cpp`), on a single
  `kiPusherZones`-per-axis XY zone grid. Pushers ignore alignment and collection
  and filter only by flags.
- The response is a velocity impulse capped by `ApplyClampedPush`
  (`Pushers.h:31-38`) at half the maximum speed
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.h:46`,
  `Fighters.cpp:656`, `Ships/ShipBehaviours.cpp:581-596`). Its only position
  correction is a 0.001 m X offset from a peer within 0.0001 m in XY
  (`PushersUpdate.cpp:156-160`), and it produces no events or damage. The
  fighter pusher radius is the hitbox row radius times `fPusherRadiusScale`
  (`Ships/ShipHitboxes.cpp:82-83`), a scale below two
  (`Ships/ShipHitboxes.h:33`), so it lies inside the contact distance of two
  such row radii and same-type ships can rest overlapping.
- Collision produces events (`Collision.h:90-100`) that the game turns into
  damage
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisCombat.cpp:134-138`,
  `Fighters/FightersCombat.cpp:160-164`), never separation. It runs after Update
  (`Engine/Source/Frame/FrameBase.cpp:306-317`).

## Open question for the user

What should a same-type collision do?
- Damage events, as a bump that deals damage. The game currently defines no
  ship-collision damage amount.
- Hard separation, meaning ships never interpenetrate.
- Both.

Should it apply to enemies only, which the alignment gate already enforces, or
also to allies?

## Options

### (a) Self-pair mode in the engine

Allow `uiCollidesWith & uiCategory` on one layer and enumerate the diagonal once
with `i < j`. Both rows receive the result through the existing routing.
- Sites: assert `Collision.cpp:355-359`; loop `:362-364`; skip `iOther <= i` in
  `:787-796`; hitbox narrowing in `TestAndCollectPair` (`:657-693`); docs
  `Frame/AGENTS.md:103-104` and `:111-112`; game masks `HealthDamage.h:14-24`;
  own-category handling in each PostCollision. The zone insert (`:392`) already
  inserts only layer B and needs no change.
- Hitbox narrowing: it asserts that the pair is swept and has only one hitbox
  layer (`:662`). A ship/ship pair is neither, because every ship layer sets
  `kHitboxes` and not `kSweptTest` (`ShipHitboxes.h:91`). An enemy pair within
  its row radii therefore fails the assert when the layer-A row is an outline
  row, as every battleship is. When the layer-A row is a sphere row, the pair
  collides on row radii alone, ignoring a layer-B outline (`:657-658`). The
  option must define a contact test for two hitbox rows.
- Determinism and CRC: the sort stays total because each pair is unique. The
  collision scratch is `thread_local` outside the Frame (`Collision.h:157-183`);
  damage outcomes enter the CRC
  (`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:847-852`). Bump
  `Frame::kiVersion` (`Frame.cpp:238`) so replays recorded under the old rules
  are rejected.
- Cost: n²/2 tests per zone for dense fleets. The candidate preallocation of 512
  (`Collision.h:13`) overflows with a `DEBUG_BREAK` (`Collision.cpp:713-718`).
- Risks: moderate. The change reaches the pair enumeration, the narrowphase
  walk, and the hitbox narrowing. The ship types share one category, so a ship
  mask that holds it also pairs different ship types, which meet the same
  assert.

### (b) A second layer view onto the same collection

Register the collection twice with paired categories X and Y that collide with
each other. Two views that both set `kHitboxes` meet the same assert as (a)
(`Collision.cpp:662`) and need the same new contact test in the engine. The
engine can stay unchanged if view Y sets `kSweptTest` instead of `kHitboxes`. An
outline row in X then registers contact only when the other ship's center
enters its outline, because the narrowing treats the other row as a point, so
one of the two mirrored pairs can hit without the other.
- Sites: two `AddLayer` calls per type (pattern `AddShipCollisionLayer`,
  `ShipHitboxes.h:85-95`, called at `FightersCombat.cpp:143`), category bits in
  `uint16_t` (`Collision.h:69-70`), and a layer budget of 16 (`Collision.h:11`).
  All ship types share one category (`CollisionCategory` in `HealthDamage.h`),
  so one shared X/Y pair would also let ships of different types collide;
  same-type-only contact needs either a distinct X/Y pair for each ship type or
  a ship-type filter on a shared pair.
- Determinism: deterministic, but (X,i,Y,j) and (X,j,Y,i) are tested separately.
  With a symmetric contact test both pass, so every contact appears twice and
  the game must read one view. With the swept view Y an outline row's contact
  can appear once or twice, so the game must read both views and count each pair
  once. Either way blasters and missiles must target only X (the
  `uiCollidesWith` of the layer registrations in `BlastersUpdate.cpp` and
  `MissilesUpdate.cpp`). Only the alignment check drops the self pair
  (`Collision.cpp:616`).
- Cost: double the tests, and up to double the candidates and sort length.
- Risks: high. Duplicate-event discipline is spread across every consumer.

### (c) Stronger pushers plus a hard non-penetration resolve

Raise the pusher radius above the contact distance (`ShipHitboxes.h:33`) or
raise the cap (`Fighters.h:46`). Optionally add a deterministic position
projection that runs in Update in index order.
- Sites: game constants and a resolve pass before PreCollision. PreCollision
  registers the collision layer from final positions (`FightersCombat.cpp:143`,
  `ShipHitboxes.h:85-95`), so the resolve must run first. The fighter terrain
  response is at `Fighters.cpp:663-666` for dying rows and `:793` for live ones.
- Determinism: single-threaded per cell, and positions enter the CRC; bump
  `Frame::kiVersion`.
- Cost: O(n·k) per pusher zone.
- Risks: jitter in dense fleets, a residual overlap after one pass, and pushes
  into terrain. It produces no events, and it covers allies and every type.

### (d) Contact query on the Pushers grid

Add a sibling to `ApplyPush` (`PushersUpdate.cpp:111-171`) that returns pushers
within the contact distance, for bump events across every type and both
alignments.
- Sites: `PushersPostRender` carries only `pIds` and `pLifecycleFlags`
  (`Pushers.h:100-101`), so it would need owner, category, and alignment columns
  and a `kiVersion` bump (`Pushers.h:93-94`).
- Determinism: deterministic, because zone lists are filled in index order
  (`PushersUpdate.cpp:54-109`).
- Cost and risks: a second event system outside the global time-of-impact
  ordering.

## Recommendation

- If the answer is damage events between enemies: (a). It is the smallest
  change, keeps one event per pair, and preserves the sort invariant.
- If the answer is hard separation: (c), independently of (a).
- If the answer is both: (a) and (c).
- Reject (b) for its duplicates and (d) for duplicating Collision.

A Plan needs the user's answer to the open question and the scope (enemies only,
or allies too, which needs an alignment-rule change).
