<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T20:39:10.863Z","dependsOn":[],"tier":1} -->
# Cite the owners of two launch and release facts the harness worker steps restate

## Context

Two `.agents/skills/agent-harness/references/worker.md` bullets restate facts
another file owns:

1. Step 21's `-Role` bullet says to add `-ClientGameName` only to the first
   server launch. `.agents/skills/agent-harness/references/launch.md`
   `## Launch` already states that the first server launch, a server-only run
   included, appends `-ClientGameName` and a relaunch omits it, and step 21
   already points to the launch form `launch.md` shows.
2. Step 41's exit `0` bullet says an `-OwnedRolesOnly` call lists only the
   roles it quit. `.agents/skills/agent-harness/scripts/Invoke-HarnessRelease.ps1`
   owns which roles populate `processes`: it tracks a supplied PID only for a
   role in its quit set and builds `processes` from that tracked list.

Originating gap: Change Workflow Review and resolve correctness, round 4
progressive-disclosure review of the harness-claim live-owner change
(duplication findings, Medium), deferred at its wrap-up.

## Design

1. Remove step 21's `-ClientGameName` clause, leaving the existing reference
   to the launch form in `launch.md`.
2. In step 41's exit `0` bullet, keep the PASS meaning and the per-step
   reporting instruction, and replace the `-OwnedRolesOnly` list-membership
   clause with a citation of `Invoke-HarnessRelease.ps1` for which roles
   `processes` lists.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`

## In scope

- worker.md step 21: the `-Role` bullet's `-ClientGameName` clause.
- worker.md step 41: the exit `0` bullet's `-OwnedRolesOnly` clause.

## Out of scope

- launch.md and `Invoke-HarnessRelease.ps1`.
- Step 41's "Report the payload's per-step outcomes verbatim" instruction,
  which `Documents/Plans/ChangeWorkflow/BoundAgentHarnessHandoffPayloads.md`
  addresses.

## Risk tier and invariants

Tier 1, trigger: documentation only, behavior-preserving; each removed fact
stays stated at its owner.

## Notes

- Minor overlap: `BoundAgentHarnessHandoffPayloads.md` edits the same step 41
  bullet's reporting instruction; the two edits touch different clauses.
