<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T19:33:26.891Z","dependsOn":[],"tier":2} -->
# Align /glsl-review authorization source input with Task brief

## Context

`.agents/references/subagent-reporting.md` `## Task brief` (lines 74-92) is the
sole owner of both the brief-citation rule (cite readable sources once by
worktree-relative path + selector or SHA and never paste verbatim blocks from
cited sources) and the `Authorization source:` definition (the approved plan's
`## In scope` and `## Out of scope` sections, or the explicit user-instruction
list for unplanned work, plus the execution card when one exists, and scope
recorded as approved under `.agents/references/risk-tiers.md` or the Change
Workflow Leftovers rule).

`.agents/skills/glsl-review/SKILL.md` `## Inputs` (lines 28-34) already links
`../../references/subagent-reporting.md` `## Task brief` on line 28, yet lines
32-34 still carry an outdated partial inline restatement of the authorization
source requirement:

> `Also require the authorization source: either the approved plan's exact`
> `in-scope and out-of-scope text or an explicit list of the authorizing user`
> `instructions, plus the execution card when one exists.`

Two related files already follow the canonical contract without repeating the
definition:

- `.agents/references/scope-authorization.md` (lines 5-8) scopes the three
  reviewer scope passes to Tier-2+ changes and delegates `Authorization source:`
  to `.agents/references/subagent-reporting.md` `## Task brief`.
- `.agents/skills/glsl-review/references/worker.md` `## Steps` (lines 56-62)
  runs `.agents/references/scope-authorization.md` only for Tier-2+ changes and
  reports the verdict in `Scope:`.

Root cause, verified in current source:
`.agents/skills/glsl-review/SKILL.md:32-34` predates the unified
`Authorization source:` definition (including the
`.agents/references/risk-tiers.md` and Change Workflow Leftovers clauses
updated in commit `b74a250ca` and moved into `subagent-reporting.md`
`## Task brief`). Leaving this partial inline copy in place violates root
`AGENTS.md` progressive disclosure, omits scope recorded as approved under
`risk-tiers.md` or the Change Workflow Leftovers rule, asks for `"exact
in-scope and out-of-scope text"` in conflict with `## Task brief`'s
path-plus-selector citation and no-verbatim-paste rules, and omits the Tier-2+
qualifier even though `glsl-review/SKILL.md:57` reports
`Scope: not applicable (Tier 1)`.

## Design

Replace the outdated inline restatement in `.agents/skills/glsl-review/SKILL.md`
`## Inputs` (lines 32-34) with a concise Tier-2+ requirement referencing the
`## Task brief` citation already on line 28.

The author recommends replacing lines 32-34 with wording such as:

```markdown
For Tier 2+, also require the authorization source per `## Task brief`.
```

Rationale: this preserves `/glsl-review`'s requirement to supply the
authorization source whenever the Tier-2+ scope authorization pass runs, removes
the conflicting `"exact in-scope and out-of-scope text"` wording, restores the
missing `risk-tiers.md` and Change Workflow Leftovers clauses through the single
owner at `.agents/references/subagent-reporting.md` `## Task brief`, scopes the
requirement to Tier 2+ to match `scope-authorization.md:5` and
`glsl-review/references/worker.md:56`, keeps `glsl-review/references/worker.md`
accurate without edits, and strictly reduces net instruction tokens.

## Critical files

- `.agents/skills/glsl-review/SKILL.md`
- `.agents/references/subagent-reporting.md` (read only)
- `.agents/references/scope-authorization.md` (read only)
- `.agents/skills/glsl-review/references/worker.md` (read only)

## In scope

- `.agents/skills/glsl-review/SKILL.md` `## Inputs`: the authorization-source
  sentence (lines 32-34).

## Out of scope

- Every other section and line of `.agents/skills/glsl-review/SKILL.md`
  (including the `paths` frontmatter, inventory command, and `## Handoff`).
- `.agents/skills/glsl-review/references/worker.md` and
  `.agents/skills/glsl-review/references/shader-footguns.md`.
- `.agents/references/subagent-reporting.md`,
  `.agents/references/scope-authorization.md`, and all other skills, references,
  or scripts under `.agents/`.

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): edits an instruction file covered
  by root `AGENTS.md` `Instruction changes`
  (`.agents/skills/glsl-review/SKILL.md:32-34`) in a way that changes agent
  behavior (Tier-2+ `/glsl-review` briefs supply the full
  `Authorization source:` per `## Task brief` by citation rather than pasting
  `"exact in-scope and out-of-scope text"`, include approved scope under
  `risk-tiers.md` and the Change Workflow Leftovers rule, and do not require an
  authorization source at Tier 1).
- No determinism/CRC, wire/protocol, serialization/`.pack`/`kiVersion`, replay,
  affinity, threading, allocation, shader, trust-boundary, build, or
  live-verification exposure.
- Invariants:
  - `.agents/references/subagent-reporting.md` `## Task brief` (lines 74-92)
    remains the sole owner of the `Authorization source:` definition and
    brief-citation rules; `.agents/skills/glsl-review/SKILL.md` carries no
    inline copy of the definition and no link to `scope-authorization.md`.
  - `.agents/skills/glsl-review/references/worker.md:56-62` and
    `.agents/references/scope-authorization.md:5-8` remain consistent with the
    edited `## Inputs` text without edits.
  - Edited prose wraps at about 80 columns and reduces net instruction tokens
    (`netTokens <= 0`).

## Acceptance criteria

- `.agents/skills/glsl-review/SKILL.md` `## Inputs` (lines 28-35) scopes the
  authorization-source input to Tier 2+, delegates its definition and citation
  form to `.agents/references/subagent-reporting.md` `## Task brief`, contains
  no inline restatement of `Authorization source:` or `"exact in-scope and
  out-of-scope text"`, and adds no link to `scope-authorization.md`.
- `.agents/skills/glsl-review/references/worker.md:56-62` and
  `.agents/references/scope-authorization.md:5-8` remain consistent without
  edits.
- Independent `/external-skill-creator` `mode: validate` review of
  `.agents/skills/glsl-review` returns `Status: PASS` with `Findings: none`.
- `Invoke-StaticChecks.ps1` exits `0` with aggregate `PASS`, including
  `validate-skill`, `markdown-links`, `file-hygiene`, `line-length`,
  `model-names`, and `instruction-size` reporting `netTokens <= 0`.

## Notes

- Identified as a proven pre-existing out-of-scope sibling residual during
  preparation and Plan audit when consolidating the `Authorization source:`
  definition into `.agents/references/subagent-reporting.md` `## Task brief`.
