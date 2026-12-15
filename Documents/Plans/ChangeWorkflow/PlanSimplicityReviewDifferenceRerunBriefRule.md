<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T01:22:30.758Z","dependsOn":[],"tier":2} -->
# Align /plan-simplicity-review difference-rerun bullet with Task brief rules

## Context

`.agents/references/subagent-reporting.md` `## Task brief` (lines 74-87,
narrowed in commit `e2ccd34c7`) owns the subagent brief-citation rule: every
brief cites each readable source once by worktree-relative path + selector
(`line`, finding ID, `##` heading) or SHA, keeps brief framing (`IDs/locators,
dispositions, scope, trigger, short notes, and required fields`) concise beside
the citation, bans pasting verbatim blocks from cited sources, and allows
compact inline evidence only when no readable file holds it.

`.agents/skills/plan-simplicity-review/SKILL.md` `## Inputs` (lines 40-43, the
`Difference rerun` bullet, added in commit `6f12e8753`) still carries a
pre-update inline-only exclusion:

> `with only review trigger and new focus inline`

Two other workflow files interact with this bullet:

- `.agents/references/change-workflow.md` `#### Step 3 — Plan review` (lines
  293-295 and 328-332) directs main to supply the common fields plus the
  applicable mode bullet for an initial run or a difference rerun over the
  difference between the pre-write-in and updated plan snapshots.
- `.agents/skills/plan-simplicity-review/references/worker.md` `## Steps`
  (lines 8-14) computes the diff with
  `git diff --no-index -- <pre-write-in> <updated>`, bounds the review to the
  changed regions, and stops with `BLOCKED` if an input listed in
  `../SKILL.md` `## Inputs` is missing.

Root cause, verified in current source:
`.agents/skills/plan-simplicity-review/SKILL.md:40-43` restates an older
inline-only restriction from before `.agents/references/subagent-reporting.md`
`## Task brief` was narrowed to allow concise brief framing beside
path-plus-selector citations while banning verbatim bulk pastes. Keeping `"with
only review trigger and new focus inline"` conflicts with `## Task brief` and
re-imposes an inline-only exclusion on difference-rerun briefs. Neither
`.agents/skills/plan-simplicity-review/references/worker.md` nor
`.agents/references/change-workflow.md` repeats the restriction.

## Design

Rewrite the `Difference rerun` bullet in
`.agents/skills/plan-simplicity-review/SKILL.md` `## Inputs` (lines 40-43) so
it retains every required difference-rerun input and the diff-only review scope
while delegating inline-framing, no-verbatim-paste, and compact-inline-evidence
rules to `.agents/references/subagent-reporting.md` `## Task brief` instead of
restating an inline-only restriction.

The author recommends replacing lines 40-43 with wording such as:

```markdown
- Difference rerun: pre-write-in and updated plan snapshot paths, citing changed
  sections and accepted findings by selector and finding ID, plus review trigger
  and new focus, per `## Task brief`; review only the diff between snapshots,
  using the updated snapshot as context.
```

Rationale: this preserves every required difference-rerun input (pre-write-in
and updated plan snapshot paths, changed sections and accepted findings cited by
selector and finding ID, review trigger, and new focus) and the diff-only review
scope, removes the conflicting `"with only ... inline"` clause so
`.agents/references/subagent-reporting.md` `## Task brief` remains the sole
owner under root `AGENTS.md` progressive disclosure, reduces or does not grow
net instruction tokens, and keeps both `.agents/references/change-workflow.md`
and `.agents/skills/plan-simplicity-review/references/worker.md` accurate
without edits.

## Critical files

- `.agents/skills/plan-simplicity-review/SKILL.md`
- `.agents/references/subagent-reporting.md` (read only)
- `.agents/skills/plan-simplicity-review/references/worker.md` (read only)
- `.agents/references/change-workflow.md` (read only)

## In scope

- `.agents/skills/plan-simplicity-review/SKILL.md` `## Inputs`: the
  `Difference rerun` bullet (lines 40-43).

## Out of scope

- Every other bullet and section of
  `.agents/skills/plan-simplicity-review/SKILL.md` and
  `.agents/skills/plan-simplicity-review/references/worker.md`.
- `.agents/references/subagent-reporting.md`,
  `.agents/references/subagent-handoff.md`,
  `.agents/references/change-workflow.md`, and
  `.agents/references/authority-order.md`.
- Any hooks, scripts, or other skills under `.agents/`.

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): edits an instruction file covered
  by root `AGENTS.md` `Instruction changes`
  (`.agents/skills/plan-simplicity-review/SKILL.md:40-43`) in a way that changes
  agent behavior (relaxing difference-rerun briefs from `"with only review
  trigger and new focus inline"` to the concise brief framing allowed by
  `.agents/references/subagent-reporting.md` `## Task brief`).
- No determinism/CRC, wire/protocol, serialization/`.pack`/`kiVersion`, replay,
  affinity, threading, allocation, shader, trust-boundary, build, or
  live-verification exposure.
- Invariants:
  - `.agents/references/subagent-reporting.md` `## Task brief` (lines 74-87)
    remains the sole owner of the brief-citation, concise-framing,
    no-verbatim-paste, compact-inline-evidence, and `/verify-external-claims`
    inline-row rules.
  - `.agents/skills/plan-simplicity-review/SKILL.md` `## Inputs`
    `Difference rerun` still requires the pre-write-in and updated plan snapshot
    paths, changed sections and accepted findings cited by selector and finding
    ID, review trigger, and new focus, and still restricts review scope to the
    diff between snapshots using the updated snapshot as context.
  - `.agents/skills/plan-simplicity-review/references/worker.md:8-14` and
    `.agents/references/change-workflow.md:293-295`, `328-332` remain accurate
    without edits.
  - Edited prose wraps at about 80 columns and reduces or does not grow net
    instruction tokens (`netTokens <= 0`).

## Acceptance criteria

- `.agents/skills/plan-simplicity-review/SKILL.md` `## Inputs`
  `Difference rerun` no longer contains the `"with only review trigger and new
  focus inline"` restriction, delegates brief-citation and inline-content rules
  to `## Task brief`, and preserves all required difference-rerun inputs
  (pre-write-in and updated plan snapshot paths, changed sections and accepted
  findings by selector and finding ID, review trigger, and new focus) plus the
  diff-only review scope.
- `.agents/skills/plan-simplicity-review/references/worker.md:8-14` and
  `.agents/references/change-workflow.md:293-295`, `328-332` remain consistent
  with the edited bullet without edits.
- `Invoke-StaticChecks.ps1` exits `0` with aggregate `PASS`, with triggered
  checks including `validate-skill`, `markdown-links`, `file-hygiene`,
  `line-length`, `model-names`, and `instruction-size` reporting
  `netTokens <= 0`, and `Get-SessionChangeInventory.ps1`
  `triggers.validateSkill` includes
  `.agents/skills/plan-simplicity-review/SKILL.md`.

## Notes

- Identified as a pre-existing out-of-scope sibling residual during preparation
  and Plan review when unifying Plan-review write-in brief rules with
  `.agents/references/subagent-reporting.md` `## Task brief` and
  `.agents/references/subagent-handoff.md` `## Continuation capsule`.
