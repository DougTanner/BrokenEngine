<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:01:11.188Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/next-plan` — a user-dictated value tweak at landing reruns Plan review and full review rounds

## Context
- `.agents/skills/next-plan/references/claim-exceptions.md`
  `## Changes requested at landing` (`:95-106`): when the user requests
  changes at the `/finalize-changes` landing confirmation, main re-prepares the
  difference with a `planner` (`/next-plan` step 4, claimed-Plan difference
  re-entry), runs step 5 (Change Workflow Plan review), then step 8
  (implementation and the review rounds at the change's tier) on top of the
  unlanded candidate commit. No case distinguishes a change whose content the
  user dictated exactly.
- 2026-12-06, 16858ab0: five literal values the user dictated, all in one
  header, cost about 69k tokens of main context: three `/plan-audit`
  findings, two builds, and review rounds 9 and 10.
- 2026-12-06, e31f1b2f run 2: user sign-off feedback at landing cost about
  131k tokens across review rounds R5-R8.
- Proposed by the analysis that filed this Plan: a user-dictated literal or
  value change at landing is a Tier 1 edit plus a build and a targeted check,
  with no new Plan review.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- 16858ab0, one run — Client: claude;
  Conversation session ID: 0a07e7cb-af9d-4d18-b65d-d3bf20d4ae9c;
  Worktree/branch UUID: 16858ab0-db14-4272-8192-03e779e90333;
  Session branch: claude/16858ab0-db14-4272-8192-03e779e90333;
  Worktree: .claude\worktrees\BrokenEngine\16858ab0-db14-4272-8192-03e779e90333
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
First confirm from the current tree that `## Changes requested at landing` is
the only route for such a change. Only when the transcript is genuinely
needed, in a new session run `/next-plan-review <review ref>` in bounded
friction mode, with the review ref the provenance block above defines,
supplying the recorded client and conversation session ID. Then make the
smallest fix inside the `## In scope` boundary below; if the fix lies outside
it, surface it for re-planning instead of expanding scope.

The author recommends adding one case to `## Changes requested at landing`:
when the user dictates exact literal values (numbers, strings, or constants
whose new value the user states) and nothing else changes, main skips the
difference re-preparation and the Plan review; one `implementer` writes the
values, a `builder` runs `/compile` when a build input changed, and the check
that settles the affected criterion runs again (a harness check or the user's
visual sign-off). Any other request keeps the current route. Open for
preparation, to put to the user: whether the step script's review rounds still
run for such an edit (landing refuses a candidate the rounds do not cover) or
whether a proven literal-only edit owes no code review key, the way a proven
comment-text-only edit already owes none (`SessionChangeInventory.psm1`
`-Since`).

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure for this Plan's own change.

## Critical files
- `.agents/skills/next-plan/references/claim-exceptions.md`
- Only if preparation and the user choose the literal-only exemption:
  `.agents/scripts/SessionChangeInventory.psm1`

## In scope
- Root-cause confirmation as `## Design` states
- The smallest resulting fix, confined to `claim-exceptions.md`
  `## Changes requested at landing`, plus, only under the exemption choice,
  the `-Since` comment-text-only test in `SessionChangeInventory.psm1`

## Out of scope
- Requests at landing that change behavior beyond dictated values
- `/finalize-changes` landing confirmation mechanics
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the `/next-plan` landing
exception route). Never embed transcript paths or home paths.

## Acceptance criteria
- `## Changes requested at landing` routes a user-dictated value-only change
  through an edit, a build when needed, and the settling check, with no
  re-preparation and no Plan review.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
