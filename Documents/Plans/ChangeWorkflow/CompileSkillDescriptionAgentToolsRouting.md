<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T18:08:57.408Z","dependsOn":[],"tier":1} -->
# Remove AgentTools Bootstrap Attribution from /compile Frontmatter

## Context

`.agents/skills/compile/SKILL.md:3` states in its YAML frontmatter `description`
that `/compile` "Builds Broken Engine projects through WorktreeCli's serialized
MSBuild driver and governs immutable prebuilt AgentTools bootstrap/maintenance
policy."

That summary directly contradicts `.agents/skills/compile/SKILL.md:28-32`
(`## When to use`), which explicitly routes AgentTools bootstrap and promotion
elsewhere:

- "Not for AgentTools bootstrap or promotion."
- "When the changed set meets the AgentTools trigger in `agenttools.md`
  (`../finalize-changes/references/agenttools.md`), the rebuilt tools are
  promoted through `/finalize-changes`, which owns that promotion and
  bootstrap policy."

Because hosts inject each skill's frontmatter `description` into the session
skill catalog before `SKILL.md` is opened, the stale clause on line 3 can
misroute AgentTools bootstrap or maintenance requests to `/compile` instead of
`/finalize-changes`.

Pre-existing and out-of-scope proof: `.agents/skills/compile/SKILL.md` is
unchanged from baseline `2154a12ed1616ceb30cf0373dcf75103df4f3768`. The
discrepancy was reported as a pre-existing out-of-scope residual during
`/external-skill-creator` validation of an unrelated change to
`.agents/skills/compile/references/runtime-data-mode.md`.

## Design

Recommended fix (author's recommendation; no behavioral change because lines
28-32 already govern): remove the clause
` and governs immutable prebuilt AgentTools bootstrap/maintenance policy` from
`.agents/skills/compile/SKILL.md:3` and fold the `description` value using YAML
folded scalar syntax (`description: >-`) wrapped at ~80 columns, matching
sibling skills such as `.agents/skills/finalize-changes/SKILL.md` and
`.agents/skills/create-follow-up-plans/SKILL.md`.

Rationale: aligns the skill catalog description with the already-governing
routing in `## When to use` (`:28-32`) with a net text reduction per root
`AGENTS.md` `Instruction changes`, while keeping the edited frontmatter within
`Invoke-StaticChecks.ps1`'s `line-length` limit.

Exposure: documentation/skill-frontmatter wording only. No C++, GLSL,
determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, affinity,
threading, allocation, shader, build, or live-verification exposure.

## Critical files

- `.agents/skills/compile/SKILL.md`

## In scope

- `.agents/skills/compile/SKILL.md` frontmatter `description` (`:3`): remove
  the AgentTools bootstrap/maintenance policy attribution and fold the scalar
  to ~80-column lines.

## Out of scope

- Every other line and section of `.agents/skills/compile/SKILL.md`, including
  `## When to use` (`:28-32`).
- `.agents/skills/compile/references/**`, `.agents/skills/finalize-changes/**`,
  and all other skills, scripts, or `AGENTS.md` files.

## Risk triggers and invariants

- Tier 1 (`.agents/references/risk-tiers.md`): mechanical wording fix in one
  instruction file with a net text reduction that clarifies unchanged behavior
  already governed by `.agents/skills/compile/SKILL.md:28-32`, with no Tier-2
  or Tier-3 surface touched.
- Invariant: `/compile` continues to own building, rebuilding, compiling, and
  checking compile/link errors via WorktreeCli, and `/finalize-changes` remains
  the sole documented owner of AgentTools promotion and bootstrap policy.

## Acceptance criteria

1. `.agents/skills/compile/SKILL.md` frontmatter `description` no longer
   attributes AgentTools bootstrap/maintenance policy to `/compile`, agrees
   with `## When to use` (`:28-32`), and keeps every line within the repository
   line-length limit.
2. Running the skill validator exits 0 and reports `VALID`:

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/compile
```
3. `Invoke-StaticChecks.ps1`, run as `.agents/references/change-workflow.md`
   documents it, exits 0 with every triggered check passing.

## Notes

- A search across `.agents/`, `AGENTS.md`, and `Documents/` at baseline
  `2154a12ed1616ceb30cf0373dcf75103df4f3768` found no other location attributing
  AgentTools bootstrap/maintenance policy to `/compile`.
