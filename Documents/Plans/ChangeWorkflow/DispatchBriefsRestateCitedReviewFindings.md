<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T23:27:45.781Z","dependsOn":[],"tier":2} -->
# Fix: grill, review-round, and resolve-findings briefs restate review remedies

## Context
Main's dispatch briefs and continuation capsules keep paraphrasing the remedy,
rejection rationale, or verdict implications of accepted review findings beside
the saved review output they cite, although
`.agents/references/subagent-reporting.md` `## Task brief` (lines 74-87)
already requires citing each readable review output by path plus finding ID,
keeping only IDs, dispositions, and required fields inline, and passing each
`/verify-external-claims` claim as one inline
`<claim ID> — <exact proposition> — <verdict> — <main's disposition>` row. The
cost is duplicated context in main and the worker, and a paraphrase that can
drift from the reviewer's finding.

Workflow-incident key `.agents/skills/next-plan` / "Main Tier-3 grill and
adversarial briefs restate accepted audit-finding remedies and rejection
rationale inline instead of citing the audit output and decision rows" reached
four entries, all 2026-12-11 (records
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents/43afedefe8f78338.json`,
`89bdbb014bd1e423.json`, and `9e088443b5d69881.json`, readable at commit
`8b6fa5d21` and deleted by `7bcf5b514`, which recorded the fourth entry in Plan
prose):

- `claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6` (recorded by `b5f50bf93`, a
  Tier-3 `/next-plan` run): the `/external-grill-plan` round 1 dispatch and the
  main-written `/adversarial-review` prompt restated accepted remedies instead
  of sending accepted finding IDs and citing the `/plan-audit` output and the
  grill `## Decision` rows. That run's tree already held commit `8b6d42b66`,
  whose pointer in `.agents/skills/next-plan/references/tier3-workflow.md`
  (lines 23-25) routes every `## Plan review` send of accepted findings to the
  `/prepare-change` `## Inputs` Plan-review write-in bullet, so the grill round
  restated remedies with the citation form in force.
- `claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79` (recorded by `7bcf5b514`): the
  `tier3-workflow.md` `## Plan review` grill round 1 brief restated an
  external-claim verdict's implications and repository applicability instead
  of passing the exact claim, verdict, and disposition with citations for the
  planner to check; the one-row form at subagent-reporting.md:84-87 already
  covers it.
- `claude/0f7008fb-eee9-45e2-828d-0fc52567d187` (recorded by `fed7d5772`): the
  Review and resolve correctness round-1 adversarial and round-2 shared review
  briefs carried prior findings' rejection reasons and fix descriptions inline
  instead of each prior review output path, finding ID, and disposition.
- `claude/e906c07a-55e1-4312-8be9-736ee93549ea` (recorded by `1c3676eda`): a
  `/resolve-findings` dispatch for a round-1 coherence finding paraphrased the
  finding although the saved review output held it.

Live incident entries under other keys record the same symptom at these sites
(at `f85a8b0f9`): `f9389fec5075e904.json` (`/adversarial-review` prompt carried
prior findings' rationale and evidence inline), `167fc712c63f028b.json`
(`/resolve-findings` brief restated a proven root cause beside its diagnosis
file), and `0ec73c137fc516e1.json` (a Plan-review write-in brief restated audit
remedies), all under
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents/`.

Every dispatch site already points at the rule:
`.agents/skills/next-plan/references/tier3-workflow.md:23-25` (Plan-review
sends), `.agents/skills/adversarial-review/SKILL.md:33-35` (prior findings
cited under `.agents/references/change-workflow.md` `### Subagents`, lines
25-27, which routes to `## Task brief`), and
`.agents/skills/resolve-findings/SKILL.md:29` (accepted findings "per
`## Task brief`"). The grill-round capsule input list at
`.agents/skills/external-grill-plan/SKILL.md:37-40` requires, for a round after
the first, the previous round's `Decision detail file` path plus both
selectors and the recorded answers; those selectors show where decisions are
stored, but no text asks a capsule to cite each grill decision by its
`## Decision` row. The Change Workflow Step 3 Plan-review write-in bullet in
`.agents/references/change-workflow.md` names the `/prepare-change` `## Inputs`
Plan-review write-in form at every tier; that write-in site is outside this
Plan. Why main does not follow the pointers it already has is not determinable
from the tree: root cause is unconfirmed.

## Design
Investigation portion (`Documents/Plans/AGENTS.md` `## Plan files`). First
confirm the root cause. The author recommends starting from the session
transcripts, because the tree states the citation form at every site above:
in a new session run `/next-plan-review <commit>` in bounded friction mode with
client `claude`, once per observing run, using `b5f50bf93`
(`claude/b6869fdf-...`), `7bcf5b514` (`claude/d46ea26a-...`), `fed7d5772`
(`claude/0f7008fb-...`), and `1c3676eda` (`claude/e906c07a-...`). No
conversation session ID was recorded for these runs, and transcripts are
machine-local; when `/next-plan-review` cannot reach a run's transcript,
root-cause that entry from the tree and the recorded symptom instead. Look for
what leads main to paraphrase — for example a pointer reached only indirectly,
a dispatch recipe whose wording asks for a finding's content, an input list
that invites restating (such as "relevant prior findings" or "recorded
answers"), or main composing the brief before reading the cited output's IDs.

Then make the smallest fix inside the `## In scope` region. The author
recommends a fix a program can enforce over more prose (root `AGENTS.md`
`## Directives` instruction changes), and replacing or tightening existing
wording before adding any. Grouping rationale: the four entries share one
symptom against one rule owner, so a single cause and fix may cover every site;
if root-causing shows distinct causes needing different fixes, fix each inside
the region. If the fix lies outside the region (for example a new hook or
script that inspects dispatch prompts,
`.agents/references/subagent-reporting.md` `## Task brief`, or `.agents/skills/prepare-change/SKILL.md` `## Inputs`),
surface it for re-planning instead of widening scope.

## Critical files
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/skills/external-grill-plan/SKILL.md`
- `.agents/skills/adversarial-review/SKILL.md`
- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/references/change-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to: the
  `.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review`
  grill-round dispatch text; the `.agents/skills/external-grill-plan/SKILL.md`
  `## Inputs` round-capsule bullet (previous round's decisions and verdicts);
  the `.agents/skills/adversarial-review/SKILL.md` `## Inputs` prior-findings
  sentence; the `.agents/skills/resolve-findings/SKILL.md` `## Inputs`
  accepted-findings bullet; and, in `.agents/references/change-workflow.md`,
  the `### Subagents` citation bullet and the Review and resolve correctness
  "Starting and closing a round" bullet

## Out of scope
- The Change Workflow Step 3 Plan-review write-in bullet of
  `.agents/references/change-workflow.md` and every other part of that file not
  named in `## In scope`
- `.agents/references/subagent-reporting.md` and
  `.agents/skills/prepare-change/SKILL.md`, which own the citation rule
- Worker handoffs that restate content (a different symptom, recorded under
  other incident keys)
- Deleting or editing any incident record under
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents/`
- Unrelated skills or scripts; any transcript path, transcript text, or home
  path in the repository

## Risk tier and invariants
Tier 2: an instruction-file edit that changes agent behavior with net text
possibly added (`.agents/references/risk-tiers.md`), confined to Change
Workflow instruction text; no determinism, protocol, layout, threading, or
trust surface. Escalate if the fix reaches build/bootstrap coordination that
can block other sessions. The citation rule keeps its single owner,
`.agents/references/subagent-reporting.md` `## Task brief`; edited sites point
at it and copy none of its content. A `.agents/references/change-workflow.md`
edit keeps every injected session-context part within
`$script:MaximumPartCharacters` in
`.agents/scripts/Write-SessionWorkflowContext.ps1` and leaves the four
`session-context-part` marker lines unchanged. Never embed transcript paths or
home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocations:
  a Tier-3 `/external-grill-plan` round capsule, a Review and resolve
  correctness review-round brief, an `/adversarial-review` prompt, and a
  `/resolve-findings` brief each cite every accepted or prior finding by review
  output path and finding ID, cite each grill decision by its `## Decision`
  row, and pass each external-claim verdict as the one inline `## Task brief`
  row, keeping only dispositions, verdicts, and user decisions inline. Settled
  by reading the edited text against the root cause the investigation
  confirms; recurrence is observed only by a later run's checkpoint review.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing

## Notes
The entries' evidence selectors name gitignored scratch files of the observing
sessions, which a claiming worktree cannot read; the incident records above
carry the durable symptom text.
