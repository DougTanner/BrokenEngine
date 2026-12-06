<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:00:58.606Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/references/change-workflow.md` — a `do now: yes` follow-up run before landing reclassifies the whole change at its tier

## Context
- `.agents/references/change-workflow.md` `### User Interaction` Footer
  (`:117-139`) marks each unlanded follow-up Plan `do now: yes` or `do now: no`
  in the landing summary. `#### Step 8 — Verify the acceptance table`
  Leftovers, second bullet (`:480-486`): a `do now: yes` Plan the user directs
  before landing is executed as approved scope of the current change,
  regardless of the current change's tier, with reclassification of the whole
  change at the highest applicable tier and every step that tier triggers; its
  Plan file is deleted instead of landing.
- 2026-12-06, b7b04f2a run B: executing a `do now: yes` Plan whose change was a
  14-token prose edit raised the whole change from Tier 2 to Tier 3. It cost
  about 106k tokens of main context: three more review rounds, four session
  syncs, and two six-configuration rebuild sets.
- Proposed by the analysis that filed this Plan: land the current change
  first, then execute the follow-up Plan as its own claim.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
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
First confirm from the current tree that the second Leftovers bullet is what
merges a `do now: yes` Plan into the unlanded change. Only when the transcript
is genuinely needed, in a new session run `/next-plan-review <review ref>` in
bounded friction mode, with the review ref the provenance block above
defines, supplying the recorded client and conversation session ID. Then make
the smallest fix inside the `## In scope` boundary below; if the fix lies
outside it, surface it for re-planning instead of expanding scope.

The author recommends: when the user directs a `do now: yes` Plan at landing,
land the current change as summarized (the Plan lands with it as tracked
content), then claim that Plan by a targeted `/next-plan` claim and execute it
as its own change at its own tier. Rationale: the current change keeps its
tier and finished review rounds, and the follow-up gets the review its own
tier triggers. The footer's `do now:` verdict keeps its meaning (worth doing
now) and its parenthetical "excluding any Plan executed and removed under the
Leftovers do-now rule" goes away with that rule.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `.agents/references/change-workflow.md`

## In scope
- Root-cause confirmation as `## Design` states
- The smallest resulting fix, confined to `change-workflow.md`: the second
  Leftovers bullet of `#### Step 8 — Verify the acceptance table` and the
  Footer bullet of `### User Interaction`

## Out of scope
- The first Leftovers bullet (auto-pull-in): `DeferNonCoreLeftovers.md`
- `/next-plan` claim mechanics and WorktreeCli
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the Change Workflow's landing
order for follow-up Plans). Never embed transcript paths or home paths.

## Acceptance criteria
- `change-workflow.md` routes a user-directed `do now: yes` Plan to its own
  claim after the current change lands, and no longer executes it inside the
  unlanded change.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
