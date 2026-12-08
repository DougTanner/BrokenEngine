<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:37:52.362Z","dependsOn":[],"tier":2} -->
# Tighten Review-Skill Input and Handoff Contracts

## Context

Three review skills have verified contract gaps in their `## Inputs`,
`## Handoff`, or validation steps that repeatedly caused rejected findings,
brief/handoff permission conflicts, and over-cap handoffs:

1. **`external-skill-creator` validate mode omits approved scope and fixed
   decisions** (`.agents/skills/external-skill-creator/SKILL.md:36-41`,
   `references/semantic-review.md:28-35, 74-77`):
   `## Inputs` for `mode: validate` asks only for `Path`, optional
   `AllowOutsideSkills`, and `Baseline`/`Head`, omitting approved scope and
   fixed user decisions. Recorded incidents:
   - 2026-11-27 (`claude/05c17d41-211a-4fa9-9442-cbd6a9f42321`): round-1
     validate finding judged the skill package against superseded Plan wording
     that the user's pick had overridden, forcing rejection and a round-2 brief
     addition.
   - 2026-12-01 (`agy/cee98aea-5e3d-4bf8-ad22-bea2c9591cda`): validate mode
     raised out-of-scope baseline findings (R4 VS002, R7 VS001) without
     classifying them against approved plan scope, causing churn across rounds.
2. **`coherence-review` `## Inputs` does not distinguish tracked-file
   read-only from combined-mode `Temp/` output**
   (`.agents/skills/coherence-review/SKILL.md:38-58` vs `:77-79`):
   `## Handoff` requires combined mode to write each triggered cleanup skill's
   complete handoff to a `Temp/` file, but `## Inputs` never notes that
   read-only applies to tracked files while combined mode writes that `Temp/`
   file. Recorded incidents:
   - 2026-11-20 (`claude/76739fc5-521a-4c6f-907a-53abe8ac86f7`) and 2026-12-04
     (`agy/6e0a5bfd-e542-4f94-bb76-57daa0a7dec3`): main briefed "no edits to
     any file" on Tier-1 combined dispatches, forcing the reviewer to flag a
     write-scope conflict or exceed the brief to emit the required `Temp/` file.
3. **`adversarial-review` `## Handoff` lacks a multi-round `Traced clean`
   rule** (`.agents/skills/adversarial-review/SKILL.md:64-68`):
   `Traced clean` has no rule for follow-up rounds, so reviewers repeat prior
   rounds' unchanged clean traces inline and exceed the shared 4,000-character
   handoff cap. Recorded incidents:
   - 2026-12-03 (`agy/3e9cb568-be3f-4f23-af51-112426474c77`), 2026-12-04
     (`agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b`, 5,610 chars inline), and
     2026-12-05 (`agy/ba286c29-4695-4016-8d6f-56eb7febe6c0`, 4,863 chars
     repeating Round-1 C++ traces after a docs-only edit).

## Design

The author recommends three small contract tightenings in the owning skill
files:

1. **`external-skill-creator/SKILL.md:36-41` and
   `references/semantic-review.md:28-35, 74-77`**: add optional approved scope
   and fixed user decisions to validate-mode `## Inputs` (required when
   session-scoped in a Tier 2+ review round), and instruct `semantic-review.md`
   to judge changes against those fixed decisions and report out-of-scope items
   as `Residuals` rather than `Findings`.
2. **`coherence-review/SKILL.md:38-58`**: clarify in `## Inputs` (or the
   combined-mode bullet) that the reviewer never edits tracked files, while
   combined mode writes its required `Temp/` cleanup-handoffs file per
   `## Handoff`, so main briefs "no edits to tracked files" rather than
   forbidding all file writes.
3. **`adversarial-review/SKILL.md:64-68`**: state in `Traced clean` that
   follow-up rounds list only newly traced hypotheses inline (citing the prior
   round's saved review output for unchanged retained-stage traces) and move
   long clean-trace lists to an overflow `Temp/` file per `subagent-handoff.md`
   so the handoff stays under the shared character cap.

Rationale: each edit fixes a recurring multi-session friction point directly in
the skill that declares the contract, with minimal prose and no new scripts.

## Critical files

- `.agents/skills/external-skill-creator/SKILL.md`
- `.agents/skills/external-skill-creator/references/semantic-review.md`
- `.agents/skills/coherence-review/SKILL.md`
- `.agents/skills/adversarial-review/SKILL.md`

## In scope

- Updating validate-mode `## Inputs` in
  `.agents/skills/external-skill-creator/SKILL.md:36-41` and scope/decision
  handling in
  `.agents/skills/external-skill-creator/references/semantic-review.md:28-35, 74-77`.
- Clarifying tracked-file read-only vs combined-mode `Temp/` output in
  `.agents/skills/coherence-review/SKILL.md:38-58`.
- Adding the multi-round `Traced clean` conciseness and overflow rule in
  `.agents/skills/adversarial-review/SKILL.md:64-68`.

## Out of scope

- Changing `Validate-Skill.ps1`, `Invoke-Codex.ps1`, or
  `Get-ChangeWorkflowSteps.ps1`.
- Changing `subagent-handoff.md` or other review skills.
- Any C++ or shader changes.

## Risk tier and invariants

- **Tier 2** (instruction changes under `.agents/skills/` that change reviewer
  inputs, scope classification, and handoff behavior).
- Preserves progressive disclosure, existing `SKILL.md` size thresholds, and
  80-column Markdown wrapping.
- Keeps all three skills passing `Validate-Skill.ps1`.

## Acceptance criteria

- `external-skill-creator` validate mode accepts approved scope and fixed user
  decisions and routes out-of-scope baseline issues to `Residuals`.
- `coherence-review/SKILL.md` `## Inputs` makes clear that tracked files are
  read-only while combined mode writes its `Temp/` cleanup-handoffs file.
- `adversarial-review/SKILL.md` `## Handoff` `Traced clean` restricts follow-up
  rounds to newly traced hypotheses and cites prior output or overflow files
  for unchanged/long traces.
- The static-checks runner, invoked per `.agents/references/change-workflow.md`
  (Run targeted pre-review checks), passes every triggered row (including
  `validate-skill` and `line-length`).

## Notes

- Check `coherence-review/references/worker.md` and
  `adversarial-review/references/worker.md` during implementation only to verify
  no wording contradicts the updated `SKILL.md` contracts.
