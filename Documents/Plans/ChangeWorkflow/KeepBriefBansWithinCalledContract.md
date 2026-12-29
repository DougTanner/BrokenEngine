<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T01:15:11.030Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main brief contradicts the called skill or script contract

## Context

Three `/next-plan` sessions each recorded main writing a ban or requirement into
a dispatch brief that the called skill, script, or card check contradicts:

- 2026-12-23, `claude/1b005436-ac1b-4ebc-9edd-5163eae32c89` (entry landed in
  `1057c998d`): the `/code-style-review` brief excluded every line outside the
  session ranges, so the mechanic ran `Invoke-IncludeOrderCheck.ps1` without
  `-Fix`, which `.agents/skills/code-style-review/references/worker.md`
  (rule 47 item) documents. The check passed: 19 files, 0 violations.
- 2026-12-23, `claude/6a016ffa-0030-4941-a0f7-a043048ca0b6` (entry landed in
  `7fb6d7637`), two dispatches:
  - A runner brief said to return `BLOCKED` when harness claim waits ran out,
    although `.agents/skills/agent-harness/references/worker.md` step 7
    re-invokes step 5 on `claim.wait-timeout`. Criterion AC-1P stayed unrun
    after 963 s of waiting and needed a corrected dispatch.
  - An implementer brief for `Repair-SessionForkPoint.ps1 -Advance` required no
    stash left, although `.agents/references/session-fork-point-repair.md`
    states the script retains its stash on success and failure. The run exited
    0 but returned `NEEDS_ACTION` for main to resolve.
- 2026-12-28, `claude/434d6d83-b458-48be-aeb6-a97c45a5cb76`: a pre-edit
  acceptance check brief confined scratch files to `Temp/`, but the card check
  needs one untracked file under a project `Data` directory. The worker returned
  `BLOCKED` after the first of two observations; the dispatch was repeated and
  both observations rerun.

What the current tree shows:

- `.agents/references/subagent-reporting.md` `## Task brief` defines
  `Prohibitions:` only as `<task-specific bans>`. It neither limits a ban to
  what the called contract leaves open nor says what a worker does when the two
  conflict.
- Main often cannot see the conflict: the same file's
  `## Pre-dispatch inventory and bounded reading` has main pass
  `references/worker.md` by path instead of opening it, and
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1` prints harness and
  edit-interleaved check rows that have main read no card check.
- Nothing reports the conflict before the worker runs: `Get-AgentBriefViolation`
  in `.agents/scripts/Invoke-PreToolUseHook.ps1` checks only that the four core
  labels are present.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the most recent
friction, which is also the session recording this Plan:

- Client: claude
- Conversation session ID: 659e5200-db42-454e-997e-4666a3b16290
- Worktree/branch UUID: 434d6d83-b458-48be-aeb6-a97c45a5cb76
- Session branch: claude/434d6d83-b458-48be-aeb6-a97c45a5cb76
- Worktree: .claude\worktrees\BrokenEngine\434d6d83-b458-48be-aeb6-a97c45a5cb76
- Review target:
  `Documents/Plans/ChangeWorkflow/KeepBriefBansWithinCalledContract.md`;
  `/next-plan-review` resolves it to the commit that added this Plan. A periodic
  Plan-history squash or a landing that deletes a similar file can make that
  lookup return an unrelated commit, so review the resolved commit only when it
  is attributable to the session above alone (its diff limited to that session's
  files); never review an aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: the review requires the conversation session ID above.

## Design

First confirm the root cause from the current tree and `## Context`. Only when
the transcript is genuinely needed, in a new session run
`/next-plan-review <review target>` in bounded friction mode with the review
target, client, and conversation session ID recorded above. Then make the
smallest fix inside `## In scope`; if the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

Recommended fix, for the executing session to confirm or replace: rewrite the
`Prohibitions:` text in `## Task brief` so that

- a ban states only a limit from the user, the approved plan, or file ownership,
  and leaves how the work is done (edit scope, waits and retries, scratch
  locations, leftover state) to the cited skill, script, or card check; and
- when a ban main added itself would stop a step the cited contract requires,
  the worker follows the contract and names the conflict in its handoff, while a
  ban from the user, the approved plan, or file ownership still wins and returns
  `BLOCKED`.

The reason for this shape: requiring main to check each ban against the contract
would make it open worker references and card checks it is told not to read. A
hook cannot decide whether free-text bans contradict a contract, so prose is the
remaining place for the rule. The rule belongs in `## Task brief` because every
dispatch uses it; `.agents/skills/next-plan/SKILL.md` needs an edit only if
root-causing finds text there that prompts such bans.

## Critical files

- `.agents/references/subagent-reporting.md`
- `.agents/skills/next-plan/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix, confined to
  `.agents/references/subagent-reporting.md` `## Task brief` and, only if the
  investigation finds a cause there, the dispatch steps of
  `.agents/skills/next-plan/SKILL.md`. Rewrite or remove existing text before
  adding any.

## Out of scope

- The landed changes the observing sessions produced.
- The contracts the briefs contradicted: `/code-style-review`,
  `/agent-harness`, `Repair-SessionForkPoint.ps1`, and their references.
- `.agents/scripts/Invoke-PreToolUseHook.ps1` and
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1`.
- Main's bounded-reading limits.
- Any transcript path or transcript text in the repository.

## Acceptance criteria

- Reading the changed text against each of the four dispatches in `## Context`
  gives one answer: the brief omits the contradicting ban, or the worker follows
  the cited contract and completes the check without a second dispatch.
- A ban from the user, the approved plan, or file ownership still binds the
  worker.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

Expected Tier 2: the trigger is an instruction-file edit that changes agent
behavior. Escalate if the fix reaches build or bootstrap coordination. Never
embed transcript paths or home paths. No engine, build, serialization, or
determinism surface is touched.
