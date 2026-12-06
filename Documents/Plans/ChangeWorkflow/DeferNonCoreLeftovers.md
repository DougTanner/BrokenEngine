<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:00:48.918Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/references/change-workflow.md` — Step 8 Leftovers pulls non-core leftovers into the active change without asking, lengthening review rounds

## Context
- `.agents/references/change-workflow.md` `#### Step 8 — Verify the acceptance
  table` Leftovers, first bullet (`:470-479`): until `-CloseRound` emits
  `(auto-pull-in halted)`, a proven small leftover (Tier 1 or 2, bounded,
  decidable from evidence in hand) is fixed inside the current change "without
  asking", reclassifying the change and running every step its tier triggers.
  The halt marker prints only once the diagnosis trigger has fired
  (`Get-ChangeWorkflowSteps.ps1:407`; header `:105-106`), which needs a key's
  Critical or High results three rounds in a row.
- 2026-12-06, e31f1b2f run 2: a pre-existing agent-harness documentation issue
  plus two related fixes were pulled in and ran across three review rounds
  (main context 172k to 273k), and were then filed as a follow-up Plan anyway.
- 2026-12-06, b7b04f2a run B: one more leftover was pulled in during the
  review rounds.
- User direction recorded by the session that filed this Plan: "we should be
  more aggressive about deferring to followup plans, if not fundamentally core
  to the task". At minimum, auto-pull-in stops once review rounds start.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- e31f1b2f run 2 — Client: claude;
  Conversation session ID: 8a09199e-1d3e-4ec2-80d3-5c7462d11b42;
  Worktree/branch UUID: e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Session branch: claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Worktree: .claude\worktrees\BrokenEngine\e31f1b2f-796d-4401-bc7d-49712a5b0eda
- b7b04f2a run B — Client: claude;
  Conversation session ID: fcfed1c4-8d55-46a7-ad7f-4bcf4b9ec74b;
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
First confirm from the current tree that the Leftovers first bullet and the
`(auto-pull-in halted)` marker are the only route that pulls a non-core
leftover into the active change. Only when the transcript is genuinely needed,
in a new session run `/next-plan-review <review ref>` in bounded friction
mode, with the review ref the provenance block above defines, supplying the
recorded client and conversation session ID. Then make the smallest fix inside
the `## In scope` boundary below; if the fix lies outside it, surface it for
re-planning instead of expanding scope.

The author recommends following the user's direction in full: replace the
auto-pull-in bullet so every proven leftover not fundamentally core to the
task goes through `/create-follow-up-plans`, and define core as a fix an
approved acceptance criterion or invariant of the active change needs. With
no auto-pull-in left, the `(auto-pull-in halted)` marker and its header text
in `Get-ChangeWorkflowSteps.ps1` go away. The fallback the user named as the
minimum, ending auto-pull-in once the first review round starts, is the option
to present if preparation finds the full rule removes a case the user wants
kept. A leftover the user directs into the change stays approved scope.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `.agents/references/change-workflow.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope
- Root-cause confirmation as `## Design` states
- The smallest resulting fix, confined to: the first Leftovers bullet of
  `change-workflow.md` `#### Step 8 — Verify the acceptance table`; the
  `$leftoversRef` assignment in the `-CloseRound` branch of
  `Get-ChangeWorkflowSteps.ps1` and the header sentence describing it

## Out of scope
- The second Leftovers bullet of `change-workflow.md`
  `#### Step 8 — Verify the acceptance table` (a follow-up Plan the user asks
  to run before landing) and its `### User Interaction` Footer
- The diagnosis trigger and its counting rule
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the Change Workflow's
leftover routing and the step script's close text). Never embed transcript
paths or home paths.

## Acceptance criteria
- `change-workflow.md` no longer fixes a non-core leftover inside the active
  change without the user directing it; such a leftover goes to
  `/create-follow-up-plans`.
- `-CloseRound` output still names the Step 8 Leftovers filing scope and no
  longer prints `(auto-pull-in halted)` when no auto-pull-in rule remains.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
