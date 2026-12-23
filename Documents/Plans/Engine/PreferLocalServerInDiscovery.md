<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:35:29.564Z","dependsOn":[],"tier":2} -->
# Prefer the same-machine server when discovery gets several replies

## Context

With a server running on this computer and another on the LAN, the client can
pick the LAN server. Debug and Profile clients then connect to it by themselves
(`kbAutoConnect`, `Projects/BrokenEngineSandbox/Source/Pch.h:5-11`), and in
Release the Local Server button does.

`Engine/Source/Network/AGENTS.md` `## Ownership` says the scanner pings loopback
before broadcasting "so a same-machine server always wins the race". The code
does not guarantee that. Root cause, confirmed from source at `d8c1fb5ed`:

- `NetworkDiscoveryScanner::StartScan`
  (`Engine/Source/Network/NetworkDiscoveryScanner.cpp:49-69`) sends the loopback
  ping first, but send order does not decide reply order.
- Each server answers only when it polls. `ServerSessionRuntime::Poll`
  (`Engine/Source/Network/Server/ServerSessionRuntime.cpp:56-68`) polls
  discovery once per update, and `NetworkDiscoveryResponder::Poll` answers one
  datagram per call. A ping that lands just after the local server's poll waits
  almost a whole update, about 31 ms at the sandbox's 32 Hz tick rate and longer
  if that server is slow. A LAN server that polls sooner replies first.
- `NetworkDiscoveryScanner::Poll` (lines 71-86) reads one datagram and sets
  `kFound` for any sender. `ClientSessionRuntime::PollDiscovery`
  (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:365-384`) then copies
  the address and destroys the scanner, so the later loopback reply is never
  read.

This was found by reading the code. No live run reproduced it, and the evidence
records no two-machine setup.

## Design

Recommended: keep the rule inside the scanner, where the sender is known.

- In `Poll`, read every datagram that is waiting. A loopback reply sets `kFound`
  at once.
- Remember the first valid reply from any other address without setting
  `kFound`. Set `kFound` with that address only when the hold time ends and no
  loopback reply was waiting in the same poll.
- If nobody replied, the scan times out and restarts as it does today.
- A held LAN reply must not be lost at the end of the scan. `PollDiscovery`
  checks `IsScanning` after `Poll`, so if both read the clock separately, the
  scan can expire between the two reads and be restarted with the reply
  unpublished. Decide expiry once per poll.

In `Engine/Source/Network/AGENTS.md` `## Ownership`, replace the claim that ping
order makes the local server win with the rule the scanner now applies.

Cost: today a client that only has a LAN server connects as soon as that server
replies. While a LAN reply is held, the menu keeps showing `SCANNING...`, and in
builds with debug input, Enter still tries `127.0.0.1` instead of the LAN
address (`Projects/BrokenEngineSandbox/Source/Game.cpp:253-263`). How long that
lasts is the open choice below. A client with a local server is not delayed, and
`--loopback-only` never broadcasts, so it is not affected.

Tier 2 trigger: this changes the runtime behavior of one subsystem, client
discovery. The discovery wire format and the server's responder do not change.

## Unresolved decisions

How long should the scanner hold a LAN reply while waiting for a local one? The
user has not chosen this.

- Until the scan ends (`kDiscoveryScanDuration`,
  `Engine/Source/Network/NetworkProtocol.h:214`). Any local reply that arrives
  within the scan wins, which is what the documented rule asks for, and no new
  constant is needed. The cost is that a client with only a LAN server waits for
  the scan deadline, almost 1.5 seconds longer than today when the LAN server
  replies at once.
- For a shorter time after the first LAN reply. LAN-only clients wait less, but
  a local server that is slow to reply can still lose. This adds a tuning
  constant, and `AGENTS.md` must then say the preference is limited to that
  time.

Recommendation: hold until the scan ends, because only that keeps the documented
priority for the whole scan.

## Critical files

- `Engine/Source/Network/NetworkDiscoveryScanner.cpp`
- `Engine/Source/Network/NetworkDiscoveryScanner.h`
- `Engine/Source/Network/Client/ClientSessionRuntime.cpp`
- `Engine/Source/Network/AGENTS.md`

## In scope

- `NetworkDiscoveryScanner::Poll`, `IsScanning`, and the members needed to hold
  one LAN address.
- The found and timed-out branches of `ClientSessionRuntime::PollDiscovery`,
  only as far as deciding expiry once per poll needs.
- A hold-time constant beside `kDiscoveryScanDuration` in
  `Engine/Source/Network/NetworkProtocol.h`, only if the shorter hold is chosen.
- The scanner-priority sentence in `Engine/Source/Network/AGENTS.md`
  `## Ownership`.

## Out of scope

- `NetworkDiscoveryResponder`, the magic number, the port, and the scan
  duration.
- Handling of socket setup failures in the scanner or responder.
- Choosing between several LAN servers, a server list, and any menu or
  auto-connect change.
- A local server that replies only after the scan has ended.

## Acceptance criteria

By reading, for one scan:

- A LAN reply followed by a loopback reply within the chosen hold time publishes
  the loopback address, including when both are waiting in the same poll.
- A loopback reply publishes in the poll that reads it.
- With only a LAN reply, the first LAN address is published when the hold time
  ends, and is not lost to a scan restart.
- With no reply, the scan times out and restarts as before.
- `Engine/Source/Network/AGENTS.md` describes the rule the code applies.

The BrokenEngineSandbox client builds through `/compile`, and a Debug client
launched beside a local server through `/agent-harness` discovers it and enters
gameplay.

## Notes

Client main thread only, on the existing non-blocking socket. No determinism,
CRC, save, replay, `.pack`, or wire exposure.
