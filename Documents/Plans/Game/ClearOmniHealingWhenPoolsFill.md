<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:48:23.538Z","dependsOn":[],"tier":3} -->
# Clear Omni healing on the tick its pools fill

## Context

A fleet Omni whose armor reaches zero sets `ShipFlags::kHealing` and holds its
fire until its armor and shield are both full.
`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/AGENTS.md`
`## Fleet Health Invariants` says that both pools being full clears the flag,
and that the Omni fires again in the same tick's Spawn phase. The code can miss
that tick.

In `OmnisPostRender::Update` (`Collections/Omnis/OmnisUpdate.cpp`; the paths
below are also under `Projects/BrokenEngineSandbox/Source/Frame/`):

1. The heal step adds `kfOmniHealRate` to both pools and tests whether both are
   full (`:355-364`).
2. The client keeps or releases the heal beam from that result (`:368-378`).
3. Only then does `RegenerateShield` add the passive shield regeneration
   (`:383`).

When step 3 supplies the last of the shield, the tick ends with both pools full
and `kHealing` still set, and the client keeps the heal beam. At the current
tuning each step adds 0.15625 per tick, so this happens when the armor is full
after step 1, the shield cooldown is over, and the shield started the tick more
than 0.15625 but no more than 0.3125 short. One way to get there: armor and
shield both reach zero, no more damage lands, and the Omni spends one of the
next ticks outside `kfOmniPatrolRadius`, so it heals actively on 191 of 192
ticks. On tick 192 the shield is 49.84375 at the test and 50 after step 3.

What it costs:

- With no new damage, the flag clears on the next tick on which the Omni heals:
  within the radius of a flagship in its cell, and outside transfer lock. That
  is usually one tick (1/32 s) late, and longer if the Omni has left the radius
  or entered transfer lock.
- Damage lands after Update in the same tick
  (`Engine/Source/Frame/FrameBase.cpp:302-316`). If the Omni is hit on the
  missed tick, or before its next heal step, the next test sees a shield that
  is no longer full. One blaster hit removes 6 (`kfBlasterDamage`), and both
  sources together restore 10 per second, so one hit holds fire about 0.6 s
  longer, and further hits extend that. Had the flag cleared on time, the same
  hit would not have stopped the Omni firing, because only zero armor sets
  `kHealing` again (`Collections/Omnis/OmnisCombat.cpp:104-119`).
- While the flag is set, `SpawnBlasters` skips the row before it advances the
  fire timer (`OmnisCombat.cpp:226-235`).

Found by reading the code at commit `da43e050d`; the defect predates the
analysis session that found it. How often it happens in play was not observed,
and nothing was run in the game.

## Design

Recommended: move the existing `RegenerateShield` call to just before the
`bHealing` line. Both sources have then been added when the test runs, and the
beam code below it already follows the flag. The call stays unconditional, so
an Omni that is not healing, is outside the radius, or is transfer-locked
regenerates as before. Nothing between the two positions reads the shield except
the heal step. Moving the call is preferred over splitting the heal block to
put it between the active increments and the test: the sum is the same, with
fewer lines changed.

The comment above the old position describes shield regeneration and pushes
together. Split it so each part stays with its code.

The flag feeds the frame CRC, so raise the base literal of `Frame::kiVersion`
(`Frame.cpp:224`), as `Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md`
`## Invariants` requires. Existing saves and replays are then rejected, and a
client and server must both have the new version to connect. That is the price
of the fix, and the root `AGENTS.md` no-compatibility rule accepts it.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`

## In scope

- `OmnisPostRender::Update`: the position of the `RegenerateShield` call
  relative to the heal step, and the comments on those lines.
- The base literal of `Frame::kiVersion`.

## Out of scope

- `RegenerateShield` itself, and the Fighter and Battleship code.
- The heal and regeneration rates, the shield cooldown, and the patrol radius.
- When `kHealing` is set, damage order, and the fire guard in `SpawnBlasters`.
- The heal step's radius and transfer lock conditions. An Omni whose shield is
  filled by passive regeneration alone, outside the radius, still waits to
  return, as the documented contract says.
- `Collections/Omnis/AGENTS.md`: it already describes the fixed behavior.

## Acceptance criteria

1. On a tick on which a healing Omni is within the radius and outside transfer
   lock, `kHealing` clears if active healing plus passive regeneration leave
   both pools full. `SpawnBlasters` can then fire in that same tick.
2. On a client, the heal beam is released on that same tick.
3. Passive regeneration still runs once per tick for every Omni row, whether or
   not it heals, is in the radius, or is transfer-locked.
4. The `Frame::kiVersion` base is raised once.
5. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 3: the change alters simulation results covered by the frame CRC, and
  the save and replay version. It changes no data layout, wire format,
  threading, or random draw order inside Update.
- Reading the diff settles criteria 2 to 4. For criterion 1, a proposed
  `/agent-harness` check on the server:
  1. Pause with a fleet Omni well inside the radius of its flagship, outside
     transfer lock, and with no enemies in the cell.
  2. With one `edit_frame`, write `pfArmors` 25, `pfShields` 49.75,
     `pShieldCooldowns` 0, and `pFlags` as read plus `kHealing` (2).
  3. Advance exactly one tick, using `pause_at_tick`, and use `read_frame` on
     the row.

  The shield must read 50 with the `kHealing` bit clear. The current code
  should leave the bit set. The evidence records no earlier run of this setup.
- No unit tests.
