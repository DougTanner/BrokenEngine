<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T19:47:41.015Z","dependsOn":[],"tier":2} -->
# Move the Normal-launch pair start into a checked-in script

## Context

`.agents/skills/agent-harness/references/launch.md` `## Normal launch` holds
the pair start as a PowerShell block with placeholders that the agent, or the
user on a host that cannot run it, fills in and runs by hand. The block
checks lock ownership with `lock heartbeat`, refuses to start when
`Test-AgentNamedMutexExists` (`.agents/scripts/AgentScriptCommon.psm1`) finds
the server or client game's single-instance mutex, starts the server and
client with `Start-Process`, records their PIDs and start times in a receipt,
and releases the lock in a `finally` block, printing the receipt as JSON. The
mutex guard and the receipt shape exist only in that Markdown block.

Originating gap: Change Workflow Review and resolve correctness, round 3
progressive-disclosure review of the harness-claim live-owner change (an
instruction-change finding, Medium), accepted as a separable deferral.

## Design

The author recommends:

1. Add `.agents/skills/agent-harness/scripts/Invoke-NormalLaunch.ps1` holding
   the block's logic unchanged, taking as parameters the values its
   placeholders take today (AgentHarness path, owner token, claim result
   `gameDataDirectory`, the two absolute mapped executables, the two game
   names, and the optional Profile client log path), and printing the same
   receipt JSON.
2. Replace the block in `## Normal launch` with that script's canonical
   invocation, keeping the prose that reads the receipt and
   `releaseExitCode`, so host, desktop, and user-run launches share it.

## Critical files

- `.agents/skills/agent-harness/references/launch.md`
- `.agents/skills/agent-harness/scripts/Invoke-NormalLaunch.ps1` (new)

## In scope

- `launch.md` `## Normal launch`: the pair-start block and the sentence
  introducing it.
- The new script.

## Out of scope

- The Normal-launch claim command and its result routes.
- `Invoke-HarnessLaunch.ps1`, `Invoke-HarnessClaim.ps1`, and the receipt's
  fields.

## Risk tier and invariants

Tier 2, trigger: one subsystem's tool behavior (moving the Normal-launch start
from a copied block into a script); no determinism, wire, serialization,
threading, or trust-boundary surface.

Invariants: no game starts unless the ownership heartbeat succeeded and
neither mutex exists; the lock is released whenever the heartbeat succeeded;
the receipt keeps its current fields.

## Acceptance criteria

- `## Normal launch` contains no inline pair-start block and invokes the new
  script.
- A Normal launch through the script starts both games and prints a receipt
  with both PIDs and `releaseExitCode` `0`; with a game already running it
  starts nothing and reports `launchError`.
- Live verification setup: the supplied evidence records none.
