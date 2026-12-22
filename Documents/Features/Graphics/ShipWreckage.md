# Ship Wreckage

Revisit When: ship deaths feel abrupt in playtests, or after
`Documents/Features/Graphics/OceanImpactSplashes.md` lands and gives falling
wreckage a sea to splash into.

## Context

A destroyed spaceship explodes in place and vanishes; nothing outlives it except
a Battleship, whose model stays as a client-only wreck:

- A lethal blaster hit (collision) or missile splash (area damage) calls the
  ship type's `BeginExplosion` (`Fighters/FightersCombat.cpp`,
  `Battleships/BattleshipsCombat.cpp`, and `Omnis/OmnisCombat.cpp` under
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/`). It sets `kDying`
  and starts `pDestroyedTimes` at `kFighterDestroyTime` (`Fighters.h`),
  `kBattleshipDestroyTime` (`Battleships.h`), or an Omni's `kDestroyTime`
  (`Omnis.h`). A Fighter or Battleship also plays the death sound, and a Fighter
  spawns its first explosion.
- While the ship explodes, `FightersPostRender::Update` (`Fighters.cpp`)
  replaces a Fighter's velocity with a knockback away from the damage direction
  at `kfDeathKnockbackSpeed`. The `Spawn` phase hook emits a smaller explosion
  every `kFighterDestroyExplosionInterval` for a Fighter and every
  `kDestroyExplosionInterval` for an Omni; a Battleship's explosions come from
  its wreck (`WrecksPostRender::Spawn`). `FightersRender.cpp` and
  `OmnisRender.cpp` shrink the model by the remaining destroy fraction. A dying
  Battleship holds still and is not shrunk.
- The ship type's `Destroy` phase hook marks the row `kDestroy` once
  `pDestroyedTimes` reaches zero, and the compaction ending the same Destroy
  phase removes it.

No message tells the client about a destruction. The client runs the same
deterministic tick itself, then rolls back and replays a cell whose CRC
mismatches the server's (`Documents/Architecture/GameReconciliation.md`),
marking replayed ticks with `FrameFlags::kRecalculated`
(`Engine/Source/Frame/FrameBase.h`). At both `BeginExplosion` and `Destroy` the
client has the ship's position and its ship type's PostRender `pVecVelocities`,
which is shared PostRender state. By `Destroy` a Fighter's velocity is the
knockback and a Battleship's is zero; the ship's flight velocity was overwritten
on the first exploding tick.

Client-only effect collections (`Puffs`, `PointLights`, `SmokeTrails`, and
others) live in the frame under `BT_CLIENT`, so they roll back and replay with
it. Effects outside the frame, such as GPU particles and audio one-shots, skip
`kRecalculated` ticks instead. `Explosions` is one of these client-only
collections, and spawning one draws only from the random engine its caller
passes (`Engine/Source/Frame/Collections/Explosions/AGENTS.md`).

This feature is a more advanced version of the Battleship wrecks, the Wrecks
collection in `Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/`.

## Design

- **Chunks.** When a ship dies, replace it with a few chunks at its position,
  each with the ship's velocity plus a small random spread and spin. Chunks fall
  under gravity, tumble, and render through the model path the spaceship uses.
- **Smoke.** Each chunk owns a `SmokeTrails` trail synced to its position, the
  way a missile owns its trail (`SynchronizeMissileTrail`).
- **Secondary bursts.** A few small delayed bursts along the chunks' paths,
  built from the client-only explosion children (puffs, point lights, GPU
  particles). Puffs already hold a future start time for delayed effects.
- **Impact.** Each tick traces the chunk's movement with
  `engine::TracePointAgainstTerrain`
  (`Engine/Source/Frame/TerrainCollisionUtils.h`), as falling missiles do. A hit
  at or below z = 0 (the sea test falling missiles use) triggers an ocean splash
  from `OceanImpactSplashes.md`; a hit above it triggers a small explosion from
  the same client-only children. The chunk is then removed.
- **Client-only.** Nothing collides with chunks, the server never sees them, and
  per-client divergence is acceptable: no shared member, wire data, or CRC
  exposure. Chunk randomness comes from a client-only random engine, never the
  frame random engine, so client and server random streams stay in lockstep.

Open choices:

- **Chunk source.** (a) DataPacker pre-splits each ship model into pieces, so
  the wreck matches the ship; (b) a small generic set of scrap models reused for
  every ship. Recommended start: (b), which needs no DataPacker change and
  serves every ship type.
- **Spawn moment and velocity.** At `Destroy`, after the in-place explosion,
  with the knockback velocity; or at `BeginExplosion`, with the flight velocity,
  replacing or shortening the in-place sequence.
- **Storage.** A new client-only frame collection (`/add-collection`) rolls back
  with the frame, so a mispredicted destruction takes its chunks with it. State
  outside the frame must skip `kRecalculated` ticks as audio does, and keeps the
  chunks of a destruction the server later contradicts.
- **Cell boundaries.** An entity's position must lie inside its own cell
  (`Engine/Source/Frame/AGENTS.md` `## Architecture`). A chunk reaching its
  cell's edge is either removed there or transferred to the neighbouring cell; a
  `SmokeTrails` trail never crosses a boundary, so a transferred chunk starts a
  fresh trail.

## Out of scope

- Simulated or colliding debris, and any server-side wreck state.
- 3D volumetric smoke; wreck smoke stays in the existing 2D smoke field.
- Damage visuals before death, which
  `Documents/Features/Graphics/DestructionBuffer.md` owns.

## Notes

- Origin: the user's notes — hand destroyed objects off to be covered in
  explosions and break apart, crash them into the ocean with splash particles,
  split meshes into pieces.
- `Documents/Features/Graphics/FlipbookSpriteAnimations.md` fireball sprites
  could dress the secondary bursts and island impacts.
- `Documents/Features/Graphics/OceanImpactSplashes.md` already lists falling
  wreckage as a splash source.
