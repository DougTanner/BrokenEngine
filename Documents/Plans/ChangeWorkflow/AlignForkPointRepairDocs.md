<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T21:37:10.676Z","dependsOn":[]} -->
# Align fork-point repair header and exit-1 documentation

## Context

Two documentation inaccuracies remain in the session fork-point repair script
header and its reference contract:

- `.agents/scripts/Repair-SessionForkPoint.ps1:4-7` states that under
  `-Advance`, when the session branch is behind, the script validates
  `-Baseline` against the merge base or primary's reflog `--fork-point` before
  moving either repository. That omits the resume exception: lines 59 and 76
  resume and complete a stopped replay before baseline validation runs (lines
  84-143), which `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1:229`
  exercises while primary is ahead. By contrast,
  `.agents/references/session-fork-point-repair.md:16` already qualifies
  baseline validation to a behind session's fresh replay.
- `.agents/references/session-fork-point-repair.md:36` describes the exit-1
  `session.unresolved` table row only as "The session worktree could not be
  resolved. Return the message as a blocker." In
  `.agents/scripts/Repair-SessionForkPoint.ps1`, `-Advance` also emits exit 1
  (`error`, `session.unresolved`) after worktree context resolution has
  succeeded in two cases: at line 75 when the worktree is not on a session
  branch (`$null -eq $context.SessionId`), and at lines 129-132 when
  `-Baseline` matches an on-`HEAD` orphaned recorded baseline, reflog
  `--fork-point` recovery fails, and `HEAD` and primary tip share no common
  ancestor (`.agents/scripts/ReviewRoundScenarios/SessionSync.ps1:336`; by
  contrast, passing an earlier reflog commit in that unrelated-history fixture
  exits 2 with `fork-point.repair-refused` at line 140 and
  `SessionSync.ps1:338`).

Origin: two accepted Medium findings (`F-001` and `F-002`) from a coherence
review round on the fork-point repair changes. Line numbers are at the commit
that adds this Plan.

## Design

Both inaccuracies are confirmed by source inspection above. The author
recommends these two prose-only edits:

1. In `.agents/scripts/Repair-SessionForkPoint.ps1:4-7`, qualify the `-Advance`
   header comment so it applies baseline validation to a behind session's fresh
   replay rather than any behind session (matching the wording in
   `.agents/references/session-fork-point-repair.md:16`).
2. In `.agents/references/session-fork-point-repair.md:36`, extend the exit-1
   `session.unresolved` row's caller-action cell to cover all three cases:
   worktree context-resolution failure, the `-Advance` non-session-branch guard
   after context resolution succeeds, and the `-Advance` unrelated-histories
   case where `-Baseline` matches an on-`HEAD` orphaned recorded baseline and
   reflog fork-point recovery fails (distinct from an earlier reflog commit,
   which exits 2 with `fork-point.repair-refused`).

Exposure: comment and reference Markdown prose only. No script behavior,
result schema, determinism/CRC, serialization, `.pack`, replay, wire, affinity,
threading, shader, or build exposure.

Change Workflow tier: **Tier 1**. Trigger: documentation and comment-only
mechanical edit with no behavior, signature, or invariant change.

## Critical files

- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/references/session-fork-point-repair.md`

## In scope

- Header comment lines 4-7 of `.agents/scripts/Repair-SessionForkPoint.ps1`.
- The exit-1 `session.unresolved` row of the result table at line 36 of
  `.agents/references/session-fork-point-repair.md`.

## Out of scope

- All executable code in `.agents/scripts/Repair-SessionForkPoint.ps1` and
  `.agents/scripts/AgentWorktreeSession.psm1`.
- All other sections and rows of
  `.agents/references/session-fork-point-repair.md`.
- Scenario tests under `.agents/scripts/ReviewRoundScenarios/`.

## Acceptance criteria

- `.agents/scripts/Repair-SessionForkPoint.ps1` header comment qualifies
  `-Advance` baseline validation to fresh replays.
- `.agents/references/session-fork-point-repair.md` exit-1 `session.unresolved`
  row covers worktree context-resolution failure, the `-Advance`
  non-session-branch guard, and the `-Advance` unrelated-histories case where
  `-Baseline` matches an on-`HEAD` orphaned recorded baseline and reflog
  fork-point recovery fails (distinct from an earlier reflog commit, which
  exits 2 with `fork-point.repair-refused`).
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, passes for all
  triggered rows.

## Notes

Independent of
`Documents/Plans/ChangeWorkflow/RecoverForkPointFromOrphanedBaseline.md` and
`Documents/Plans/ChangeWorkflow/GateOrphanedBaselineOnHeadAncestry.md`; any
header overlap is minor.
