<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T23:32:58.094Z","dependsOn":[]} -->
# Fix: .agents/references/change-workflow.md — bound delegated skill SKILL.md reads in main

## Context

Three distinct session branches observed main reading delegated skill
`SKILL.md` files broadly (whole files or wide ranges such as lines 1-100)
before dispatching workers, instead of reading only `## Inputs` or letting the
assigned worker read the cited skill:

- 2026-11-24 (`agy/ba36634f-b7cf-4fd2-ab31-229b3859e1d0`): selector `read_file`
  on `external-skill-creator` and `progressive-disclosure-review`
  `SKILL.md:1-90`; observed: unmeasured characters entered main; bounding: let
  reviewer read the cited skill.
- 2026-11-24 (`agy/c8b8acf3-a87f-45e0-b77c-5c12d7bd857c`): selector `read_file`
  on worker `SKILL.md` files before implementation, build, and review
  dispatches; bounding: read only `## Inputs` and routing rules, leaving worker
  workflows to assigned roles.
- 2026-11-29 (`agy/008b2f34-64cc-461c-85d1-4545ab204663`): selector
  `.agents/skills/agent-harness/SKILL.md:1-100` (of a 211-line file extending
  past line 204); observed: unmeasured characters entered main; bounding: read
  only `## Inputs` for dispatch and leave worker instructions to runner.

Observed in the current tree: `.agents/references/change-workflow.md`
(`### Subagents`, lines 10-25) does not state a section bound for reading a
delegated skill's `SKILL.md` when preparing a dispatch brief. Meanwhile,
`.agents/references/subagent-reporting.md` (`## Pre-dispatch inventory and
bounded reading`, lines 118-128) permits whole-file reads of public subagent
`SKILL.md` files paired with `references/worker.md`, and
`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
(`Test-PublicSubagentSkillPath`, lines 317-322 and 1325) already skips resolved
public subagent `SKILL.md` paths from `match` rows when `references/worker.md`
exists. All three cited skills have `references/worker.md`, yet on 2026-11-29
`/next-plan-checkpoint-review` still flagged the `agent-harness` dispatch read
under its isolation lens
(`.agents/skills/next-plan-checkpoint-review/references/worker.md`, steps
12-13); the two 2026-11-24 ledger rows record the reads and proposed bounds
without identifying the review source. How the checkpoint review produced the
2026-11-29 finding and why main performed the broad dispatch reads are not yet
confirmed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: ea3c70cb-3e44-4e14-a7be-570d321ecad8
- Worktree/branch UUID: 008b2f34-64cc-461c-85d1-4545ab204663
- Session branch: agy/008b2f34-64cc-461c-85d1-4545ab204663
- Worktree: .agy\worktrees\BrokenEngine\008b2f34-64cc-461c-85d1-4545ab204663
- Landing ref: agy/008b2f34-64cc-461c-85d1-4545ab204663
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
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and, on Claude
or agy, the recorded conversation session ID; a Codex review supplies the client
and that review ref only. Then make the smallest fix inside the `## In scope`
boundary below. If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

Author's recommendation: first verify how `/next-plan-checkpoint-review`
produced the finding given that `Get-TranscriptProjection.ps1` line 1325 skips
resolved public subagent `SKILL.md` paths from `match` rows, and verify why
main read wide ranges (such as `agent-harness/SKILL.md:1-100`) before
dispatching. Then bound main's delegated `SKILL.md` dispatch reads in
`.agents/references/change-workflow.md` and
`.agents/references/subagent-reporting.md` to the specific public sections
needed to decide, prepare, and route a dispatch (for example `## When to use`,
`## Inputs`, and `## Handoff`) rather than whole-file or wide-range reads such
as lines 1-100, and never private `references/worker.md`, so main does not pull
worker-oriented prose into context. Change checkpoint-review filtering or
projection only if root-causing confirms a defect in how the finding was
produced. Rationale: silencing checkpoint reporting alone would leave the
recorded broad dispatch reads unchanged.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/references/subagent-reporting.md`
- `.agents/skills/next-plan-checkpoint-review/references/worker.md`
- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix, confined to
  `.agents/references/change-workflow.md` (`### Subagents` and dispatch rules)
  and `.agents/references/subagent-reporting.md`
  (`## Pre-dispatch inventory and bounded reading`), plus
  `.agents/skills/next-plan-checkpoint-review/references/worker.md` (steps
  12-13) and
  `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
  only if root-causing confirms a defect in how checkpoint review produces or
  filters those findings.

## Out of scope

- The landed change the session produced.
- Individual skill `SKILL.md` or `references/worker.md` rewrites outside
  `/next-plan-checkpoint-review`.
- Unrelated skills/scripts; any transcript path or transcript text in the repo.

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior: main's delegated-skill reading rule and
checkpoint-review projection/isolation lens); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths. No
C++, shader, build, `.pack`, replay, wire, or live-verification exposure.

## Acceptance criteria

- Static and review verification (`Invoke-StaticChecks.ps1`,
  `/coherence-review`, and `/progressive-disclosure-review`) confirms that
  `.agents/references/change-workflow.md` and
  `.agents/references/subagent-reporting.md` state one consistent
  section-bounded rule for main's reads of delegated skill `SKILL.md` files
  during dispatch — permitting bounded reads of only the specific public
  sections needed to decide, prepare, and route a dispatch (for example
  `## When to use`, `## Inputs`, and `## Handoff`), excluding whole-file or
  wide-range reads such as lines 1-100 and private `references/worker.md` — and
  that any checkpoint-review defect confirmed by root-causing is fixed in
  `/next-plan-checkpoint-review`.
- If root-causing leads to a change in
  `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
  or checkpoint-review projection logic, a deterministic synthetic transcript
  fixture test reproduces the confirmed projection defect before the fix and
  asserts the exact expected emitted and suppressed projection rows after the
  fix, covering the specific path and read-width case the confirmed defect
  involves rather than substituting an unrelated `references/worker.md` read,
  plus a same-path control (including multiple permitted section reads in one
  checkpoint span) asserting suppression for permitted section reads.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every row
  the change triggers passing.

Pre-landing acceptance is settled by the diff, static checks, and reviews (plus
the synthetic fixture above when projection logic changes). Live non-recurrence
is confirmed only on representative dispatches made after main has loaded the
revised rule, by inspecting main's read selectors directly rather than relying
on checkpoint silence.

## Notes

Consolidates the three-row
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key: owner
`.agents/references/change-workflow.md`, symptom `main reads delegated skill
SKILL.md files in full instead of letting the reviewer read the cited skill`.
