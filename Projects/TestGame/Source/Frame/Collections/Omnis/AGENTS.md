# Omnis - Armored Shielded Ships

Omnis are the armored, shielded ship type; fleet navigation, flagship identity,
collision dimensions and the other shared ship rules are in
[the shared ship policy](../Ships/AGENTS.md#ship-invariants). The soft terrain
push (`ApplyTerrainPush`) takes no radius and starts `kfPushMargin` below the
Omni's keel.

## Behavior Invariants

- Omnis fire only blasters, at the kept attack target when it is visible, within
  `kfBlasterTargetRange`, and in line of sight (`../Ships/AGENTS.md`
  `## Ship Invariants`), else at the nearest such enemy, one flat shot per
  `kBlasterFireInterval`. The fire request (`ShipFlags::kFireBlaster`) is a
  per-tick PostRender Update output, so a transfer arrival, transfer-locked on
  its first tick, fires nothing that tick.
- A fleet-controlled Omni in its flagship's cell steers by its fleet's stance
  through the fleet tactic it shares with fleet Fighters (`../Ships/AGENTS.md`
  `## Fleet Coordination Invariants`): in escort the tactic gives it no
  destination and it patrols (`../Ships/AGENTS.md`
  `## Fleet Navigation Invariants`): it picks a random point within
  `kfOmniPatrolRadius` of the flagship's previous-frame position in x/y, moves
  it to the point `engine::NavQuerySnapToNavigable` returns for it, keeps it
  only when it then lies `kfOmniPatrolCellInset` inside the cell, else draws
  again next tick, flies to it, and picks another on arrival. A stored point
  stays until arrival even when the flagship moves, or when it lies inside the
  flagship's navigation rectangle, which a path query to that point then leaves
  out (`../Ships/AGENTS.md` `## Ship Invariants`), unless a navigation polygon
  covers it: it is then snapped again, and dropped when that snap passes the
  cell edge (`../Ships/AGENTS.md` `## Fleet Navigation Invariants`). A route
  around a rectangle can still pass the inset and transfer the Omni out. That
  is the Escort behaviour; a squadron the player sets to Patrol Cell (the
  squadron settings in `../Ships/AGENTS.md` `## Ship Invariants`) patrols
  across the cell instead, its picks and its Patrol Together leader in
  `../Ships/AGENTS.md` `## Fleet Navigation Invariants`, under the same inset
  and arrival rules. Weapons free it attacks its kept attack target
  (`../Ships/AGENTS.md` `## Ship Invariants`), routes to it while it is hidden,
  and while it is in line of sight within `kfOmniCirclingDistance` of it in x/y
  circles it clockwise by chasing a point on that circle ahead of itself
  (`OmniCirclingPoint`), with no coordination among Omnis. Outside its
  flagship's cell it keeps the shared fleet navigation.
- A random-spawn Omni chases its kept attack target (`../Ships/AGENTS.md`
  `## Ship Invariants`), picked from itself in 3D, circling it while it is in
  line of sight as a fleet Omni circles its target unless returning to an
  island. A `kTargetFlagship` row (`../Ships/AGENTS.md`) keeps an enemy
  flagship as its kept attack target instead and chases and circles it the same
  way, with no return to an island.
- An Omni enters a cell, by spawn or transfer arrival, with its heading as its
  AI direction and `ShipFlags::kNoAiDirection` set (`../Ships/AGENTS.md`
  `## Ship Invariants`). The first tick outside transfer lock that gives it a
  bearing clears the flag for good: any fleet tick, a flagship chase, or a
  random-spawn tick with a destination. A later random-spawn tick with no
  destination keeps the previous AI direction.

## Fleet Health Invariants

- A fleet-controlled Omni survives combat damage, a harness-injected one
  included: when collision, area, or beam damage takes its armor to 0 or below,
  it holds its armor at 0, sets `ShipFlags::kHealing`, and starts no explosion;
  it still marks itself for transfer when it leaves the cell. A random-spawn
  Omni explodes, and the random-spawn waves replace it. Explicit destruction
  follows the shared destroy-status contract (`../Ships/AGENTS.md`
  `## Ship Invariants`).
- While `kHealing` is set an Omni fires nothing and patrols whatever its
  fleet's stance, in Escort whatever its squadron setting: its navigation reads
  its orders without `kPatrolCell`, which its stored orders keep. Setting
  `kHealing`, and a `kUpdateSquadronOrders` that turns Patrol Cell off, clears
  a Patrol Cell row's stored destination. On a tick outside transfer lock on
  which its flagship is in the cell and it is within `kfOmniPatrolRadius` of
  that flagship in x/y, its armor and its shield each rise by `kfOmniHealRate`
  per second up to `kfOmniArmor` and `kfOmniShield`; both full clears
  `kHealing`, and it fires again in the same tick's Spawn phase. `kHealing`
  carries across a transfer. The shield also keeps its passive regeneration.

## Heal Beam

- The heal beam is client-only and outside the CRC. PostRender Update, after the
  heal step, adds the `pHealBeamAreaLights` area light on a row that healed this
  tick and still heals, and releases it on every other row and tick. That write
  of the client-only Interpolate handle is an exception, like the Fighter beam
  handle (`../Fighters/AGENTS.md`), to the PostRender write of Interpolate
  position under the shared ship policy. Interpolate Update draws the line from
  the flagship's previous-frame position, about one tick behind, to the Omni,
  its brightness pulsing as a pure function of the interpolated time; with no
  flagship in the previous frame the light keeps its last corners until
  PostRender Update releases it.

## State Boundaries

- Shared CRC excludes the server-local client GUID and the local records
  tracking each pusher. Some excluded state still participates in save or
  transfer.
- The simulation keeps `pNextBlasterFireTimes` in [0, `kBlasterFireInterval`],
  which `SpawnBlasters` asserts. `PostRead` rejects out-of-range rows on every
  Frame read.
- The simulation keeps `pTransferLockTimers` in [`-engine::kfDeltaTime`,
  `kTransferLockDuration`]; its countdown can end up to one tick below zero.
  `PostRead` rejects out-of-range rows on every Frame read.
- The simulation writes only finite `pfArmors` and `pfShields`; `PostRead`
  rejects a non-finite one on every Frame read.
- The simulation keeps the Interpolate `pDestroyedTimes` in [0, `kDestroyTime`].
  The Interpolate `PostRead` rejects out-of-range rows on every Frame read.
- `OmnisPostRender::Spawn(SpawnInfo)` is the asserting overload of the engine
  bounds rule (`../../../../../../Engine/Source/Frame/AGENTS.md`): an omni
  outside its cell is a bug, so it asserts instead of refusing and always
  reports success.
