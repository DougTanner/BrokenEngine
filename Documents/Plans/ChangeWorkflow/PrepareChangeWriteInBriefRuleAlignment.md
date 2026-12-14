<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-14T01:45:48.851Z","dependsOn":[],"tier":2} -->
# Align /prepare-change Plan-review write-in bullet with Task brief rules

## Context

`.agents/references/subagent-reporting.md` `## Task brief` (lines 74-87) owns
the subagent brief-citation rule: every brief cites each readable source once by
worktree-relative path + selector (`line`, finding ID, `##` heading) or SHA,
keeps brief framing (`IDs/locators, dispositions, scope, trigger, short notes,
and required fields`) concise beside the citation, bans pasting verbatim blocks
from cited sources, and allows compact inline evidence only when no readable
file holds it.

Sibling site `.agents/skills/prepare-change/SKILL.md` `## Inputs` (lines 40-44,
the `Plan-review write-in` bullet) still carries the narrower pre-update
restriction introduced in commit `8b6d42b66` ("Cite the prior snapshot and
accepted findings by path in Plan-review write-ins"):

> `with only each finding's disposition and the user's decisions inline, apart
> from that section's compact inline evidence exception`

Two other workflow sites route through this bullet:

- `.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review`
  (lines 23-25) points main to the `Plan-review write-in` bullet of
  `/prepare-change` `## Inputs` when citing findings and snapshot sections for
  the preparation `planner`.
- `.agents/references/change-workflow.md` `#### Step 3 — Plan review`
  (lines 322-326) names the `/prepare-change` `## Inputs` Plan-review write-in
  form for writing accepted Plan review findings into a new plan snapshot.

Root cause, verified in current source: `.agents/skills/prepare-change/SKILL.md`
lines 40-44 restate the older inline-only restriction from before
`.agents/references/subagent-reporting.md` `## Task brief` was narrowed to allow
concise brief framing beside path-plus-selector citations while banning verbatim
bulk pastes. Keeping that stricter clause in `/prepare-change` creates a
conflicting sibling rule and re-introduces the unenforceable paraphrase ban for
Plan-review write-ins and Tier-3 Plan-review dispatches. Neither
`.agents/skills/prepare-change/references/worker.md` nor
`.agents/skills/prepare-change/references/claimed-plan.md` repeats the
restriction.

## Design

Rewrite the `Plan-review write-in` bullet in
`.agents/skills/prepare-change/SKILL.md` `## Inputs` (lines 40-44) so it keeps
the write-in-specific required fields while delegating inline-framing,
no-verbatim-paste, and compact-inline-evidence rules directly to
`.agents/references/subagent-reporting.md` `## Task brief` instead of restating
an inline-only exclusion.

The author recommends replacing lines 40-44 with wording such as:

```markdown
- Plan-review write-in: in `Continuation capsule:`, the prior snapshot path,
  citing the sections to change by `##` selector and each accepted finding by
  review output path and finding ID, plus each finding's disposition and the
  user's decisions, per `## Task brief` above;
```

Rationale: this keeps every required write-in input (prior snapshot path,
changed-section `##` selectors, review output path + finding ID per accepted
finding, each finding's disposition, and the user's decisions), removes the
divergent `"with only ... inline"` clause and redundant compact-inline-evidence
restatement so `.agents/references/subagent-reporting.md` `## Task brief` stays
the single owner under root `AGENTS.md` progressive disclosure, reduces net
instruction tokens, and leaves both pointing sites
(`.agents/skills/next-plan/references/tier3-workflow.md:23-25` and
`.agents/references/change-workflow.md:322-326`) accurate without editing them.

## Critical files

- `.agents/skills/prepare-change/SKILL.md`
- `.agents/references/subagent-reporting.md` (read only)
- `.agents/skills/next-plan/references/tier3-workflow.md` (read only)
- `.agents/references/change-workflow.md` (read only)

## In scope

- `.agents/skills/prepare-change/SKILL.md` `## Inputs`: the `Plan-review
  write-in` bullet (lines 40-44).

## Out of scope

- Every other bullet and section of `.agents/skills/prepare-change/SKILL.md`,
  `.agents/skills/prepare-change/references/worker.md`, and
  `.agents/skills/prepare-change/references/claimed-plan.md`.
- `.agents/references/subagent-reporting.md`,
  `.agents/references/authority-order.md`,
  `.agents/skills/next-plan/references/tier3-workflow.md`, and
  `.agents/references/change-workflow.md`.
- Any hooks, scripts, or other skills under `.agents/`.

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): edits an instruction file covered
  by root `AGENTS.md` `Instruction changes`
  (`.agents/skills/prepare-change/SKILL.md:40-44`) in a way that changes agent
  behavior (relaxing Plan-review write-in and Tier-3 `tier3-workflow.md:23-25`
  briefs from "only disposition and user's decisions inline" to the concise
  framing allowed by `## Task brief`).
- No determinism/CRC, wire/protocol, serialization/`.pack`/`kiVersion`, replay,
  affinity, threading, allocation, shader, trust-boundary, build, or
  live-verification exposure.
- Invariants:
  - `.agents/references/subagent-reporting.md` `## Task brief` remains the sole
    owner of the brief-citation, concise-framing, no-verbatim-paste, and
    compact-inline-evidence rules.
  - `.agents/skills/prepare-change/SKILL.md` `## Inputs` `Plan-review write-in`
    still requires the prior snapshot path, `##` selectors for sections to
    change, review output path and finding ID for each accepted finding, each
    finding's disposition, and the user's decisions in `Continuation capsule:`.
  - `.agents/skills/next-plan/references/tier3-workflow.md:23-25` and
    `.agents/references/change-workflow.md:322-326` remain accurate without
    edits.
  - Edited prose wraps at about 80 columns and reduces or does not grow net
    instruction tokens (`netTokens <= 0`).

## Acceptance criteria

- `.agents/skills/prepare-change/SKILL.md` `## Inputs` `Plan-review write-in`
  no longer restricts inline text to `"only each finding's disposition and the
  user's decisions"`, points to `## Task brief` above for brief-citation and
  inline-content rules, and preserves all required write-in inputs (prior
  snapshot path, `##` selectors, review output path + finding ID, dispositions,
  and user's decisions).
- Both pointing sites
  (`.agents/skills/next-plan/references/tier3-workflow.md:23-25` and
  `.agents/references/change-workflow.md:322-326`) remain consistent with the
  edited bullet.
- `Invoke-StaticChecks.ps1` exits 0 (`PASS`), including `validate-skill` on
  `.agents/skills/prepare-change`, `markdown-links`, `file-hygiene`,
  `line-length`, `model-names`, and `instruction-size` with `netTokens <= 0`.

## Notes

- Deferred out of scope during the change that narrowed
  `.agents/references/subagent-reporting.md` `## Task brief` to drop the
  unenforceable paraphrase ban on short brief framing while keeping
  path-plus-selector citations and the verbatim bulk paste ban.
