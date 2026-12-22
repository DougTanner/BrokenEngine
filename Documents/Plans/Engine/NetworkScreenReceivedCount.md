<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:22:02.945Z","dependsOn":[],"tier":2} -->
# Correct the Network Screen Received Count and Drop Two Unread Averages

## Context

Two defects in `Engine/Source/Profile/ProfileNetworkScreen.cpp`, confirmed in
source at commit `b075d5fad`. Both predate the session that found them.

- **Wrong limit beside the received count.** `FormatNetworkSynchronization`
  (lines 118-138) adds the set received bits of every active coordinate slot,
  smooths the sum, and prints it followed by `/128`. Each slot has its own
  128-bit window, so 128 is the limit for one slot, not for the printed sum.
  With several active slots the text compares two different things.
- **Two averages nobody reads.** `FormatNetworkPeerMetrics` calls `Update()` on
  `mSmoothedRoundTripTime` and `mSmoothedJitter` (lines 88 and 90). `Update()`
  only scans the history to change `mSmoothedValue`
  (`Common/Smoothed.h:120-143`). The only readers of the two members are
  the graphs in `Engine/Source/Profile/NetworkGraphs.cpp:43-44`, which use the
  raw samples. The assignments on lines 87 and 89 are what record those samples.

Unmet requirements: a diagnostic must describe the value it prints, and root
`AGENTS.md` `## Directives` (YAGNI) allows no work whose result is unused.

## Design

- Delete the `rWorkbuffer.Append("/128");` line. Multiplying 128 by the active
  slot count is not a fix, because the printed value averages samples taken
  while the slot count may have been different.
- Delete the two `Update()` calls and keep the assignments above them.

## Critical files

- `Engine/Source/Profile/ProfileNetworkScreen.cpp`

## In scope

- `FormatNetworkSynchronization`: the `/128` suffix.
- `FormatNetworkPeerMetrics`: the `Update()` calls on `mSmoothedRoundTripTime`
  and `mSmoothedJitter`.

## Out of scope

- How the received count is summed and smoothed.
- Every other Network screen value, the graphs, and `common::Smoothed`.

## Acceptance criteria

- The Network screen prints the received count with no denominator.
- The round-trip and jitter graphs still receive one sample per refresh.
- The BrokenEngineSandbox client compiles.

## Notes

- Tier 2: it changes displayed text in one subsystem. Client-only diagnostics;
  no determinism, CRC, wire, serialization, threading, or shader change. The
  diff settles the criteria.
