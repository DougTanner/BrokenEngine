<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:00:26.690Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/scripts/SessionChangeInventory.psm1` — a round after a `check` close stays `ordinary` when its printed key set changed, so check passes never happen

## Context
- `Get-ReviewRoundPlan` (`SessionChangeInventory.psm1:1062-1063`; header rule
  at `Get-ChangeWorkflowSteps.ps1:59-60`) makes a round `Kind: check` only
  when the last round closed `check` and every key the round prints, carried
  keys included, has its since point S_k at the last round's snapshot. S_k
  advances only for a key that got a result below High in a round
  (`Get-ReviewRoundKeyFold`, `:990`), so a key printed now but not printed in
  the last round keeps an older S_k and makes the round `ordinary`.
- `-CloseRound` (`Get-ChangeWorkflowSteps.ps1:394`) sets `Next: check` on a
  Medium or Low highest result in an `ordinary` round, which owes yet another
  round; only a `check` round closes `done` there and leaves its accepted Low
  findings neither fixed nor filed (`:413`).
- 2026-12-06, e31f1b2f run 2: review rounds R5, R6, and R7 each returned only
  Low findings. The printed key sets kept changing between rounds, so each was
  `ordinary`, closed `check`, and started another round; the `:413` Low rule
  never applied.
- Proposed by the analysis that filed this Plan: classify a check round from
  whether the reviewed diff is unchanged since the last snapshot, not from
  each printed key's S_k.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- e31f1b2f run 2 — Client: claude;
  Conversation session ID: 8a09199e-1d3e-4ec2-80d3-5c7462d11b42;
  Worktree/branch UUID: e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Session branch: claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Worktree: .claude\worktrees\BrokenEngine\e31f1b2f-796d-4401-bc7d-49712a5b0eda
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
`## Context`: confirm which printed key lacked S_k at the last snapshot in
rounds like e31f1b2f's R5-R7, and why it was printed. Only when the transcript
is genuinely needed, in a new session run `/next-plan-review <review ref>` in
bounded friction mode, with the review ref the provenance block above defines,
supplying the recorded client and conversation session ID. Then make the
smallest fix inside the `## In scope` boundary below; if the fix lies outside
it, surface it for re-planning instead of expanding scope.

The author recommends deciding `Kind` from the diff: a round is `check` when
the last round closed `check` and the bytes changed since the last round's
snapshot are only the fixes made for that round's findings, whichever keys
print. Trade-off: a key printed for the first time in that round gets the
check-pass treatment (its Medium findings filed, its Low findings dropped)
instead of a fix-once pass.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the `Kind` assignment in
  `SessionChangeInventory.psm1` `Get-ReviewRoundPlan` and the `Kind` sentence
  of the `Get-ChangeWorkflowSteps.ps1` header

## Out of scope
- Closing an ordinary Low-highest round `done`, words-key ordering, and the
  Tier-3 `/adversarial-review` owing rule: `CutReviewRoundCost.md`
- The `-CloseRound` `Next` rule and check-round filing
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the round planner). The chain
reading rule (`Get-ChangeWorkflowSteps.ps1` header) still requires each close's
`Next` to match what `-CloseRound` gives for the recorded `Kind`. Never embed
transcript paths or home paths.

## Acceptance criteria
- After a round closes `check` and only that round's fixes change the session,
  the next round is `Kind: check` even when it prints a key the last round did
  not print, and a Low-only result there closes `done`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
