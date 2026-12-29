<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:50:16.966Z","dependsOn":["Documents/Plans/Engine/ProvePlayersWithKeyFile.md"],"tier":3} -->
# Give every player on a server a unique name

## Context

Two players on one server can have the same in-game name. No code compares one
player's name with another's: `Server::ClientSetPlayerName` checks only the
form, and `Server::ServicePendingPlayerNames` saves it
(`Engine/Source/Network/Server/Server.cpp`).

What the code does today:

- A player can change the name at any time while connected, through the button
  beside the chat box (`Engine/Source/Ui/Screens/ChatScreen.cpp`).
- `IsValidPlayerName` (`Engine/Source/Network/ChatText.cpp`) allows 1 to
  `kiMaxNameBytes` plain keyboard characters, with no space at either end and no
  double space. Hidden characters are therefore already impossible.
- The server saves one `PlayerName-<player ID>.bin` per player in its data
  folder, loads it at login (`LoadPlayerName`), and never deletes it.
- Names are shown only at the front of chat lines. A player without a name shows
  as `Player N`, where N is the connection number, which restarts with the
  server (`Server::ClientChat`).
- Names are not in the simulation, the CRC or the world save.

The prerequisite Plan computes the player ID from a secret key file, so an ID
stands for one proven player. Names saved before that belong to IDs that nobody
can hold any more.

### What the user decided

The user's own words:

- "No login name, players can just edit their in-game name any time, but every
  name should be unique (and LOOK unique so no hidden characters), a name no
  longer in use can be taken by someone else"
- On when a name becomes free: "don't auto-free names, I don't want players
  logging in and finding their name yoinked"
- On which names count as looking the same: "Make no changes from current setup"

The asking agent's reading, shown to the user, who did not object: only exact
matches are blocked, so `Bob` and `bob` can both exist. Names are unique per
server.

Settled by the agent that asked, shown to the user, and not objected to:

- On a taken name the player keeps the current name and sees
  "That name is taken" in chat.
- Names saved under IDs from before the key login are cleared once, since nobody
  can claim or free them.

So only the holder changing it frees a name, and then at once. A name stays held
while its player is offline.

## Design

Everything in this section is the author's recommendation.

- At server start, read every `PlayerName-*.bin` in the server's data folder
  into a list in memory of name and holder ID, with the same checks
  `LoadPlayerName` makes. This list needs no file of its own. A file that fails
  the checks holds no name; log it, as today.
- Compare in `Server::ServicePendingPlayerNames`, just before the file write,
  not in `Server::ClientSetPlayerName`. A name can wait there for
  `kPlayerNameSaveCooldown`, and two players can ask for the same one in that
  time. The first one saved gets it.
- When another ID holds the name, write nothing, send the unchanged name with
  `SendPlayerName`, and send that one player a `ServerChatMessage` with
  "That name is taken". Both message types exist, so the wire format does not
  change.
- When the write succeeds, free the old name and record the new one. When it
  fails, the list stays as it was.
- Raise `PlayerNameFile::kiVersion`, which clears the old names by refusing
  their files. No code deletes files.

## Unresolved decisions

Ask the user both before any code changes.

1. May a player choose a name equal to the automatic form, such as `Player 5`?
   - Allow it: no new rule. But that name then looks exactly like the unnamed
     player whose connection number is 5.
   - Refuse `Player ` followed only by digits: closes the one way two players
     can still look the same in chat. It adds one small rule to the allowed
     names, and the user said to make no changes to the current setup.

   Recommendation: refuse it, and show the same "That name is taken" message.
   The user's "every name should be unique (and LOOK unique ...)" speaks for it.
   The refusal belongs in the taken-name check, because a name that fails
   `IsValidPlayerName` counts as corrupt data and moves the player toward a
   disconnect.
2. Are names saved between the key login and this change also cleared?
   - Clear them too, through the one version raise. Simple, and no two saved
     names can clash. A tester who set a name in that time must set it again
     once.
   - Keep them. The files do not show whether an ID came from a key, so the
     older names would also stay and be locked forever, and two testers who
     already share a name would need a rule for who keeps it.

   Recommendation: clear them all once.

## Critical files

- `Engine/Source/Network/Server/Server.cpp`
- `Engine/Source/Network/Server/Server.h`
- `Engine/Source/Network/Server/AGENTS.md`

## In scope

- The list of held names in `Server`, filled at server start.
- The taken-name check and its answer in `Server::ServicePendingPlayerNames`.
- `PlayerNameFile::kiVersion`.
- The rule for the automatic form, as the user answers question 1.
- The display-name bullet in `Engine/Source/Network/Server/AGENTS.md`, and the
  `kClientSetPlayerName` row in `Documents/Architecture/Network.md` if its
  outcome text becomes wrong.

## Out of scope

- Any change to the allowed characters, and any rule for look-alike names or for
  upper and lower case.
- Freeing a name after a time, on disconnect, or by a server owner.
- Names that are unique across servers.
- A name question at first start, a new name dialog, or translated text for the
  refusal.
- The login and the player ID.

## Acceptance criteria

1. While player A holds a name, online or offline, player B asking for exactly
   that name keeps the current name and sees "That name is taken" in chat. A's
   name is unchanged.
2. After A changes to another name, B can take the old one at once.
3. The held names survive a server restart: B is still refused, and A still has
   the name after logging in again.
4. `Bob` and `bob` can both be held.
5. A name file from before the change gives no name and blocks nobody.
6. The automatic form behaves as the user answered in question 1.

Check these with `/agent-harness`. Windows allows one client per session, so run
A and then B with separate app-data roots against one server. No recorded
harness run shows today's duplicate names; the fault is known from the code.
Settle two requests in the same update by reading the code.

## Notes

- Tier 3. The trigger in `.agents/references/risk-tiers.md` is save
  compatibility: raising `PlayerNameFile::kiVersion` makes the server refuse
  existing name files.
- No protocol, frame, replay or CRC exposure.
