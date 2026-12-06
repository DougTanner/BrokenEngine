<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:09:18.835Z","dependsOn":[],"tier":2} -->
# Allow plan-alternatives candidates with fewer than three critical files

## Context

`/plan-alternatives` researchers must name a candidate's critical files with a
fixed minimum of three:

- `.agents/skills/plan-alternatives/SKILL.md` `## Handoff` declares the row
  `Critical files: <3-5 repository paths>`.
- `.agents/skills/plan-alternatives/references/worker.md` `## Steps` step 3
  says "Name the candidate's concrete mechanism and the 3-5 critical files it
  changes", and drops a candidate it cannot name that way.

The same worker's step 2 lists "do nothing" as a valid Remove-the-need
candidate (`worker.md` `## Steps` step 2, the `Remove the need` axis), and
`.agents/references/plan-alternatives.md` treats a do-nothing choice as a user
option. A do-nothing candidate changes zero files, and a small viable candidate
can change one or two, so the minimum contradicts the axis definition and can
force a researcher either to pad the row or to drop a viable smaller candidate.

Observed on 2026-12-04 (session `agy/86a77b40-67d2-430b-9177-3eb589c1065e`,
recorded under the `.agents/skills/plan-alternatives` key of
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`): on the Reuse
axis, a researcher returned a candidate changing two paths, which the user then
selected; the researcher had to depart from the 3-5 rule to present it. A
2026-12-06 `/external-skill-creator` validate-mode review of
`.agents/skills/plan-alternatives` raised the same contradiction as a High
finding. The minimum predates both observations.

Root cause: the row's lower bound of three was written for a typical change
and never reconciled with the do-nothing candidate or small candidates.

## Design

Recommended (author's recommendation): keep the upper bound, which bounds the
handoff size, and remove the lower bound.

- `SKILL.md` `## Handoff`: change the fence row to
  `Critical files: <1-5 repository paths, or none for a do-nothing candidate>`.
- `worker.md` `## Steps` step 3: name "the up to 5 critical files it changes
  (`none` for a do-nothing candidate)" in place of "the 3-5 critical files it
  changes", keeping the existing Done-when drop rule for an unnameable
  mechanism.

The empty-axis rule in `SKILL.md` `## Handoff` (fence rows after `Candidate`
are `none`) is unchanged; a do-nothing candidate is a returned candidate, not
an empty axis, and only its `Critical files` row becomes `none`.

Rejected: removing both bounds (the upper bound keeps each researcher handoff
under the shared cap and keeps candidates comparable).

## Critical files

- `.agents/skills/plan-alternatives/SKILL.md`
- `.agents/skills/plan-alternatives/references/worker.md`

## In scope

- The `Critical files:` row of the `## Handoff` fence in
  `.agents/skills/plan-alternatives/SKILL.md`.
- Step 3 of `## Steps` in
  `.agents/skills/plan-alternatives/references/worker.md`.

## Out of scope

- Axis definitions, comparison, user presentation, and the
  `.agents/references/plan-alternatives.md` reference.
- Other handoff rows and the shared handoff cap.
- Deleting the `.agents/skills/plan-alternatives` rows of
  `WorkflowIncidents.md`; that file's own header governs its rows.

## Acceptance criteria

- No text under `.agents/skills/plan-alternatives/` requires a minimum of
  three critical files.
- A do-nothing candidate can return `Critical files: none` and a one- or
  two-path candidate satisfies both the handoff row and worker step 3.
- `/external-skill-creator` validate mode passes for
  `.agents/skills/plan-alternatives`.

## Notes

Risk trigger: Tier 2, one workflow tool's handoff contract (one skill's
researcher output); no runtime, determinism, wire, serialization, or build
exposure.
