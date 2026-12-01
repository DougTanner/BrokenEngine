<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T01:40:32.216Z","dependsOn":[]} -->
# Fix: `.agents/scripts/Invoke-Codex.ps1` — bridged runs exit 0 with `BLOCKED` after sandbox shell commands and file reads stall

## Context
Four workflow-incident rows from four session branches, grouped under one key
because one fix removes all of them (the `agy/67048fc4` row was recorded under
a reworded symptom, "Codex sandbox shell and local file readers stall and
return BLOCKED"):

- 2026-11-25, `agy/8c71227d-b7a3-473a-b57e-4c635485c54f`: `Invoke-Codex.ps1`
  `coherence-review` (3 runs) and `comment-review` (1 run) exited 0 with
  `BLOCKED` on stalled sandbox reads, including a solo retry; 2 retries, then
  the user switched to native subagents.
- 2026-11-25, `agy/67048fc4-9412-489e-bec4-ad39620046af`:
  `Invoke-Codex.ps1 -Skill code-style-review` and
  `-Skill coherence-review -Mode coherence` both returned `BLOCKED` after the
  sandbox shell and local file readers stalled; the user authorized a native
  mechanic for style, and coherence was rerun with `-NoRetry`.
- 2026-11-30, `agy/30497a8b-8111-40a8-b80e-3c8c2e2e04f6`:
  `Invoke-Codex.ps1 -Skill repo-code-review -WaitBudgetSeconds 0`; the first
  worker timed out accessing the worktree and returned `completed` with
  `BLOCKED`; relaunched with a fresh `-OutFile` before closing Round 1.
- 2026-11-30, `claude/12455dd6-c0a9-4796-bbf4-1c937f9c7704`:
  `Invoke-Codex.ps1 -Skill progressive-disclosure-review` (Round 2) and
  `-Skill next-plan-checkpoint-review` both returned `completed` with a
  `BLOCKED` handoff after the sandbox's shell reads stalled; each identical
  relaunch with a fresh `-OutFile` completed; one checkpoint span was left
  unreviewed for friction.

Common observed behavior: the launcher exits 0 and the receipt says
`completed`, but the worker's handoff is `BLOCKED` because its shell commands
(and fallback file reads) inside the `codex exec --sandbox read-only` run
(`Invoke-CodexAttempt` in `.agents/scripts/Invoke-Codex.ps1`) stalled. An
identical relaunch usually succeeds, so the stall is intermittent. The root
cause is not confirmed: it may lie in the sandbox launch arguments, in how the
worktree (symlinked `ThirdParty` submodules, sparse checkout) is exposed to the
sandbox, in concurrent runs, or in the Codex CLI itself.

Distinct from `Documents/Plans/ChangeWorkflow/FixCodexBridgeAndHostParity.md`
item 6, which covers a run that never exits; here the run exits and reports
`completed`. Both Plans touch `Invoke-Codex.ps1` and
`.agents/references/codex-bridge.md`; the overlap is minor and they are
independent.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 314f7d29-4ecf-4d26-aa86-8b6ab820690e
- Worktree/branch UUID: 12455dd6-c0a9-4796-bbf4-1c937f9c7704
- Session branch: claude/12455dd6-c0a9-4796-bbf4-1c937f9c7704
- Worktree: .claude\worktrees\BrokenEngine\12455dd6-c0a9-4796-bbf4-1c937f9c7704
- Landing ref: claude/12455dd6-c0a9-4796-bbf4-1c937f9c7704
  The review ref the invoker passes to /next-plan-review has two cases. When
  the `Observed in an earlier session` line is present, it is that line's
  landed commit hash, with no lookup. When that line is absent, the recording
  session is the observing session, and worktree reuse moves its branch past
  its landing, so the invoker never reviews the ref itself: it resolves the ref
  to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Codex discovery requires a registered worktree, and Claude or agy review
  requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`, using `/external-diagnose-bug` to confirm why sandboxed shell
commands and file reads stall inside a bridged `codex exec` run. Only when the
transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary (for example, in the Codex CLI itself or in worktree setup), surface
it for re-planning instead of expanding scope.

## Critical files
- `.agents/scripts/Invoke-Codex.ps1`
- `.agents/references/codex-bridge.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `Invoke-Codex.ps1`
  (`Invoke-CodexAttempt`'s `codex exec` arguments and the run's launch and
  receipt handling) and the `codex-bridge.md` steps that launch a run and route
  its result

## Out of scope
- The landed change the session produced
- The run-never-exits stall bound and the relaunch-rule changes owned by
  `Documents/Plans/ChangeWorkflow/FixCodexBridgeAndHostParity.md`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces: the root-cause investigation
  records a reproducing condition under which bridged runs on the unfixed tree
  return a `BLOCKED` handoff caused by stalled sandbox shell commands or file
  reads, and the same runs under that condition with the fix complete without
  one; a condition that does not reproduce the stall on the unfixed tree
  settles nothing
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes
The Change Workflow tier trigger is scoped tool behavior in a Change Workflow
script and its reference (Tier 2 per `.agents/references/risk-tiers.md`). No
harness setup reproduced the state; the recorded evidence is the bridge runs
listed in `## Context`.
