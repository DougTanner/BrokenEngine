<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:01:30.442Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/finalize-changes` — main reads the overflowed preparation handoff and the whole `### Landing confirmation` section at every landing

## Context
- `.agents/skills/finalize-changes/SKILL.md` `## Handoff` (`:92-116`) adds
  many rows to the shared handoff (finalization, objective, checkout,
  lock/reconcile/sign-off/landing status, SmartGit launch, `Plan files
  unblocked now:`) and the landing summary main presents. The shared form
  (`.agents/references/subagent-handoff.md` `## Handoffs`) moves material past
  the cap `$script:HandoffCharacterCap` sets in
  `.agents/scripts/Invoke-SubagentStopHook.ps1` to a `Temp/` file.
- `### Landing confirmation` (`:118-267`) is about 10k characters and covers
  every landing case (standing confirmation skip, summary, `(d)` pause,
  AgentTools pause warning, mixed engine and private-project handoffs, and
  recovery); main reads it to act on the handoff.
- b7b04f2a run A and other runs of the four observed sessions: at each landing
  main read the preparation handoff's overflow file (about 8k characters) and
  the whole `### Landing confirmation` section (about 10k).
- Proposed by the analysis that filed this Plan: the finalizer returns the
  landing summary inline.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- b7b04f2a run A — Client: claude;
  Conversation session ID: 3ecd56d4-8114-447f-90c2-452954b454e4;
  Worktree/branch UUID: b7b04f2a-1867-4010-b1b6-6e22790dec7f;
  Session branch: claude/b7b04f2a-1867-4010-b1b6-6e22790dec7f;
  Worktree: .claude\worktrees\BrokenEngine\b7b04f2a-1867-4010-b1b6-6e22790dec7f
- Observed in an earlier session: every entry above is an observing session's,
  not the recording session's. The recording session did not attribute each
  observing session's landed commit hash; the reviewing session resolves it
  from that session's landings on primary and passes that hash as the review
  ref, never the observing branch, which worktree reuse moves past its
  landing.
- Landing ref: the recording session's branch
  claude/dfd806c6-114c-4c20-81ae-eabf93bd0e71, which survives exactly as long
  as its worktree. To find the commit that added this Plan, run
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when the ref is gone or the command prints nothing; review a
  result only when it is attributable to one session alone, never an aggregate
  or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktrees recorded
  above: Claude review requires the conversation session IDs above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`: which handoff fields pushed the preparation handoff past the
cap, and which parts of `### Landing confirmation` main needs for each case.
Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below; if the fix lies outside it, surface it for re-planning instead
of expanding scope.

The author recommends: the handoff carries, within the cap, the landing
summary text main presents as is, plus one row naming which landing case
applies; reconciliation and acceptance-table detail stays in the overflow
file for workers only; and `### Landing confirmation` is split so main reads
only the subsection for that case.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `.agents/skills/finalize-changes/SKILL.md`
- `.agents/skills/finalize-changes/references/worker.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `finalize-changes/SKILL.md`
  `## Handoff` and `### Landing confirmation`, and the worker step that
  writes the preparation handoff

## Out of scope
- Landing scripts, locks, receipts, and the acceptance table's contents
- The shared handoff cap
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the finalizer's handoff and
main's landing instructions). Never embed transcript paths or home paths.

## Acceptance criteria
- A `/finalize-changes` preparation handoff fits the cap with the landing
  summary inline, and main presents it without opening the overflow file or
  reading `### Landing confirmation` beyond the subsection for its case.
- `/external-skill-creator` validate passes for the changed skill package.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
