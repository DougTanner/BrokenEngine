<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:59:30.529Z","dependsOn":[],"tier":2} -->
# Clear the pending ship focus when the player switches fleets

## Context

When a new ship joins a fleet with no focused member, the client remembers its
ID in `FleetSelection::mPendingFocusMemberGlobalId` and focuses it when its
spawn event arrives. A review suggested clearing that ID on every fleet switch,
which would remove a check. This is a simplification, not a reported bug. All of
it comes from reading `Projects/BrokenEngineSandbox/Source/FleetSelection.cpp`;
nothing was run.

**What happens today.** Both fleet buttons call
`FleetSelection::AutoSelectFirstAliveMember`. It clears the focused member, then
calls `SelectOwnedEntityInFleet` for the first live member, which clears the
pending ID. If the new fleet has no live member, nothing clears the pending ID,
and it still names a ship of the fleet the player left. The next
`FleetSelection::SynchronizeFleets` clears it, because that ship is not in the
focused fleet.

**What that costs.** If the ship's spawn event arrives before that sync,
`ClientSession::ApplyOwnedEntityEvent`
(`Projects/BrokenEngineSandbox/Source/Network/Client/ClientSession.cpp:173`)
asks to focus a ship of another fleet. The return in `SelectOwnedEntityInFleet`
for a member not in the focused fleet exists only for this case:

- `AutoSelectFirstAliveMember` passes a member of the focused fleet.
- `RenderFleetMemberRow` in
  `Projects/BrokenEngineSandbox/Source/Ui/Screens/HudScreen.cpp` passes a row of
  the focused fleet, which `RenderFleetPanel` reads after both fleet buttons.
- `SynchronizeFleets` leaves only a pending member of the focused fleet.

## Design

First confirm by reading the current code that the list above is still complete.
If another caller can pass a member of another fleet, stop and report it.

Then, if the user accepts the change under `## Unresolved decisions`:

1. In `AutoSelectFirstAliveMember`, clear `mPendingFocusMemberGlobalId` beside
   the focused member.
2. In `SelectOwnedEntityInFleet`, delete the member lookup and its not-found
   return. Keep the ASSERT, the clear of the pending ID (the HUD row and the
   spawn event need it), and any return for no focused fleet that is still
   there.

## Unresolved decisions

**May a very rare choice of focused ship change?** Suppose the player leaves
fleet A while its new ship is pending, looks at a fleet with no live ship, and
comes back before the next fleet sync, with fleet A still having no live ship.

- Today the new ship is still remembered and takes focus when it spawns.
- After the change it is forgotten. The next sync focuses the newest ship if it
  is alive, else the first live one. The new ship loses focus only when another
  ship of fleet A comes alive in an earlier sync than it does.

Options:

- Accept (recommended): switching fleets already forgets the pending ship
  whenever either fleet has a live one, so this makes the rule the same every
  time and removes a check.
- Keep today's code: nothing changes, and this Plan closes with no edit.

## Critical files

- `Projects/BrokenEngineSandbox/Source/FleetSelection.cpp`

## In scope

If the user accepts; otherwise no edit:

- `FleetSelection::AutoSelectFirstAliveMember`: the added clear.
- `FleetSelection::SelectOwnedEntityInFleet`: the member lookup and its
  not-found return.

## Out of scope

- `SynchronizeFleets`, including its own clear of a pending member that is not
  in the focused fleet, and `Clear`.
- The return in `SelectOwnedEntityInFleet` for no focused fleet.
- `ClientSession`, the HUD, the server fleet code and tests.

## Acceptance criteria

- The user's answer to `## Unresolved decisions` is recorded.
- If accepted: by reading the change, no pending member outlives a fleet switch,
  every caller of `SelectOwnedEntityInFleet` passes a member of the focused
  fleet, and the BrokenEngineSandbox client builds.

No harness setup is recorded for this timing, so reading settles it.

## Notes

- Tier 2: it changes which ship gets focus in one client subsystem. No
  determinism, wire, save, replay, threading or shader exposure.
- `ClientSession.cpp:173` is from commit 80a761dcb.
