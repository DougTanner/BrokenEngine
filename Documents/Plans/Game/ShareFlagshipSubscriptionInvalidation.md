<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:13:08.115Z","dependsOn":[],"tier":2} -->
# Use one helper to invalidate the flagship subscription

## Context

When the flagship changes, the client must clear the camera's subscription
anchor and the cached visible neighbor count.
`InvalidateFlagshipSubscriptionIfChanged` (`FleetSelection.cpp:12-19`) does
this, but it is file-local, so `ClientSession::ApplyOwnedEntityEvent` repeats
the same comparison and both writes in its death branch
(`ClientSession.cpp:149-154`) and its assignment branch
(`ClientSession.cpp:170-174`). A change to the invalidation must
therefore be made in three places, against the reuse rule in
`.agents/references/cpp-conventions.md`. There is no wrong behavior today.

## Design

Recommended: declare the helper in `FleetSelection.h`, remove its `static`, and
make it return whether the flagship changed.

- Death branch: call it, and reset the client cell to origin only when it
  returns true. The writes may run before the reset, because clearing the anchor
  does not read the client cell.
- Assignment branch and the existing `FleetSelection.cpp` callers: call it and
  ignore the result.

Do not rely on `GameBase::SetClientGridCoordinate` to clear the neighbor count:
it returns early while the client cell is pinned.

Tier 2 trigger: a helper becomes visible outside its file, which Tier 1
excludes. Runtime behavior does not change.

## Critical files

- `Projects/BrokenEngineSandbox/Source/FleetSelection.h`
- `Projects/BrokenEngineSandbox/Source/FleetSelection.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Client/ClientSession.cpp`

## In scope

- `InvalidateFlagshipSubscriptionIfChanged`: its declaration, linkage, and
  return value.
- The two flagship-change blocks in `ClientSession::ApplyOwnedEntityEvent`.

## Out of scope

- The position and order of every `UpdateDesiredCoordinates` call.
- `ClientSession::OnServerLoad`, `Game::ResetGameState`, and `Camera`.

## Acceptance criteria

1. The comparison and the two writes exist only in the helper.
2. A flagship death still resets the client cell to origin; an assignment that
   changes the flagship still does not.
3. Both `UpdateDesiredCoordinates` calls that follow the replaced blocks stay
   where they are.
4. The client builds.

## Notes

- The diff and the build settle the change; no `/agent-harness` run is needed.
