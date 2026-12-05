<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T22:13:29.093Z","dependsOn":[],"tier":2} -->
# Merge a judged-duplicate executable proposal into the existing Plan in /save-plan

## Context

This Plan names a deferred capability, not a defect: `/save-plan` merging an
executable proposal into the live Plan it duplicates. The change that added the
shared duplicate-Plan check (`.agents/scripts/Find-DuplicatePlanCandidates.ps1`
and `.agents/references/duplicate-plan-check.md`) first included this merge
branch in `.agents/skills/save-plan/SKILL.md` steps 7-10 and `## Handoff`. Three
review rounds then raised rising High findings against it: 2, then 4, then 5
accepted Highs, all on the merge branch, while every other part of that change
converged. Each fix added a prose condition that became the site of the next
finding. The user chose to back the merge out of that change and file it here.
That change lands this Plan, so the shared check this Plan relies on is already
on primary when the Plan is claimed.

Verified removal: in the landed `.agents/skills/save-plan/SKILL.md`, step 7
(`:78-81`) has an executable proposal with a judged duplicate write nothing,
skip steps 8-12, and report each judged duplicate. Steps 8-10 and `## Handoff`
are byte-identical to their text before that change, and the file has no merge
wording.

Fixed decisions to keep (the user's, recorded by the authoring agent per
`Documents/Plans/AGENTS.md` `## Authorship`):

- A duplicate is the judging agent's call ("solving the same problem" or "plans
  that actually should be merged"). `Find-DuplicatePlanCandidates.ps1` only
  lists likely candidates, and `/save-plan` and `/create-follow-up-plans` stay
  separate skills.
- Merge only when the merged Plan stays among engine Plans or within the same
  private project. Otherwise save the proposal beside the duplicate, where it
  may `dependsOn` the duplicate.

Backed-out design, restated because it is not on primary:

- Step 7: after judging every candidate, take one outcome. If a judged
  duplicate already holds everything the proposal adds, write nothing. If not,
  merge into one judged duplicate whose merged Plan still belongs where it is.
  Its path replaces step 6's choice, and steps 8-9 edit it instead of creating
  a file. Otherwise save at step 6's path, where the new Plan may `dependsOn`
  the judged duplicates.
- Step 8: draft only the content the duplicate lacks, re-derive its risk
  trigger when that content changes it, and keep the existing `## In scope`
  entries. Route that content's gaps by the executable-Plan gap bullet.
- Step 9: take the Existing Plan row and the scheduler-state check of
  `.agents/skills/create-follow-up-plans/references/worker.md`
  `### 3. Apply exactly one case`. Add to `dependsOn` the proposal's directional
  prerequisites other than the merge target, plus any step-8 companion's path.
- Step 10 does not apply to a merge, and `## Handoff` reports each judged
  duplicate, step 7's outcome, and for a merge its scheduler-state check.

Unresolved requirements the review rounds raised against that design. Design
them together; fixing them one at a time is what churned:

1. Placement. A shared engine path can match an engine Plan while the merged
   scope names private project files, which `Documents/Plans/AGENTS.md`
   `## Plan files` places in the private project. Save-beside must cover every
   pair not in the same tree, including two different private projects. A
   save-beside `dependsOn` on the duplicate is allowed only where those rules
   permit it: an engine Plan never depends on a private Plan, and
   `New-PlanFile.ps1` rejects one with `input.depends-on-invalid`.
2. Prerequisites. The merged `dependsOn` must carry the proposal's directional
   prerequisites, minus the merge target itself. A self-edge is reported as
   `dependency-cycle` (`Tools/WorktreeCli/PlanMetadata.cpp:457`).
3. Cycles through existing edges. A proposal prerequisite that already
   depends, directly or through other Plans, on the duplicate forms a cycle
   when merged, and `Documents/Plans/AGENTS.md` `## Git-backed scheduler`
   excludes every Plan in a cycle. Test the resulting graph before choosing the
   merge, and save beside instead when it would cycle.
4. One outcome. Two judged duplicates can call for conflicting actions (one
   already covers the proposal, another needs an edit). Choose one outcome
   after judging all candidates, then apply it once.
5. Companion ordering. Whether a gap needs a companion Plan depends on whether
   the merged Plan has a blocking `dependsOn`. Decide that from the combined
   (existing plus incoming) prerequisites before writing either Plan. Then add
   the companion's path to the merged `dependsOn` explicitly, so the merged
   Plan waits for the companion's write-back.
6. Landing. A merge edits a tracked Plan, so the landing carries a modified
   (`M`) row. The Save-plan landing exemption `Test-SavePlanOnlyReviewedRows`
   (`.agents/scripts/SessionChangeInventory.psm1:694-701`) admits only
   additions (`A` rows), so landing refuses and owes review rounds
   (`.agents/skills/finalize-changes/references/landing-acceptance-table.md`
   `## Reviewed diff and authorization`). The backed-out step 12 treated that
   refusal as completion.
7. No restated sync rule. Rely on `.agents/references/duplicate-plan-check.md`
   `## Duplicate judgment` for the sync and recheck before editing a `primary`
   duplicate. Do not restate it in `/save-plan`.
8. Script-computed `dependsOn`. The merged array is a path-set operation over
   the existing `dependsOn`, the proposal's prerequisites, the merge target,
   and any companion path. Have a script compute it, and keep the choice of
   prerequisites in the skill.

## Design

The author recommends this design, for the executing session's planning to
confirm or replace (`.agents/references/authority-order.md`):

- `/save-plan` step 7 judges every candidate, then picks exactly one outcome in
  this order: covered (write nothing, report the duplicate); merge into the
  single chosen duplicate when requirement 1's placement holds and requirement
  3's cycle test passes; otherwise save beside it at step 6's path, with a
  `dependsOn` on the duplicate only where requirement 1 permits.
- Requirements 2, 3, 5, and 8 go in one new read-only script under
  `.agents/scripts/`. It takes the merge target, the proposal's prerequisite
  paths, and an optional companion path. It returns the merged `dependsOn`
  (target removed, companion added, unique and ordinally sorted, as
  `Documents/Plans/AGENTS.md` `## Git-backed scheduler` requires), whether
  that array blocks bare `/next-plan` selection, and whether the target is
  reachable from any added prerequisite through live Plan metadata (a cycle).
  Rationale: each requirement is a decision a program can make, and the review
  churn came from encoding them as prose conditions.
- Step 8 asks the script whether the merged array blocks before deciding on a
  companion. Step 9 writes the script's array through the Existing Plan row.
- Requirement 6: the merge path runs the owed review rounds and resumes
  landing before reporting the merge complete, leaving the additions-only
  exemption unchanged. Rationale: an edit to a live Plan changes reviewed
  scheduler content. The alternative, widening `Test-SavePlanOnlyReviewedRows`
  to admit modified Plan rows, changes the landing inventory, which another
  subsystem owns, and raises the tier to 3.
- `## Handoff` reports each judged duplicate, the chosen outcome, the script's
  result, and for a merge the scheduler-state check.

## Critical files

- `.agents/skills/save-plan/SKILL.md` — steps 7-12 and `## Handoff`.
- `.agents/scripts/` — one new script computing the merged `dependsOn` and
  its blocking and cycle results.
- `.agents/references/duplicate-plan-check.md` — read-only;
  `## Duplicate judgment` owns the duplicate definition and sync rule.
- `.agents/skills/create-follow-up-plans/references/worker.md` — read-only;
  `### 3. Apply exactly one case` Existing Plan row.
- `.agents/scripts/SessionChangeInventory.psm1` — read-only under the
  recommended design; `Test-SavePlanOnlyReviewedRows`.
- `Tools/WorktreeCli/PlanMetadata.cpp` — read-only; dependency-cycle rule.

## In scope

- `.agents/skills/save-plan/SKILL.md`: the executable-Plan bullet of step 7, a
  merge bullet in steps 8 and 9, the step 10 completion clause, step 12's
  landing completion for a merge, and the duplicate-outcome text in
  `## Handoff`.
- One new script under `.agents/scripts/` as `## Design` describes it, with its
  header comment owning arguments and result.

## Out of scope

- `.agents/scripts/Find-DuplicatePlanCandidates.ps1` and
  `.agents/references/duplicate-plan-check.md`.
- `.agents/scripts/SessionChangeInventory.psm1` and the Save-plan landing
  exemption, unless planning replaces the recommended review-round route.
- `/create-follow-up-plans` and `/finalize-changes` duplicate handling;
  merging the two skills.
- Merging into `Documents/Features/` or `Documents/Investigations/` documents.
- WorktreeCli scheduler behavior.

## Acceptance criteria

- `/save-plan` with one judged duplicate in the same tree whose merged scope
  stays in that tree edits the existing Plan. The edit keeps its `createdUtc`
  and existing `## In scope` entries, and its `dependsOn` is the script's
  array. The scheduler-state check reports `status: valid`, `code: ok`.
- The script, run on live Plans, excludes the merge target from its array,
  includes a supplied companion path, and reports a cycle when a supplied
  prerequisite already depends on the target.
- `/save-plan` saves beside the duplicate, writing no edit to it, when the
  merged scope would move between engine and private trees or between two
  private projects, or when the script reports a cycle. Any `dependsOn` on the
  duplicate then respects the engine-to-private rule.
- With two judged duplicates, the run applies exactly one outcome.
- A merge's landing does not report complete on the Save-plan exemption's
  refusal. It completes after the owed review rounds pass.
- `Invoke-StaticChecks.ps1 -IncludeUntracked` passes, and the
  `/external-skill-creator` validation of `.agents/skills/save-plan` returns
  VALID.

## Notes

- Tier 2, trigger: one subsystem's tool behavior (`/save-plan`'s write path to
  an existing tracked Plan, plus one supporting script). Choosing the
  exemption-widening route for requirement 6 makes it Tier 3 (spans the
  landing inventory, owned by another subsystem).
- No determinism/CRC, serialization, `.pack`, replay, wire, affinity,
  threading, shader, build, or live-verification exposure.
- The shared check this Plan relies on lands in the same change as this Plan,
  so no `dependsOn` is needed.
