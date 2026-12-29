<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:49:57.080Z","dependsOn":[],"tier":3} -->
# Limit how many new players can add fleets to the world

## Context

Any client can become a new player as often as it likes, and each new player
adds a fleet that stays forever.

- `ServerFleetManager::OnClientConnected`
  (`Projects/TestGame/Source/Network/Server/ServerFleetManager.cpp`) calls
  `CreateFleet` for every player ID that has no fleet. The fleet starts with a
  Battleship in the origin cell.
- `ServerFleetManager::OnClientDisconnected` leaves the fleet in `mFleets`, its
  ships keep running, and it is written to the world save.
  `Projects/TestGame/Source/Network/Server/AGENTS.md` `## State Ownership` says
  that fleets are permanent.
- `Server::ClientHello` (`Engine/Source/Network/Server/Server.cpp`) sets no
  limit on new IDs. A login by secret key file, which is planned separately,
  does not change this, because a client can make any number of keys.

A small program that connects in a loop, each time as a new player, therefore
fills the origin cell and the save. This was found by reading the code; no such
program was run. It is harmless among invited testers on a local network. It
matters before the server is open to the public. The gap existed before the
login work and is not part of it.

The user has made no decision about this. They have decided that players have no
login name and that a player can lose the account with the key file, so new
players must stay easy to create.

## Design

Nothing is built until the user has chosen. After that, implement the chosen
option in the smallest form, following the code-placement rule in
`.agents/references/cpp-conventions.md`: how a connection is refused belongs to
the engine, and what a new player receives belongs to the game.

## Unresolved decisions

How should the server limit new players?

- A. A limit per network address, for example a number of new fleets per address
  and day, counted in memory. Players do nothing and see nothing in normal use.
  People behind one shared address share the limit, a restart clears the count,
  and someone with many addresses gets around it.
- B. Invitations. The server owner decides who may join. The strongest choice,
  but it needs a list or codes, a tool for the owner, and a step for each
  player.
- C. Remove fleets whose player has been away for a long time. This cleans the
  world and the save, but does not stop a fast fill. It also ends the rule that
  fleets are permanent, and a player could return to find the fleet gone.
- D. A limit on the total number of fleets in the world. The simplest, but one
  attacker can use it up and lock every new player out.

Recommendation: A. It is the smallest option that stops one computer from
filling the world and costs honest players nothing. If the user picks it, also
ask for the number and the period, and what the refused player should read.
Returning players, who already have a fleet, must never be refused.

## Critical files

- `Projects/TestGame/Source/Network/Server/ServerFleetManager.cpp`
- `Projects/TestGame/Source/Network/Server/ServerFleetManager.h`
- `Projects/TestGame/Source/Network/Server/ServerClientManager.cpp`
- `Engine/Source/Network/Server/Server.cpp`

## In scope

- Asking the user the question above. Until the user answers, the realized
  change is empty.
- After the answer, only the chosen limit: the point where a new player's first
  fleet is created (`ServerClientManager::NewClients`,
  `ServerFleetManager::OnClientConnected`), the refusal in the login code of
  `Server.cpp` if the option needs one, and the matching `AGENTS.md` text.

## Out of scope

- How a player proves who they are, and encryption.
- A time limit for connections that never log in.
- The 64-connection limit, and how many connections one address may hold.
- `kiMaximumFleetsPerClient` and other limits on one existing player.
- Bans, moderation tools and hosting a public server.

## Acceptance criteria

1. The user's choice is recorded, quoting their reply, before any code changes.
2. A client that connects again and again as a new player stops adding fleets at
   the chosen limit, and a Release server keeps running normally.
3. A player who already has a fleet can always log in and gets the same ships.

For criterion 2, use `/agent-harness` and connect repeatedly, each time with an
empty app-data root. No recorded run shows the fault, so record one before the
change: the number of fleets grows with each connection.

## Notes

- Tier 3. The trigger in `.agents/references/risk-tiers.md` is that the likely
  options span the engine's login and the game's fleets, two independently owned
  subsystems. Option C also changes a rule about saved state. Classify again
  once the user has chosen.
- Fleet creation draws random numbers from serialized fleet state, so a refused
  player must not consume a draw.
