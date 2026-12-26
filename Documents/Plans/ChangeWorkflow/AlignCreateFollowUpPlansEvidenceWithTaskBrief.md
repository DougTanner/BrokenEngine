<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T01:44:24.085Z","dependsOn":[],"tier":2} -->
# Align Create-Follow-Up-Plans Evidence Rule With Task Brief

## Context

A `/next-plan-checkpoint-review` run flagged a direct contradiction between
`.agents/skills/create-follow-up-plans/SKILL.md` (`## Inputs`, `Evidence`
bullet, lines 56-60) and its owning citation rule in
`.agents/references/subagent-reporting.md` (`## Task brief`, lines 83-100).

- `.agents/references/subagent-reporting.md:83-100` directs callers to cite
  each readable source (such as a saved review output) once by
  worktree-relative path and selector, keep framing concise, never repeat or
  paraphrase values that cited sources already hold (problems, diagnostics,
  remedies), pass each saved review finding only as one compact row carrying
  path, finding ID, disposition, and added decision, and pass compact inline
  evidence only when no readable file holds it (with `/verify-external-claims`
  rows as the sole inline exception when a cited file holds them).
- `.agents/skills/create-follow-up-plans/SKILL.md:56-60` instead instructs
  callers to "cite readable review outputs, diagnostic/measurement files, and
  handoffs per `## Task brief`; keep disposition, proven root cause,
  originating step/unmet criterion, residuals, and `/verify-external-claims`
  rows inline, or supply the standing-landing, `/save-plan`, or Review and
  resolve correctness wrap-up evidence in `references/worker.md` `## Rules`."

Because `SKILL.md:56-60` unconditionally tells callers to keep proven root
cause, originating step/unmet criterion, and residuals inline even when a cited
review output already contains them, following `SKILL.md` violates
`subagent-reporting.md` `## Task brief` and duplicates review text into
`/create-follow-up-plans` dispatch briefs. This finding is exempted from
`WorkflowIncidents.md` as instruction text contradicting its owner and was
outside the originating session's scope.

## Design

Recommendation: revise the `Evidence` bullet in
`.agents/skills/create-follow-up-plans/SKILL.md:56-60` so it defers to
`../../references/subagent-reporting.md` `## Task brief` without overriding its
no-duplication rule:

- Keep citing readable review outputs, diagnostic/measurement files, and
  handoffs per `## Task brief` (which already governs saved review finding
  rows, concise framing, and the `/verify-external-claims` inline exception).
- Limit inline `Evidence` content to framing and decisions absent from cited
  sources (such as disposition, added decisions, or originating step/unmet
  criterion when uncited), `/verify-external-claims` rows per `## Task brief`,
  and compact inline proven root cause or residuals only when no cited readable
  file already holds them (alongside the standing-landing, `/save-plan`, or
  Review and resolve correctness wrap-up evidence in `references/worker.md`
  `## Rules`, likewise citing readable sources rather than repeating them).

Rationale: this removes the contradiction in one place, leaves
`subagent-reporting.md` `## Task brief` as the single owner of brief citation
and inline-exception rules (root `AGENTS.md` progressive disclosure), and keeps
`/create-follow-up-plans` briefs bounded when forwarding saved review outputs.

Risk trigger: Tier 2 per `.agents/references/risk-tiers.md` — edits an
instruction file under `.agents/` covered by root `AGENTS.md`
`Instruction changes` in a way that changes agent behavior (what main puts
inline in `/create-follow-up-plans` briefs), scoped to one skill with no
build/bootstrap coordination, C++, GLSL, determinism/CRC, serialization,
`.pack`/`kiVersion`, replay, wire, affinity, threading, allocation, or live
runtime exposure.

## Critical files

- `.agents/skills/create-follow-up-plans/SKILL.md`

## In scope

- `.agents/skills/create-follow-up-plans/SKILL.md`: the `Evidence` bullet in
  `## Inputs` (lines 56-60).

## Out of scope

- `.agents/references/subagent-reporting.md` (`## Task brief` is the correct
  owner and stays unchanged).
- `.agents/skills/create-follow-up-plans/references/worker.md` and other skills
  under `.agents/skills/`.
- Any runtime, tool, shader, or script code.

## Acceptance criteria

- `.agents/skills/create-follow-up-plans/SKILL.md` `## Inputs` (`Evidence`
  bullet) no longer instructs callers to put residuals, proven root cause, or
  other values inline when a cited readable source already holds them, and
  matches `.agents/references/subagent-reporting.md` `## Task brief`.
- Independent skill validation (`/external-skill-creator`) and the
  static-checks runner (`Invoke-StaticChecks.ps1`) pass for the changed skill
  file.

## Notes

No build or live harness verification is needed: only Markdown skill
instructions change.
