# Limit How Many New Players Can Add Fleets to the World

This is an Investigation, not a Plan. It keeps an open problem, the options for
it, and the facts already checked, for when the project takes up protection
against bots. Code facts are as of commit `63a5c4d76`; read the named functions
again before relying on them.

## Decision so far

On 2026-12-29 the user was asked how the server should limit new players, and
answered: "Reject for now, anti-botting is a whole can of worms we won't tackle
for now (move to /Investigations/ for the future)".

No option below was chosen, and nothing was built. The gap stays open.

Two earlier decisions bound any answer. The user decided that players have no
login name. The agent that planned the key-file login settled that a lost key
file without a copy is a lost account; the user was shown this and did not
object. New players must therefore stay easy to create.

## Problem

Any client can become a new player as often as it likes, and each new player
adds a fleet that stays forever.

- `Server::ClientHello` (`Engine/Source/Network/Server/Server.cpp`) accepts any
  nonzero player ID that no connected client holds, and makes an ID for a client
  that sends none. It sets no limit on new IDs.
- `ServerSession::AfterNetworkPoll` then runs `ServerClientManager::NewClients`,
  and `ServerFleetManager::OnClientConnected` creates a fleet for an ID that has
  none, except during replay playback. The fleet starts with a Battleship in the
  origin cell. These are under `Projects/TestGame/Source/Network/Server/`.
- `ServerFleetManager::OnClientDisconnected` keeps the fleet. Its ships keep
  running and it is written to the world save. `AGENTS.md` in that directory,
  `## State Ownership`, says that fleets are permanent; no recorded reason for
  the rule was found.

A small program that connects in a loop, each time as a new player, would
therefore add fleets without end. This was found by reading the code; no such
program was run.

What such a flood costs:

- Processor time and save size both grow with the fleets. The server simulates
  every cell that holds an owned ship
  (`ServerSessionBase::AddOwnedEntityCoordinates`,
  `Engine/Source/Network/Server/ServerSessionBase.cpp`), whether or not its
  owner is connected.
- The fleets do not pile up in the origin cell for good. By default a fleet
  leaves after idling for up to `kfMaximumNavigationDelaySeconds`, or longer
  when a drawn direction is blocked, and its navigation never returns there
  (`ServerFleetManager::TickFleetTimers`).
- While the origin cell is too crowded to hold a clear spawn point, no
  Battleship or Omni of any player can spawn or respawn
  (`ServerFleetManager::SpawnFleetMember`).

It is harmless among invited testers on a local network, and matters before a
server is open to the public. No public server is recorded: the client reaches
only its own computer or the local network.

## Facts that shape any solution

- **There are two creation paths.** `OnClientConnected` is not the only place
  that makes a first fleet. `ServerFleetManager::ProcessCreateFleetRequests`
  also makes one for a connected client without a fleet, because its
  `kiMaximumFleetsPerClient` test looks only at owners already in `mFleets`. A
  limit placed only in `NewClients` or `OnClientConnected` is bypassed by one
  create-fleet request. Refusing the player at login closes both paths.
- **A refusal at login already works end to end.** `Server::RejectHello` sends a
  text of up to 255 characters and closes the connection, and the client shows
  that text (`Engine/Source/Network/Client/ClientSessionRuntime.cpp`). A new
  refusal reason needs no packet or protocol-version change.
- **A refused player must not consume a fleet random draw.** Fleet creation
  draws from random state that is saved with the fleets. A refusal at login
  happens before `NewClients`, so it consumes no draw and no global ID.
- **"New player" means "this ID has no fleet".** The `bMintedGuid` flag in
  `ClientHello` is not that test, because a client can send any nonzero ID it
  invents. Only the game knows who has a fleet, so the engine's login has to ask
  the game, as `Server::RemoveClient` already does through
  `game::gpServerSession->mpClientManager`. How a connection is refused belongs
  to the engine; what a new player receives belongs to the game.
- **A limit on new players does not limit fleets directly.** Each accepted
  player may create more fleets, up to `kiMaximumFleetsPerClient`
  (`Projects/TestGame/Data/TuningConstants.json`), and all of them are
  permanent.
- **A login by secret key file does not close the gap**, because a client can
  make any number of keys. `Documents/Plans/Engine/ProvePlayersWithKeyFile.md`
  plans that login, leaves limits on new accounts out of scope, and moves the
  acceptance point out of `ClientHello` into a later login step. A new-player
  test belongs directly ahead of acceptance, wherever that is.

## Options

None is adopted. A, B and D would each add a check and a refusal at login; C
would add saved state and a removal rule instead.

- **A. A daily limit per network address, counted in memory.** Honest players do
  nothing and normally see nothing. It slows one address to a fixed number of
  new players a day, each with up to `kiMaximumFleetsPerClient` fleets, but does
  not stop the growth, and fleets already made stay. People behind one shared
  address (a home, a school, some mobile networks) share the limit. A server
  restart clears the count, and someone with many addresses gets around it. The
  code already has the pattern: the daily cap on stored crash reports in
  `Server::ClientCrashReport`, which resets each UTC day.
- **B. Invitations.** The server owner decides who may join. This is the
  strongest choice, but it needs a list or codes, a tool for the owner, and a
  step for each player. If the player types a code, the login message changes
  too.
- **C. Remove the fleets of players who have been away for a long time.** The
  only option that shrinks the world and the save again. It does not stop a fast
  fill, it ends the rule that fleets are permanent, and a player could return to
  find the fleet gone. The save holds no time at which a player was last seen
  (`WriteFleetData`, `ServerFleetSerialization.cpp`), so the save and replay
  fleet format changes, `Frame::kiVersion` rises, and older saves are refused.
- **D. A limit on the total number of players with fleets.** The least code: one
  comparison and the refusal. One attacker can use it up, and then every new
  player is locked out until someone cleans the save.

### Unadopted proposal

The author of this analysis, not the user, proposed option A, as the smallest
option that keeps one computer from filling the world quickly without letting it
lock out players on other networks. The proposed values were 10 new players per
address per UTC calendar day, with this text for the refused player: "Too many
new players have joined from your network today. Please try again tomorrow." The
user adopted neither the option nor the values.

## If this is taken up again

The user first chooses an option; for A, that includes the number, the period
and the refusal text. The options reach different systems, so the risk tier is
classified after the choice: A, B and D join the engine's login to the game's
fleets, and C also changes the save and replay format.

Results the finished work should show:

1. A client that connects again and again as a new player stops adding fleets at
   the chosen limit, and a Release server keeps running normally. For C, which
   has no such limit, define the matching result with the choice.
2. A player who already has a fleet is never refused by the limit and gets the
   same ships back. C needs its own wording here too, because it removes fleets.

No recorded run shows the fault, so record one before the change: against one
running server, start clients one after another, each with its own empty
app-data root, and watch the number of fleets grow. One Windows session runs one
client at a time (`kpcInstanceMutexName`, `Engine/Source/LaunchOptions.h`). For
the second result, use the same server and a client that reuses an earlier root.

Related subjects that were kept separate: how a player proves who they are and
encryption, a time limit for connections that never log in, the limit on
simultaneous connections and how many one address may hold, limits on one
existing player such as `kiMaximumFleetsPerClient`, and bans, moderation tools
and hosting a public server.
