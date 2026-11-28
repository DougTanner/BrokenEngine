<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-28T18:01:11.148Z","dependsOn":[]} -->
# Refuse a review round while a session catch-up replay is stopped

## Context

Before each review round the step script prints a sync row while the session
is behind: an `implementer` runs
`.agents/scripts/Repair-SessionForkPoint.ps1 -Advance -Baseline <baseline>`,
which replays the session branch onto the primary tip and fast-forwards the
session Coretide clone, and `-StartRound` refuses while the session is behind
(`.agents/scripts/Get-ChangeWorkflowSteps.ps1` header, the default-run and
`-StartRound` paragraphs). When a session commit conflicts, the replay stops
and is left in progress for that worker to resolve
(`.agents/scripts/AgentWorktreeSession.psm1:249-251`,
`Repair-AgentWorktreeForkPoint`).

Gap, an accepted Critical review finding the landing session deferred at the
user's direction: a round can start while that replay is stopped.

- `Get-SessionBehind` (`.agents/scripts/Get-ChangeWorkflowSteps.ps1:258-280`)
  decides "on a session branch" from `git branch --show-current` (line 259)
  and returns `$null` when the name is not a session branch (line 260). While
  a rebase is stopped, Git has detached HEAD, so the name is empty and the
  function returns `$null`, even though the session branch still points at
  its old tip.
- `-StartRound` then skips both of its session checks, the behind refusal and
  the baseline refusal (`Get-ChangeWorkflowSteps.ps1:350-355`), and freezes.
- The freeze stages HEAD's tree plus every path `git status` reports
  (`New-ReviewRoundTree`, `.agents/scripts/ReviewRounds.psm1:56-86`), so
  conflict-marker text of the stopped replay can enter the round snapshot that
  the round's reviews read.
- The same name read runs for the Coretide clone at
  `Get-ChangeWorkflowSteps.ps1:267-270`; a stopped clone replay leaves the
  clone's branch name empty there too. What that path then does was not
  traced.

Root cause: the round-start checks identify a session from the current branch
name, which a stopped replay removes, and nothing checks for an in-progress
Git operation before the freeze. An existing helper already detects one:
`Test-AgentWorktreeNoGitOperation`
(`.agents/scripts/AgentWorktreeSession.psm1:87-92`) throws when a merge,
cherry-pick, revert, bisect, rebase, or sequencer marker is active.

The change that added the catch-up landed without its review rounds ending on
a clean round, so this Plan's own review rounds are the first to cover this
fix together with that landed code.

## Design

Recommended (the author's choice, rationale: reuse the existing detector and
keep one refusal site): at the start of the `-StartRound` branch of
`Get-ChangeWorkflowSteps.ps1`, before `Get-SessionBehind` and before any
freeze object is written, call `Test-AgentWorktreeNoGitOperation` on the
worktree root and, when `Get-AgentCoretideRepository` returns a clone, on the
clone; on a throw, `Exit-Refused` with a message naming the worktree and the
active operation and telling main to have the sync `implementer` finish or
abort it before starting the round. The check runs on every branch, not only
session branches, because a snapshot frozen mid-operation can stage conflict
text whatever the branch; this also removes the dependence on the branch
name.

Add a scenario to `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
that stops an engine replay on a conflicting session commit (the existing
"a session commit replayed onto primary stops at its conflict" case already
builds that state) and asserts that `-StartRound` exits refused and writes no
`refs/worktree/review-rounds` update, and a matching case for a stopped
Coretide clone replay.

Change Workflow tier: Tier 2 — the trigger is scoped behavior of one tool:
it tightens an existing refusal at the step script's existing round-start
boundary, with no format or trust change. No C++, shader, build, `.pack`,
replay, wire, or live-verification exposure.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`

## In scope

- The `-StartRound` branch of `Get-ChangeWorkflowSteps.ps1`: the new
  in-progress-operation refusal before `Get-SessionBehind`, and the header's
  `-StartRound` sentence on what it refuses.
- New cases in `SessionSync.ps1` for a stopped engine replay and a stopped
  Coretide clone replay.

## Out of scope

- `Get-SessionBehind`'s behind reasons and the default run's sync row.
- `Repair-AgentWorktreeForkPoint`, `Repair-SessionForkPoint.ps1`, and the
  recovery procedure in `.agents/skills/finalize-changes/references/scripts.md`
  `### Session fork-point repair`.
- `New-ReviewRoundTree` and the round message formats.
- Behavior the landing session recorded as the user's choice, which stays: the
  catch-up reuses the fork-point replay helper, runs as its own task with a
  round-start refusal while the engine branch or the Coretide clone is
  behind, and leaves a conflicting session commit's replay stopped for the
  same worker under the landing conflict rules.

## Acceptance criteria

- With an engine replay stopped on a conflict, `-StartRound` exits refused,
  names the worktree and the active operation, and leaves
  `refs/worktree/review-rounds` unchanged; the same holds for a stopped
  Coretide clone replay.
- With no Git operation active, every existing `SessionSync.ps1` case still
  passes.
- The static-checks runner passes for the changed files, including its
  review-round-scenarios row.

## Notes

- The finding was reported by the landing session's second-round coherence
  review against the code that landed; the line numbers above are that code.
