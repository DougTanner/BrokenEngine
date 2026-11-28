<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-28T18:01:16.797Z","dependsOn":[]} -->
# Bring the /next-plan skill body under its size threshold

## Context

`/progressive-disclosure-review` measures each changed `SKILL.md` body with
`.agents/scripts/Measure-Tokens.ps1` and requires a body over the threshold in
`.agents/skills/progressive-disclosure-review/references/worker.md` step 5 to
state why its detail cannot move to a reference or script.

Gap, a pre-existing accepted Medium review finding: the
`.agents/skills/next-plan/SKILL.md` body (from line 9, after the frontmatter)
measures about 5,200 `bt-token-v1`, above that threshold, and states no
reason. It was already over the threshold before the change that surfaced the
finding, which added 16 tokens to step 6.

By section, the body's largest parts are `## Steps` (lines 36-198, about
2,480 tokens), `### Implementation approval` (lines 215-275, about 1,130), and
`### Post-checkpoint outcomes` (lines 199-211, about 650). Two blocks there
govern rare routes main reads only when they occur:

- the `### Post-checkpoint outcomes` table, read when a run ends on one of its
  rows;
- the split-question deferral paragraph at the end of
  `### Implementation approval` (lines 258-275, from "A yes to step 4's split
  question"), read only when the user says yes to a stage split.

## Design

Recommended (the author's choice; rationale: both blocks are rare-route
detail, the skill's own `## References` already routes rare claim branches to
`references/claim-exceptions.md`, and moving both brings the body under the
threshold with margin, where moving either alone does not):

1. Move the `### Post-checkpoint outcomes` table into a new
   `.agents/skills/next-plan/references/post-checkpoint-outcomes.md`, leaving
   in `SKILL.md` one sentence routing a run's ending to it, and repoint every
   citation of that table, by heading name or by the
   `../SKILL.md#post-checkpoint-outcomes` anchor, to the new file: inside
   `SKILL.md`, in `references/claim-exceptions.md`,
   `references/claim-results.md`, and `references/run-checkpoint.md`, and in
   `.agents/skills/finalize-changes/SKILL.md`.
2. Move the split-question deferral paragraph into a new section of
   `.agents/skills/next-plan/references/claim-exceptions.md`, leaving one
   sentence in `### Implementation approval` routing a yes to it.
3. Add both files to the skill's `## References` list as needed.

Move the text without changing what it directs; reword only the sentences the
move needs.

Change Workflow tier: Tier 1 — the trigger is documentation: instruction prose
moves between files of one skill with no behavior change. No script, C++,
shader, build, or live-verification exposure.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/claim-exceptions.md`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/next-plan/references/run-checkpoint.md`
- `.agents/skills/next-plan/references/post-checkpoint-outcomes.md` (new)
- `.agents/skills/finalize-changes/SKILL.md`

## In scope

- `### Post-checkpoint outcomes` and the split-question deferral paragraph of
  `### Implementation approval` in `next-plan/SKILL.md`, and the citations of
  either in the skill.
- The new reference file and the new `claim-exceptions.md` section.
- The citations of the moved table in `claim-exceptions.md`,
  `claim-results.md`, `run-checkpoint.md`, and
  `.agents/skills/finalize-changes/SKILL.md`.

## Out of scope

- Any change to what a moved rule directs.
- Every other section of `next-plan/SKILL.md` and its other references.
- The threshold and `Measure-Tokens.ps1`.

## Acceptance criteria

- `Measure-Tokens.ps1` on the `next-plan/SKILL.md` body reports a count under
  the threshold in `progressive-disclosure-review/references/worker.md`
  step 5.
- `Find-SkillInboundReferences.ps1 -SkillName next-plan` reports no citation
  of a moved heading in `SKILL.md`.
- `/external-skill-creator` validation passes for `next-plan`, and the
  static-checks runner passes for the changed files.

## Notes

- Body measurements above are from the tree in which the finding was filed;
  re-measure before moving.
