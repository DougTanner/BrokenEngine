# Create follow-up Plans — worker

## Steps

### 1. Prove and consolidate proposals

For every proposal:

1. State the false required condition and its originating criterion, accepted
   finding, or residual.
2. Confirm root cause and unresolved state from current source or direct logs.
   Record durable `path:line`, symbol, and observed behavior evidence (or use
   the applicable `## Rules` substitution).
3. Prove it is pre-existing or outside the approved implementation boundary
   (unless exempt under `## Rules`).
4. Preserve user decisions and the authority order in root `AGENTS.md`
   `### Diagnosis Discipline`; report contradictions.

Group items only when root cause, implementation boundary, invariant, and
verification strategy all match. Split stages by the stage rule in
`Documents/Plans/AGENTS.md` `## Plan files`, and split architectural decisions,
separate subsystems, or meaningfully different risks.

Run the check in
[`duplicate-plan-check.md`](../../../references/duplicate-plan-check.md) with
the paths the proposal's evidence names, and judge each candidate by its
`## Duplicate judgment`. Map the proposal to a judged duplicate unless the
proven unmet acceptance criterion or applicable wrap-up evidence (`## Rules`) is
missing from that plan and requires extending it. When that judgment sends the
extension or mapping of a `primary` duplicate through a session sync, report it
for main-agent routing instead, recording no mapping and deleting no incident
rows for it. A proposal mapped without extension, or one `## Rules` rejects or
reports for main-agent routing, ends at this step.

Done when each proposal ending here records its mapped Plan, rejection reason,
or routing report, with a mapped or rejected tooling-friction proposal's
incident rows deleted, and each other proposal carries the evidence step 1
records — or its applicable substitute under `## Rules` — and a duplicate
decision.

### 2. Draft and classify

Draft only what each proposal's step 3 row permits: a new Plan takes this whole
step; an existing-Plan edit skips the area and filename choice, drafts only the
changes its extension requires, and re-derives the tier trigger when it changes
any prose other than the reciprocal `## Coordination` prose its `dependsOn`
change requires.

Choose the owning area `Documents/Plans/AGENTS.md` `## Plan files` lists and a
concise PascalCase filename; never overwrite a collision. Draft the smallest
decision-complete plan with `# Title`, `## Context`, `## Design`,
`## Critical files`, `## In scope`, `## Out of scope`, `## Acceptance criteria`
when the diff is insufficient, and `## Notes`. Include verified root cause (or
the applicable substitute under `## Rules`), originating gap, implementation
boundary, and applicable determinism/CRC, serialization/`.pack`/`kiVersion`,
replay, wire, affinity, threading, allocation, shader, build, or
live-verification exposure.
When an acceptance criterion is settled by a live `/agent-harness` run, name
the setup that reproduced the observed state (the harness commands or UI
actions, in order, as the observing run recorded them), or state that the
supplied evidence records none. Pre-stage
architectural choices instead of deciding them. Phrase every choice you do make
as the author's recommendation with its rationale rather than in binding
language, per
[`../../../references/authority-order.md`](../../../references/authority-order.md).
Do not add unsupported implementation detail.

Derive the future implementation's Change Workflow Tier 1/2/3 from the highest
risk trigger in [`risk-tiers.md`](../../../references/risk-tiers.md) and record
that trigger in the Plan; a new Plan passes that tier via `-Tier`, and an
existing Plan's metadata `tier` is rewritten as
[`Documents/Plans/AGENTS.md`](../../../../Documents/Plans/AGENTS.md)
`## Git-backed scheduler` directs. Choose dependencies per
[`Documents/Plans/AGENTS.md`](../../../../Documents/Plans/AGENTS.md)
`## Plan files`: a new Plan passes them via `-DependsOn`
([`new-plan-file.md`](../../../references/new-plan-file.md#invocation)), an
existing Plan by step 3's row. Add none for a `## Unresolved decisions`
follow-up. Put other mandatory nondirectional constraints in reciprocal
`## Coordination` sections. Never name a completing `/next-plan` Plan in the
body or add it as a dependency
([`claim-results.md`](../../next-plan/references/claim-results.md#claim-exit-result-fields)).
Do not add score, effort ranking, queue row, request file, or claim data.

For a tooling-friction proposal, draft the body from
[`tooling-friction-plan-template.md`](tooling-friction-plan-template.md).

Done when each new Plan's body file exists with its tier trigger, and each
existing-Plan edit is drafted for its step 3 row, with its tier trigger when
this step's opening requires one.

### 3. Apply exactly one case

| Case | Tracked Plan bytes | Completion route |
|---|---|---|
| New Plan | Run `New-PlanFile.ps1` as [`new-plan-file.md`](../../../references/new-plan-file.md) `## Invocation` and `## Result` document it to write the final Plan; it mints the marker and never overwrites an existing path. | Take the tree validation from the script's folded result; route through `/finalize-changes` only when a landing gate applies. |
| Existing Plan | Edit the live tracked Plan directly, including reciprocal Coordination prose; preserve every marker byte outside the `dependsOn` array and `tier`. | Validate and finalize the tracked edit. |

After editing an existing tracked Plan, run the scheduler-state check as
[`Documents/Plans/AGENTS.md`](../../../../Documents/Plans/AGENTS.md) documents
it. If it reports `worktree-cli.missing`, stop and report that authorized
primary maintenance through `/compile` is required. Require `status: valid` and
`code: ok`; record its `notices` and `healedClaims`. Never inspect machine-local
claims.

Once the row's route is taken, run the static-checks runner as
[`change-workflow.md`](../../../references/change-workflow.md)
`#### Step 5 — Run targeted pre-review checks` documents it, with the brief's
`Baseline` as the baseline SHA; the runner owns the limit. Rewrap in place
every `line-length` failure it reports in a Plan you wrote or edited, leaving
the metadata line byte-for-byte, and rerun until that row reports no failure in
those Plans. Failures in other files and other rows stay main's Step 5 work.

Never create a request file, row, score, claim, or a commit that publishes a
row.

Done when exactly one row's route was taken for each proposal reaching this
step, any incident rows deleted, and a runner run after your last rewrap reports
no `line-length` failure in a Plan you wrote or edited.

## Rules

- This skill owns the decision on each proposed follow-up, grouping, duplicate
  detection, area and filename placement, collision handling, dependencies,
  metadata, and Coordination decisions; callers supply evidence, not those
  decisions.
- Inspect missing facts; never invent evidence or behavior.
- Never cite a `Temp/` file in a Plan body you write or edit — a new Plan, a
  tooling-friction body, or a prose edit to an existing Plan: a session that
  claims the Plan works in another worktree and cannot read this session's
  gitignored scratch files. Restate such evidence as the durable facts it
  holds — tracked `path:line`, symbol, and observed behavior.
- When the Plan needs the file itself, copy it into the Plan's support folder
  under [`Documents/Plans/AGENTS.md`](../../../../Documents/Plans/AGENTS.md)
  `## Plan files`, stage the copy with `git add --`, which refuses an ignored
  path, and cite the copy. The copy meets each of these conditions:
  - it carries no absolute path;
  - it carries no transcript path or transcript text;
  - its relative links resolve from the support folder;
  - a text copy ends with a newline;
  - a text copy carries no trailing whitespace.

  Content that breaks a condition is not copied: restate it in the Plan body as
  tracked facts instead.
- Read `Documents/AGENTS.md` and `Documents/Plans/AGENTS.md` completely. Their
  current Plan shape, metadata, dependency, and Coordination rules override this
  skill. This skill creates only the follow-up Plans
  [`../SKILL.md`](../SKILL.md) `## When to use` admits (for a backed-out
  capability, describe the deferred capability accurately rather than disguising
  it as debt). Report any other capability addition for main-agent routing by
  the deciding test in `Documents/AGENTS.md` `## Planning Trees`.
- Reject each proposal class [`../SKILL.md`](../SKILL.md) `## When to use`
  excludes, stating why.
- A proposal that arrives with the rows of one key of
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` is a
  tooling-friction proposal, a separate category; this worker deletes those
  rows as that file's header directs.
- For a tooling-friction proposal or any proven reproducible problem whose
  evidence cannot confirm root cause (confirmed root causes keep the full bar):
  observed symptom and evidence substitute for confirmed root cause across
  `## Steps` and these rules, using the investigation portion in
  `Documents/Plans/AGENTS.md` `## Plan files` and deferring root-cause proof to
  the fix session via `## Design`. Grouping keys on the symptom; duplicate
  detection follows `duplicate-plan-check.md` `## Duplicate judgment`. For
  tooling-friction, the incident rows (owner, symptom, evidence) also substitute
  for the unmet criterion or residual, the grouping key is the incident key,
  and pre-existing/out-of-scope proof verifies the owner is outside any claimed
  Plan's `## In scope` (inside is an in-scope blocker, rejected as a friction
  follow-up).
- For a standing-landing, `/save-plan`, or Review and resolve correctness
  wrap-up follow-up (`../SKILL.md` `## When to use`), durable event evidence —
  affected paths (tracked paths for a Review and resolve correctness wrap-up),
  reviewed source revision if any, and observed change, pending check, open
  question, or (for a wrap-up) originating finding (plus original criterion
  when one exists), observed failure, and verified removal on a back-out (no
  unborn landing hash; `/save-plan` companions require the selected
  repository-relative target path in brief and Plan before the file exists) —
  substitutes for the pre-existing/out-of-scope proof and unresolved-in-source
  requirement (and for confirmed-root-cause proof on standing-landing,
  `/save-plan`, and verified back-out items with known follow-up scope, even
  when diagnosis established neither root cause nor reproducer), keyed on paths
  and item, keeping the Plan self-contained from a fresh worktree. Review and
  resolve correctness wrap-ups for defect fixes still follow the preceding
  bullet for root-cause proof vs. the investigation route; every wrap-up records
  that durable evidence in the Plan, and a back-out Plan also names the deferred
  capability. Draft a decision-complete Plan when
  the fix or deferred scope is known; for standing-landing user checks/judgment
  or `/save-plan` companions, draft `## Unresolved decisions` per
  `Documents/Plans/AGENTS.md` `## Plan files`: a standalone user check carries
  its procedure and expected result there and requires the user's observed
  result as completion evidence (never defaulted by generic `/next-plan`
  approval).
- Plan files and the metadata line that must be their very first bytes are
  ordinary tracked Git content; write them directly, with or without a live Plan
  claim. `Documents/Features` remains manual and is not an alternate
  executable-Plan store.
- Report a written Plan as tracked content; do not describe it as claimed or
  landed until that has actually happened.
