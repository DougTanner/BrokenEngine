<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:41:06.899Z","dependsOn":[],"tier":2} -->
# Reject ship lock and grace timers no simulation write produces

## Context

A grid save is a trust boundary: `Engine/Source/File/AGENTS.md` `## Grid Saves`
requires the reader to reject bad adopted values. Two saved ship timers have no
check, so a damaged save loads and can disable a ship for good. All paths below
are under `Projects/BrokenEngineSandbox/Source/Frame/`.

- **Transfer lock** (`OmnisPostRender::pTransferLockTimers`).
  `OmnisPostRender::Update` subtracts one tick while the timer is above zero,
  and skips navigation, target acquisition, and acceleration on those ticks
  (`Collections/Omnis/OmnisUpdate.cpp:273-277`).
- **Arrival grace** (`pArrivalGracePeriods` of all three ship types). Each
  Update stores `max(0, previous - tick)`
  (`Collections/Fighters/Fighters.cpp:562`,
  `Collections/Battleships/Battleships.cpp:395`, `OmnisUpdate.cpp:247`). While
  it is above zero, enemies skip the row in `ForEachEnemyShip`
  (`Collections/Ships/ShipQueries.h:60`), and a Fighter or Battleship skips its
  own steering (`Fighters.cpp:596`, `Battleships.cpp:423`) and firing
  (`FightersCombat.cpp:204`, `BattleshipsCombat.cpp:177`).

Positive infinity never counts down. Neither does a huge finite value: from
2^20 seconds up, one tick (1/32 s) is less than half the float spacing, so the
subtraction returns the same value. NaN and negative values do no harm in
either countdown, but no simulation write produces NaN.

The columns are read as raw bytes. Neither `ValidateShipPostRenderPostRead`
(`Collections/Ships/ShipBehaviours.h:182-215`) nor any of the three PostRender
`PostRead` functions looks at them, and `operator>>` for `Frame`
(`Frame.cpp:874-892`) has no other check on them.

What the simulation can store, checked at every write:

- Arrival grace: a spawn stores 0 or `kArrivalGracePeriod` (`HealthDamage.h:9`),
  and each tick clamps at zero, so the range is `[0, kArrivalGracePeriod]`.
- Transfer lock: a spawn stores 0, and a transfer stores the 1 second literal
  at `Collections/Omnis/OmnisNavigation.cpp:38`. The countdown has no clamp, so
  its last step can end below zero by less than one tick. At the current 32 Hz
  rate the tick is exact in float and the countdown ends on exactly zero, but
  the rate is a tuning value.

The problem was found by reading the code at commit `da43e050d`. It predates
the analysis session that found it, and no damaged save was loaded.

## Design

Recommended, following the existing `IsBlasterFireTimeInRange` pattern, with
each check written as one range test so NaN and both infinities fail it:

- Add a shared arrival-grace predicate to `ShipBehaviours.h`, accepting
  `[0, kArrivalGracePeriod]`, and throw from `ValidateShipPostRenderPostRead`
  when a row fails it. One check there covers all three types.
- Name the transfer lock duration as a constant in `Omnis.h` and use it at
  `OmnisNavigation.cpp:38`. Add a predicate to `OmnisPostRender` accepting
  `[-engine::kfDeltaTime, that duration]`, and throw from
  `OmnisPostRender::PostRead` when a row fails it. The lower bound keeps valid
  saves loadable at a tick rate whose tick is not exact in float.
- Refuse the same out-of-range values in `inject_payload`. Its ship spawn
  entries take `arrivalGracePeriod` and `transferLockTimer` with only a finite
  check, so without this the harness could create a row that loading the
  server's own save, or a subscribing client's full-frame read, then rejects.
  Reuse the two predicates and the existing `'<field>' is out of range` error.

Reject only; never clamp or replace the value.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/Omnis.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisNavigation.cpp`
- `Projects/BrokenEngineSandbox/Source/Agent/Commands/ServerSimulationHarnessRigs.cpp`

## In scope

- `ShipBehaviours.h`: the arrival-grace predicate, the check in
  `ValidateShipPostRenderPostRead`, its comment, and the include it needs.
- `Omnis.h`: the transfer lock constant and predicate, the check in
  `OmnisPostRender::PostRead`, and its comment.
- `OmnisNavigation.cpp`: the `transferLockTimer` literal in
  `OmnisPostRender::Transfer`.
- `ServerSimulationHarnessRigs.cpp`: the `kSpawnFighter`, `kSpawnOmni`, and
  `kSpawnBattleship` entry checks.
- The text that lists these checks: the shared `PostRead` bullet in
  `Collections/Ships/AGENTS.md`, `## State Boundaries` in
  `Collections/Omnis/AGENTS.md`, and the `inject_payload` failure list in
  `Projects/BrokenEngineSandbox/Documents/AgentHarness/commands-server.md`.

## Out of scope

- The countdowns themselves, the lock and grace durations, and what each skips.
- `IsAdoptableStatusChange` and server-to-client payload checks: the client
  trusts that data.
- Any version bump: the saved bytes and the simulation results do not change.
- Other unchecked timers, such as `pShieldCooldowns` and `pCellChangeTimers`.
  If the executing session finds that one has the same consequence (a loaded
  value that disables a ship for good), it reports it rather than adding it.

## Acceptance criteria

1. A Frame read fails when any ship row's arrival grace is NaN, infinite,
   negative, or above `kArrivalGracePeriod`.
2. A Frame read fails when an Omni row's transfer lock is NaN, infinite, more
   than one tick below zero, or above the transfer lock duration.
3. A failed load leaves the running game unchanged, as the existing `PostRead`
   failures do.
4. Fresh, newly transferred, partly counted down, and expired rows still load.
5. `inject_payload` refuses the same out-of-range values and still accepts the
   documented edge-coast entry (`"transferLockTimer":1`).
6. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 2: it tightens checks at an existing boundary, with the format and trust
  unchanged. It changes no CRC, wire, layout, or threading behavior.
- Reading the diff settles the NaN and infinity cases. For the finite cases,
  `/agent-harness` `edit_frame` commits through the save reader's checks, so an
  edit writing `1000000000` to each column must return `ok:false` with the
  frame unchanged, and an edit writing `0.5` must succeed. For criterion 4,
  save and load a grid soon after an edge-coast Omni has transferred. These are
  proposed checks; the evidence records no earlier run.
- No unit tests.
