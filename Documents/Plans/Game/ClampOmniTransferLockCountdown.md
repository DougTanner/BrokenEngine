<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T04:09:42.947Z","dependsOn":[],"tier":3} -->
# Clamp the Omni transfer lock countdown at zero

## Context

`OmnisPostRender::Update` counts `pTransferLockTimers` down with a plain
subtraction while the lock is above zero
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp:271-274`),
so the last step can end below zero by less than one tick. Other countdowns
in the same function, such as arrival grace (`OmnisUpdate.cpp:245`), clamp with
`std::max`.

That one difference costs a special case everywhere the lock's range is stated.
`OmnisPostRender::IsTransferLockTimerInRange` (`Omnis.h:185-191`), which
`PostRead` and `inject_payload` use, accepts `[-engine::kfDeltaTime,
kTransferLockDuration]` and needs a comment to explain the negative lower bound.
`Collections/Omnis/AGENTS.md` `## State Boundaries` and the `inject_payload`
failure list in `Documents/AgentHarness/commands-server.md` repeat it.

A lock of zero and one slightly below zero behave the same: the only simulation
read is the `> 0` test in `Update`. At the current tick rate the lock a transfer
sets, `kTransferLockDuration`, is a whole number of ticks that are exact in
float, so it already ends on exactly zero. Only a lock that is not a whole
number of ticks, which `inject_payload` or `edit_frame` can set, or a tick rate
that is not exact in float ends below zero today.

This was a design suggestion from the over-engineering review of the change that
added the range check. The countdown itself is older and was outside that
change's approved scope.

## Design

Recommended:

- In `OmnisPostRender::Update`, keep the `> 0` branch and store
  `std::max(zero, transferLockTimer - deltaTime)` in it, matching the arrival
  grace line. The tick on which steering resumes does not change.
- Make the lower bound of `IsTransferLockTimerInRange` zero, and shorten its
  comment to the form `IsBlasterFireTimeInRange` uses.
- Correct the two documents to `[0, kTransferLockDuration]`.
- Bump `OmnisPostRender::kiVersion`, which `Frame::kiVersion` folds. The stored
  value enters the frame CRC, so a replay holding a lock that is not a whole
  number of ticks would no longer match, and a save holding a slightly negative
  lock would fail the narrower check. The bump rejects both as an older format,
  as `Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md` asks when CRC
  semantics change.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/Omnis.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/AGENTS.md`
- `Projects/BrokenEngineSandbox/Documents/AgentHarness/commands-server.md`

## In scope

- `OmnisUpdate.cpp`: the transfer lock subtraction in `OmnisPostRender::Update`.
- `Omnis.h`: `IsTransferLockTimerInRange`, its comment, and
  `OmnisPostRender::kiVersion`.
- `Collections/Omnis/AGENTS.md` `## State Boundaries`: the `pTransferLockTimers`
  bullet.
- `commands-server.md`: the `transferLockTimer` range in the `inject_payload`
  failure list.

## Out of scope

- `kTransferLockDuration`, what the lock skips, and the tick it ends on.
- Every other timer and range check.
- The callers of `IsTransferLockTimerInRange`; they take the new bound from it.

## Acceptance criteria

1. The simulation never stores a transfer lock below zero.
2. An Omni resumes steering on the same tick as before for every starting lock.
3. A Frame read and `inject_payload` refuse any negative lock, and still accept
   zero, a partly counted down lock, and the documented edge-coast entry
   (`"transferLockTimer":1`).
4. The client and server stay in agreement on the frame CRC, and a replay
   recorded after the change plays back without a mismatch, while an Omni counts
   down a lock that is not a whole number of ticks.
5. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 3: it changes a stored value that enters the frame CRC, which
  `.agents/references/risk-tiers.md` excludes from Tier 2 (determinism/CRC and
  save/replay compatibility). It changes no layout, wire format, or threading.
- Criterion 4 needs a live `/agent-harness` run. Proposed setup: an
  `inject_payload` `SpawnOmni` entry with `transferLockTimer` `0.05`, then a
  replay recorded and played over its countdown. The evidence records no earlier
  run.
- No unit tests.
