<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T20:07:01.130Z","dependsOn":[],"tier":1} -->
# Correct the login facts in the new-player limit investigation

## Context

`Documents/Investigations/Engine/LimitNewPlayerFleets.md` keeps the open problem
that any client can become a new player as often as it likes. Three passages
describe a login that the server no longer has. The key-file login replaced it:
a client now signs a random number from the server, and the server computes the
player ID from the client's public key.

The passages were true at the commit the document names for its code facts, and
the document tells its reader to read the functions again. They still mislead,
because the third passage describes the key-file login as future work and puts
its acceptance in the wrong place. The document's problem, options and decision
are unaffected: a client can make any number of keys, so the gap stays open.

What the document says, and what `Engine/Source/Network/Server/Server.cpp` does:

- `## Problem`, first bullet, says `Server::ClientHello` accepts any nonzero
  player ID that no connected client holds, and makes an ID for a client that
  sends none. `NetworkMessages::ClientHelloMessage` now carries a public key and
  a signature, not an ID. `Server::ClientHello` refuses a login that
  `VerifyLogin` cannot verify, and otherwise takes the ID `VerifyLogin` computes
  from the public key. A connected client with the same ID is replaced, not a
  reason to refuse. The bullet's last sentence, that there is no limit on new
  IDs, is still true.
- `## Facts that shape any solution`, the bullet that starts with "New player",
  names the `bMintedGuid` flag in `ClientHello` and says a client can send any
  nonzero ID it invents. The flag no longer exists, and the client sends no ID.
  The bullet's conclusion, that only the game knows who has a fleet, is still
  true.
- The last bullet of that section says a Plan covers the key-file login and
  moves the acceptance point out of `ClientHello` into a later login step. The
  login is built, the Plan file it cites is deleted when that work lands, and
  acceptance is still in `Server::ClientHello`, after `VerifyLogin`.

A search of the code changed by the key-file login found this. It was outside
that change's approved scope.

## Design

The author's recommendation is to correct only what is false and keep each
conclusion:

- First bullet of `## Problem`: say that `Server::ClientHello` accepts any
  client that proves it holds its own key, and computes the player ID from the
  public key. Keep the sentence that it sets no limit on new IDs.
- The "New player" bullet: replace the `bMintedGuid` sentence with the reason
  that holds now. A verified login proves only that the client holds that key;
  it does not show whether the ID has a fleet. Keep the rest of the bullet.
- The last bullet: say that the login by key file exists and does not close the
  gap, because a client can make any number of keys. Remove the Plan path. Say
  that acceptance is in `Server::ClientHello` and that the ID is known only
  after `VerifyLogin`. Keep the advice that a new-player test belongs directly
  ahead of acceptance.
- The introduction's sentence that dates the code facts: keep its commit for the
  other facts, and add the commit at which these login facts were read.

Read `Server::ClientHello` and `VerifyLogin` again before writing, and rewrap
only the edited paragraphs.

## Critical files

- `Documents/Investigations/Engine/LimitNewPlayerFleets.md`

## In scope

- The first bullet of `## Problem`.
- The "New player" bullet and the last bullet of
  `## Facts that shape any solution`.
- The introduction's sentence that dates the code facts.

## Out of scope

- Any code, and any limit on new players.
- The document's decision, options, unadopted proposal, and expected results.
- Reading the document's other code facts again.

## Acceptance criteria

1. The document no longer names `bMintedGuid`, no longer cites a Plan for the
   key-file login, and no longer says that a client sends its player ID.
2. Each statement in the edited passages matches `Server::ClientHello` and
   `VerifyLogin`.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): documentation only, with no
  behavior, signature, or invariant change.
- No determinism, protocol, save, replay, threading, or build exposure. The diff
  is decisive, so no live run is needed.
