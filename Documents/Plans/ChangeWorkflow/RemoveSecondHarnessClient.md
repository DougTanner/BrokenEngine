<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T13:58:03.341Z","dependsOn":[],"tier":2} -->
# Remove the second harness client's leftovers

## Context

A worker that takes over another run's harness lock is told to look at "all
three fixed ports", but the instructions name only two. It has to guess the
third. This was found by reading the files; no run has recorded a wrong guess.

- Step 1 of `.agents/skills/agent-harness/references/worker.md` (`worker.md:9`)
  fixes the ports as server `27100` and client `27101`.
- Step 12 of the same file (`worker.md:258`) resolves listeners on "all three
  fixed ports". Step 45 of `#### Release-only recovery` runs step 12 too, and
  `launch.md` `## Normal launch` sends a takeover through it.

The cause is a removed feature. The harness once started a second client, role
`client-b`, on port `27102`. Commit `3da6fcc63` restored the rule that only one
client may run, and removed the `client-b` recipe and the `27102` line under
step 1. It left these behind:

- the word "three" in step 12;
- `client-b` in the `-Role` `ValidateSet` and in `$RolePorts` of
  `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1` (lines 11 and
  52);
- the port range `27100..27102` in the comment above `$AgentPort` in
  `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1` (line
  35).

No tracked instruction passes `client-b` any more. A second client cannot run,
because the engine allows one client per Windows session
(`AcquireInstanceMutex` in `Engine/Source/LaunchOptions.cpp`). The release
script never covers port `27102` either.

A wrong guess can matter. ModelViewer listens on `27103`. A worker that picks
that port finds a program outside step 13's expected set, and step 13 then ends
the takeover as `BLOCKED`.

## Design

The author recommends removing the leftovers rather than adding port `27102`
back to step 1, because the role that used the port has no remaining use.

- In step 12, replace "all three fixed ports" with "step 1's fixed ports". This
  names the owner of the ports and leaves no count to go stale.
- In `Invoke-HarnessLaunch.ps1`, drop `client-b` from the `ValidateSet` and from
  `$RolePorts`. While the script still accepts the role, a program could be
  started on a port that step 12 would no longer look at.
- In `Invoke-ModelViewerCapture.ps1`, make the comment name the two ports that
  are left.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1`
- `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1`

## In scope

- `worker.md` step 12: the port wording in its first sentence.
- `Invoke-HarnessLaunch.ps1`: the `-Role` `ValidateSet` and `$RolePorts`.
- `Invoke-ModelViewerCapture.ps1`: the comment above `$AgentPort`.

## Out of scope

- The port numbers, and step 1.
- Steps 13-15 and 43-46, and which locks a run may take over.
- `Invoke-HarnessRelease.ps1`.
- The one-client rule and its engine code.
- Other wording in `Invoke-HarnessLaunch.ps1`, such as "client roles only".

## Risk triggers and invariants

Tier 2: one subsystem's tool behavior, plus an instruction file edit that
changes what a worker checks (`.agents/references/risk-tiers.md`).

- `server` and `client` keep their ports and launch as before.
- Step 12 covers every port the launch script can give a role.

## Acceptance criteria

1. A search of `.agents/` for `client-b`, `27102`, and `three fixed ports`
   finds no match outside
   `.agents/skills/code-quality-metrics/references/history/`.
2. A read of `Invoke-HarnessLaunch.ps1` shows `$RolePorts` holding exactly the
   two ports step 1 of `worker.md` names, and the `ValidateSet` holding exactly
   the same roles.

No game launch is needed.

## Notes

- The line numbers are from the time of writing. The named step or symbol
  decides.
