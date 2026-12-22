<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:13:19.232Z","dependsOn":[],"tier":2} -->
# Remove the unused mines pusher flag

## Context

`engine::PusherFlags::kTypeMines`
(`Engine/Source/Frame/Collections/Pushers/Pushers.h:27`) names a mine, which is
a game concept. `Engine/Source/AGENTS.md` `## Hub Conventions` forbids an
engine-owned enum value or signature from naming a game-only concept unless a
leaf document records deliberate ownership, and
`Engine/Source/Frame/Collections/Pushers/AGENTS.md` records none.

No code sets the flag. Every `PushersInterpolate::Sync` call (Fighters,
Battleships, and Omnis) takes its flags from `ShipPusherFlags`
(`Ships/ShipBehaviours.cpp:572-579`), which returns only `kTypeDefault` and
`kTypeObstacle`. The flag appears only in exclusion masks, where it filters out
nothing:

- the `excludeFlags` default of `PushersInterpolate::ApplyPush`
  (`Pushers.h:75`);
- the `excludeFlags` default of `ApplyPusherPush`
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.h:134`),
  which the Battleship and Omni calls use;
- the mask the Fighter call passes
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp:662`).

This was confirmed at commit `e0a538d43`. The private projects Coretide and
CoretideSurvivors had no `Source` folder then, so their use of the flag is
unverified. The flag predates the analysis session that found it.

## Design

First search the whole checkout for `kTypeMines`, naming the
`Projects/Coretide/` and `Projects/CoretideSurvivors/` paths explicitly because
they are gitignored. If anything there uses the flag, or a pusher anywhere sets
it, stop and report that before editing, without copying private content into
this repository.

Otherwise, recommended:

- Delete the `kTypeMines` enumerator and keep the value of `kTypeObstacle`, so
  stored flag bytes keep their meaning.
- Delete both mask defaults of `PushersInterpolate::ApplyPush`. Its only caller,
  `ApplyPusherPush`, already passes both masks, and the include default cannot
  stay once the parameter after it has none.
- Change the `excludeFlags` default of `ApplyPusherPush` to an empty mask, so
  the Battleship and Omni calls stay as they are.
- Pass only `kTypeObstacle` from the Fighter call.

Moving the flag into game code was considered and is not recommended: it would
keep a filter that nothing needs.

## Critical files

- `Engine/Source/Frame/Collections/Pushers/Pushers.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp`

## In scope

- `Pushers.h`: the `kTypeMines` enumerator and the two default arguments in the
  `PushersInterpolate::ApplyPush` declaration.
- `ShipBehaviours.h`: the `excludeFlags` default argument in the
  `ApplyPusherPush` declaration.
- `Fighters.cpp`: the exclusion mask in the `ApplyPusherPush` call in
  `FightersPostRender::Update`.

## Out of scope

- The include and exclude mask mechanism, `kTypeNone`, `kTypeDefault`, and
  `kTypeObstacle`.
- The Battleship and Omni `ApplyPusherPush` calls.
- Any new pusher category or replacement flag.

## Acceptance criteria

1. A search of the checkout, including the gitignored private projects, finds
   `kTypeMines` in no C++ source.
2. `kTypeObstacle` keeps its value, and Fighters still exclude it.
3. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 2: behavior is unchanged, but the change edits an engine enum and two
  public signatures, which Tier 1 excludes.
- Pusher forces feed the CRC-checked simulation. The result stays bit-identical
  because no row carries the removed bit during a query: each owner's `Sync`
  rewrites the flags every tick before `SetupZones` and the queries, which also
  covers a bit written through the agent frame-edit command.
- No layout, wire, save, or replay format change, and no push behavior change,
  so `PushersInterpolate::kiVersion` needs no bump.
- No live `/agent-harness` run is needed.
