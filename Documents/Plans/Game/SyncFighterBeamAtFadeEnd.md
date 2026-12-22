<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:02:12.307Z","dependsOn":[],"tier":2} -->
# Sync the fighter beam light at the end of its fade

## Context

The render interpolation contract is `Update(N, kfDeltaTime) == Update(N+1, 0)`
(`Engine/Source/RenderInterpolation.h:56-57`): interpolating a full tick from
one committed frame must show what the next committed frame shows. The Fighter
beam line breaks it on the last tick of its fade.

`FightersInterpolate::Update`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp:323-330`)
computes the remaining fade of a held beam light from the shot cooldown, but
calls `SyncFighterBeam` only when `fade` is above zero (line 326). The render
copy starts as a copy of the source frame
(`Engine/Source/RenderInterpolation.cpp:250-251`), and
`AreaLightsInterpolate::Update` changes nothing
(`Engine/Source/Frame/Collections/AreaLights/AreaLightsUpdate.cpp:8-10`). So
when the fade reaches exactly zero, the light keeps the source frame's intensity
and geometry instead of reaching zero.

The values, from the code:

- A shot sets the cooldown to `kFighterBeamCooldown`, 1 s
  (`Fighters.h:48`, `FightersCombat.cpp:216`), and the fade lasts
  `kFighterBeamFadeTime`, 0.5 s (`Fighters.cpp:71`). At the 32 Hz tick rate the
  fade is 16 ticks.
- The committed frame 15 ticks after the shot holds the light at 1/16, or 6.25%,
  of full intensity. Rendering a full tick past it gives a fade of zero, so the
  sync is skipped and the 6.25% stays.
- The next tick's PostRender Update releases the light
  (`Fighters.cpp:584-588`), so frame N+1 shows no beam.

`RenderInterpolation::AdvanceRenderClock` reaches a full tick when it holds the
render clock at the end of its window because the next committed tick has not
arrived (`RenderInterpolation.cpp:57-62`). Every render during that hold draws
the old value, after renders just before it had already faded further.

The effect is small, client-only, and cosmetic: a nearly faded beam line and its
light on the surroundings rise slightly, back to 6.25%, until the next tick
arrives. The simulation, the CRC, and the server are not affected. This was
found by reading the code at commit `930206eff`; nobody has observed it on
screen. The defect predates the analysis session that found it.

## Design

Recommended: remove the `if (fade > zero)` condition, so a held beam light is
synced at every delta, including the end of the fade, where the intensity
becomes zero. `AreaLightsRender.cpp:161` and `:193` multiply the visible and
lighting outputs by that intensity, so zero draws nothing visible.

No clamp on `fade` is recommended, because it cannot be negative while the light
is held. Only a shot creates the light, and the same shot sets the cooldown to
1 s. PostRender Update releases the light once the cooldown is at or below
0.5 s. The lowest cooldown a source frame can have with a held light is
therefore 0.5 s plus one tick, 0.53125 s, and Interpolate Update subtracts at
most one tick. The tick length, 1/32 s, is exact in float, so the lowest `fade`
is exactly zero.

Releasing the light stays with PostRender Update. Releasing it from Interpolate
Update is not recommended: that would move ownership of the handle for no
benefit.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp`

## In scope

- `FightersInterpolate::Update`: the `fade` condition around the
  `SyncFighterBeam` call in the `BT_CLIENT` beam light block.

## Out of scope

- The release of `pBeamAreaLights` in `FightersPostRender::Update`.
- `SyncFighterBeam`, `FireBeam`, the cooldown and fade lengths, and the fade
  curve.
- The render clock and `AreaLights`.
- The Omni heal beam and every other `SyncFighterBeam` caller.
- Any other change in `Fighters.cpp`.

## Acceptance criteria

1. `FightersInterpolate::Update` syncs every held beam light at every delta, and
   at the end of the fade the synced intensity is zero.
2. `FightersPostRender::Update` still releases the light and clears its handle
   under its existing condition.
3. The BrokenEngineSandbox client compiles and links.

## Notes

- Tier 2: the change alters one subsystem's client-only runtime behavior. The
  edited block is inside `BT_CLIENT`, so server code does not change, and there
  is no determinism, CRC, wire, save, replay, layout, threading, or shader
  change.
- The first two criteria are settled by reading the diff. The evidence records
  no live reproduction, and no `/agent-harness` run is needed.
- `Fighters/AGENTS.md` `## Weapon Invariants` already describes the fade and the
  release as they will be, so it needs no edit.
