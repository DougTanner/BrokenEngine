<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:10:04.697Z","dependsOn":[],"tier":2} -->
# Fix: .agents/references/change-workflow.md — baseline-stale rule reruns pre-edit checks after a sync that changed none of their inputs

## Context

A check marked `before the first edit` runs on the unedited tree, so that its
result describes the code the edits start from. When primary moves before the
first edit, the check runs again. Four sessions report repeating a check whose
result did not change:

- 2026-12-10, `claude/eef2e9df-5d8f-4afa-8208-d3f4274680fb`: the final claim
  refresh (`Invoke-NextPlanClaim.ps1`) synced 15228841f to 1057f5075. The
  session found no island, simulation, or data-format input changed, yet
  repeated a Server build and a harness run. The probe replies and 34 island
  rows matched byte for byte.
- 2026-12-11, `claude/5349d1f1-947a-4c77-9800-7ea741dc7c42`: a claim refresh
  reported no overlapping paths, yet the Release build and the red run were
  repeated. The executable hash was the same and nothing was linked again. The
  entry does not record the synced range.
- 2026-12-11, `claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79`: the final claim
  refresh moved the baseline over metrics-history files only. Three checks were
  repeated with identical results, at the cost of one extra implementer
  dispatch.
- 2026-12-23, `claude/1a1a423d-5816-4c5b-ba06-e9bac80e35be`: claim refreshes
  moved the baseline twice before the first edit of a change to the audio
  streaming harness rig. The rig's sources were unchanged, yet its passed run
  was repeated with matching values, at the cost of three extra builder and two
  extra runner dispatches.

The cause is in the text. `.agents/references/change-workflow.md`
`#### Step 4 — Implement and propagate` calls a check `baseline-stale` when "the
engine baseline SHA or any private project `HEAD` changed before Step 4". It
compares commits and never looks at what changed between them.

The synced ranges are of two kinds, which matters for the fix:

- The 2026-12-11 metrics-history range holds nothing a build or a harness run
  reads.
- The other two known ranges do change engine source. 15228841f to 1057f5075
  changes shaders and `Engine/Source/Graphics/`. In the audio rig session,
  677ab4e6a to dd98d7371 changes shared headers such as `Common/Workbuffer.h`,
  and each of the fast-forwards 84fefd245 to 677ab4e6a and dd98d7371 to
  ac5f9d4e7 changes engine source too. Those checks gave the same result, but
  the synced changes did reach source files of the program or its shared code.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: e92d52e4-44b9-4b6f-a0ef-b50c5c7350c9
- Worktree/branch UUID: 1a1a423d-5816-4c5b-ba06-e9bac80e35be
- Session branch: claude/1a1a423d-5816-4c5b-ba06-e9bac80e35be
- Worktree: .claude\worktrees\BrokenEngine\1a1a423d-5816-4c5b-ba06-e9bac80e35be
- Landing ref: claude/1a1a423d-5816-4c5b-ba06-e9bac80e35be. Worktree reuse moves
  this branch past the landing, so first resolve it to the commit that added
  this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and pass that commit to `/next-plan-review`. When the ref is gone or the
  command prints nothing, run it again without `<ref>`. Review the result only
  when its diff is limited to this session's files; never review an aggregate or
  multi-session squash commit.
- Run any such review before `/cleanup-worktrees` removes the worktree above.

## Design

The author recommends the following, subject to `## Unresolved decisions`.
First confirm the rule still reads as `## Context` quotes it. Run
`/next-plan-review` in bounded friction mode only if the facts above are not
enough.

1. Add one small script, `.agents/scripts/Test-PreEditCheckInputs.ps1`. It takes
   a repository root, the commit the check ran on, and the current commit. It
   lists the paths that differ between the two, with both sides of a rename, and
   prints one JSON object: `reuse`, or `rerun` with the paths that caused it. A
   Git failure or an unknown commit is an error exit, never `reuse`.
2. A path is not an input only when a short list in the script says so. Every
   other path is an input, so a new kind of file causes a rerun rather than a
   wrong reuse. The recommended list is:
   - paths under `Documents/`;
   - Markdown files, except one that `Test-AgentDataInputPath` in
     `.agents/scripts/AgentScriptCommon.psm1` counts as a data input;
   - paths under `.agents/skills/code-quality-metrics/references/history/`.
3. Rewrite the `baseline-stale` words in Step 4 in place. A check whose engine
   baseline or private project `HEAD` moved is stale unless the script reports
   `reuse` for every repository that moved. Compare from the commit the check
   ran on, which its brief already carries, and not from the latest sync, so
   several syncs in a row are all covered.
4. Limit reuse to checks settled by a build or an `/agent-harness` run. Any
   other marked check, such as one that runs a repository script, may read the
   listed files, so it keeps today's rule.

Reuse covers only the recorded result. Deferred, unstarted, and invalidated
checks still run, as Step 4 says today.

## Unresolved decisions

What counts as an input of a check?

- **Option A, everything a build or harness run could read (recommended).** The
  list in `## Design` is the whole test. A program decides it and it never
  reuses a result for changed code. It would have saved the metrics-history
  reruns. It would still rerun the 2026-12-10 and 2026-12-23 checks, because
  their ranges changed source. The 2026-12-11 Release case is unknown, because
  its range is not recorded.
- **Option B, only the files each check declares.** The planner writes each
  check's input paths on the execution card, and the script compares the synced
  range with them. It would likely have saved all the checks with known ranges.
  But the list is a judgment: a change in a shared header or another system can
  alter the result without being listed, and the before and after runs would
  then differ for a reason outside the change. It also adds a card field.

The author recommends A because it keeps the purpose of the check without
relying on a guess. Under A, a rerun after a source change is the rule working
as meant and is no longer this incident. Choose B only if saving those reruns is
worth the chance of a baseline that does not match the starting code. B also
needs `.agents/references/execution-card.md` and
`.agents/skills/prepare-change/SKILL.md`, which are outside `## In scope`, so
choosing it sends this Plan back for re-planning.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/scripts/Test-PreEditCheckInputs.ps1` (new)
- `.agents/scripts/AgentScriptCommon.psm1` (read only: `Test-AgentDataInputPath`)

## In scope

- `.agents/references/change-workflow.md` `#### Step 4 — Implement and
  propagate`: the `baseline-stale` definition in the `Order:` paragraph, and the
  bullet below it on remaining or stale checks if its words need to match.
- `.agents/scripts/Test-PreEditCheckInputs.ps1`: the new script described in
  `## Design`.

## Out of scope

- Which checks are marked `before the first edit`, and what they must prove.
- When the claim is refreshed, and what `Invoke-NextPlanClaim.ps1` reports.
- Reruns after the first edit, review rounds, and landing checks.
- The execution card fields and `/prepare-change` handoff rows.
- Skipping a build because its executable would come out the same.
- The landed change the session produced; any transcript path or transcript text
  in the repository.

## Risk tier and invariants

Tier 2: the change edits an instruction file so that agents behave differently,
and adds one read-only script (`.agents/references/risk-tiers.md`). Escalate if
the fix reaches build or bootstrap coordination.

- A reused result always describes a tree whose build and harness inputs match
  the tree the edits start from.
- When the script cannot decide, the check runs again.
- There is no determinism, CRC, serialization, `.pack`, replay, wire, threading,
  shader, or game build exposure.

## Acceptance criteria

These assume option A.

- For 0c8b849b2 to dec737089, which changes only documents, Markdown, and
  metrics history, the script reports `reuse`.
- For 677ab4e6a to dd98d7371, the script reports `rerun` and names
  `Common/Workbuffer.h`.
- For a commit that does not exist, the script exits with an error and does not
  report `reuse`.
- By reading, Step 4 calls a moved baseline stale only through the script's
  result, compares from the commit the check ran on, covers private project
  clones, and keeps today's rule for checks not settled by a build or harness
  run.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

If a history squash has removed the commits named above, use any two ranges of
the same two kinds.

## Notes

- `sync` in the claim result carries only `to` and `planChanged`
  (`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`, where
  `$projectedSync` is built), so the start of the range comes from the check's
  own brief and not from the claim.
- The change needs no live `/agent-harness` run.
