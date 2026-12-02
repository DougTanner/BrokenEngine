<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T00:28:03.822Z","dependsOn":[]} -->
# Put the cleanup-worktrees primary-checkout recovery action in the script result

## Context

`.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1:196` throws
`cleanup-worktrees must run from the primary checkout` when the checkout's Git
directory differs from its common Git directory (a linked worktree). The catch
at `:291-294` adds that message to the residuals and writes a `BLOCKED` report
whose last line is the residuals.

The script's message names the failed condition but not what to do next. The
recovery action is instead stated in prose in
`.agents/skills/cleanup-worktrees/SKILL.md` step 2: when the report is
`BLOCKED` with that exact residual, stop and tell the user to run
`/cleanup-worktrees`, or `/cleanup-worktrees preview` when the run was a
preview, in a session opened on the primary checkout (`SKILL.md:39-43`). The
action keeps the run's argument because the bare command deletes: the
script's preview and deletion paths diverge at `cleanup-worktrees.ps1:222`
(`-Preview` lists an eligible worktree as retained instead of removing it). The
skill matches the script's message verbatim, so the skill body duplicates a
decision the script already makes and must change whenever the message does. A
progressive-disclosure review of the skill reported this as misplacement: a
program decides the condition, so the action belongs in its result (root
`AGENTS.md` `## Directives`, instruction changes: make a rule a script result
wherever a program can decide it).

No test and no other script refers to `cleanup-worktrees.ps1` or its message.

## Design

1. Extend the thrown message at `cleanup-worktrees.ps1:196` with the recovery
   action, naming the command with the run's argument: `/cleanup-worktrees
   preview` when `$Preview` is set, `/cleanup-worktrees` otherwise. Author's
   recommendation (one message carries both the condition and the action, so
   the report's residual line is self-sufficient): `cleanup-worktrees must run
   from the primary checkout: run <command> in a session opened on the primary
   checkout`. The catch and `Write-Report` stay unchanged; the residual
   already reaches the report.
2. In `SKILL.md` step 2, delete the sentence that matches the `BLOCKED`
   residual and states the recovery action. The step's existing done condition
   (the invocation returned its report) and `## Handoff` (return the script's
   complete report, residuals last) already deliver the residual, now carrying
   the action, to the user.

## Critical files

- `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1`
- `.agents/skills/cleanup-worktrees/SKILL.md`

## In scope

- The `throw` message string at `cleanup-worktrees.ps1:196`.
- The `BLOCKED`-residual sentence of `SKILL.md` `## Steps` step 2.

## Out of scope

- Every other throw, residual, status, or exit code of the script.
- The `## Rules` bullet stating the script blocks a linked worktree and must
  not be worked around.
- Any change to how a session reaches the primary checkout (wrappers, hooks).

## Acceptance criteria

- Running the script from a session worktree yields a `BLOCKED` report whose
  residual line names the recovery action: `/cleanup-worktrees preview` for a
  `-Preview` run, `/cleanup-worktrees` for a run without it.
- `SKILL.md` no longer quotes the script's message or restates the recovery
  action.

## Notes

- Change Workflow tier: Tier 2. Trigger: one tool's behavior (the message text
  of a PowerShell maintenance script) plus its skill prose; no determinism,
  wire, serialization, save/replay, threading, or trust surface.
- Verification: run the script as the skill documents from a session worktree,
  once with and once without `-Preview`, and read each `BLOCKED` report; the
  primary-checkout path is unchanged.
