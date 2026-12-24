<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:15:08.905Z","dependsOn":[],"tier":1} -->
# Simplify the client's fleet list sync

## Context

`FleetSelection::SynchronizeFleets`
(`Projects/BrokenEngineSandbox/Source/FleetSelection.cpp:111-248`) still handles
a fleet list that shrinks or changes order. That cannot happen:
`Projects/BrokenEngineSandbox/Source/Network/Server/AGENTS.md:35-37` says fleets
are permanent and a fleet's position in its client's list never shifts. The
function also repeats one fallback and carries a false comment. None of this is
a runtime defect; the cost is code that readers must understand for nothing.

**Why the list never shrinks or reorders.**

- `ServerFleetManager::CreateFleet` only appends
  (`Network/Server/ServerFleetManager.cpp:155`). A destroy request removes a
  member, never a fleet, and never the Battleship (`:238-243`).
- The whole fleet map is replaced or cleared in three places:
  `ServerFleetManager::ResetState` (`ServerFleetManager.cpp:776`),
  `AdoptSaveState` (`Network/Server/ServerFleetSerialization.cpp:397`) and a
  replay fleet record (`Save/GameSaveLoad.cpp:112`).
- A save load, a reset, and a replay start or loop all run `ResetForLoad`
  (`Engine/Source/File/ServerSaveLoad.cpp:42`, `:60`,
  `Engine/Source/File/Replay.cpp:573`), which notifies the client. The client
  drops queued fleet packets (`Engine/Source/Network/Client/Client.cpp:826`) and
  reaches `FleetSelection::Clear` through `ClientSession::OnServerLoad`
  (`Network/Client/ClientSession.cpp:196`) before it handles later game packets
  (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:471-478`).
- Replay records after the start record only add fleets, because a load
  discards a running recording.
- Leaving a session clears the selection through `Game::ResetGameState`
  (`Game.cpp:201`).

**What is dead or repeated in `FleetSelection.cpp`.**

- The fleet GUID re-anchor (`:123`, `:128`, `:167-171`): a kept index always
  names the same fleet.
- The upper index clamp (`:173-176`): the list never gets shorter.
- The `else` for no focused fleet (`:235-241`): it runs only on an empty list,
  and `Clear` has already reset that focus and those toggles.
- `!pFleet->members.empty()` (`:210`): every fleet keeps its Battleship.
- The null test in `AutoSelectFirstAliveMember` (`:42`): both callers have just
  moved the index inside the list.
- The null return in `SelectOwnedEntityInFleet` (`:91-94`): its callers are
  `AutoSelectFirstAliveMember`, a HUD row of the focused fleet, and a spawn event
  matching the pending member, which is set only with a focused fleet.
- The search for a live remembered member (`:142-158`): the block at `:221-233`
  already replaces a dead focused member with the first live one.
- The heap comment and suppression (`:115-116`). The comment is false: the log
  call formats into fixed buffers and the rest moves a vector or assigns plain
  values. The suppression does nothing, because `GameBase::ClientUpdate` already
  suppresses around `PollAndDrain`, the only path here
  (`Engine/Source/GameBase.cpp:290-295`).

## Design

Recommended, all in `FleetSelection.cpp`:

1. Delete the re-anchor with its GUID local, the upper clamp, the `else`, the
   `members.empty()` test, the two null tests, and the heap comment with its
   suppression.
2. In the restore block, focus the remembered ship when its ID is in the
   fleet's members, alive or not; otherwise focus the flagship. Reword the
   comment at `:132-133` to match: a ship missing from the fleet falls back to
   the flagship here, and the liveness check below replaces a dead one.

Step 2 gives the same final focus in every case. The flagship is always the
first member (`ServerFleetManager.cpp:152-159`) and new members are appended, so
when the remembered ship is dead and the flagship lives, the first live member
is the flagship. Both choices finish inside the one call, before the camera
cell is set, so no frame sees a difference. Only a hand-edited save whose
Battleship is not first in its list could differ.

These look similar but are needed, so keep them:

- The index check at `:124`: the index is -1 after `Clear`.
- The focused-fleet check at `:187`: a client with no fleet that joins during
  playback receives an empty sync (`ServerFleetManager.cpp:584-603`, `:633`).
- `:189-192`: a destroyed member leaves its fleet.
- The not-found return at `:98-101`: the pending member can belong to a fleet
  that no longer has focus.
- The rule that a longer list focuses the newest fleet (`:178-183`).
- The null return in `FocusedFleet`, and all of `Clear`.

## Critical files

- `Projects/BrokenEngineSandbox/Source/FleetSelection.cpp`

## In scope

- `FleetSelection::SynchronizeFleets`: the pieces named in `## Design`.
- `FleetSelection::AutoSelectFirstAliveMember`: the null test.
- `FleetSelection::SelectOwnedEntityInFleet`: the null return at `:91-94`.

## Out of scope

- Everything `## Design` lists to keep.
- `FleetSelection.h`, the HUD, the map and the hold pick.
- The server fleet code and the fleet sync message.
- New assertions for the removed cases, and tests.

## Acceptance criteria

- `SynchronizeFleets` has no fleet GUID re-anchor, no upper clamp, no branch for
  a missing focused fleet, and no allocation suppression.
- By reading the change, the final focused fleet, focused member, pending member
  and camera cell match today's for: a first sync with the remembered ship
  alive, dead, or absent, each with the flagship alive and dead; a sync that
  adds a fleet; a sync that adds or removes a member; and an empty sync.
- The BrokenEngineSandbox client builds.

## Notes

- Tier 1: local, behavior-preserving, client-only code with no signature change.
  No determinism, wire, save, replay, threading or shader exposure.
- `Documents/Plans/Game/CancelHoldPickWhenMapCloses.md` cites the hold-pick clear
  in `FleetSelection::Clear` by line number. This change moves that line but not
  its behavior, and neither Plan needs the other first.
- Paths without a leading `Engine/` or `Projects/` are relative to
  `Projects/BrokenEngineSandbox/Source/`. Line numbers are from commit 1057c998d.
