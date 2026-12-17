<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-17T19:41:10.517Z","dependsOn":[],"tier":2} -->
# Remove Stale /compile AgentTools Attributions from Skills

## Context

Three untouched skill files still attribute AgentTools promotion or
missing-WorktreeCli primary maintenance to `/compile`, contradicting the
authoritative routing in `.agents/skills/compile/SKILL.md:33-37` ("Not for
AgentTools bootstrap or promotion"; `/finalize-changes` owns promotion and
bootstrap policy) and
`.agents/skills/finalize-changes/references/agenttools.md:41-56` (wrapper
bootstrap is the only in-place shared-Output build path, and
`/finalize-changes` owns post-landing promotion):

1. `.agents/skills/agent-harness/references/worker.md:819-821` (`## Rules`):
   states "Never build AgentHarness or write through shared Output links during
   routine harness work; `/compile` owns AgentTools newly-built-binary
   production and promotion." `/compile` produces AgentTools Release candidates,
   but `/finalize-changes` owns promotion (`agenttools.md:49-56`).
2. `.agents/skills/next-plan/SKILL.md:52-54` (`## Steps`, step 1): states that
   for `Get-NextPlanContext`, "missing tooling first needs explicitly
   authorized primary maintenance through `/compile`." Wrapper bootstrap
   (session setup at worktree creation or `/reset-worktree`, or an explicit
   primary `.agents/scripts/Bootstrap-AgentTools.ps1` run) is the only in-place
   shared-Output build path (`agenttools.md:41-47`).
3. `.agents/skills/create-follow-up-plans/references/worker.md:97-101`
   (`## Steps`, step 3): states "If it reports `worktree-cli.missing`, stop and
   report that authorized primary maintenance through `/compile` is required."
   This carries the same stale `/compile` bootstrap attribution as site 2.

These three residuals were surfaced during `/coherence-review` (combined mode,
round 1 at Head `725ab58a2c4d81cb78bc7c939d6fd4e0e8d0ee11`) and verified
against `.agents/skills/compile/SKILL.md:33-37` and
`.agents/skills/finalize-changes/references/agenttools.md:41-56`.

Pre-existing and out-of-scope proof: all three files are unchanged from
baseline `a7afa4ef14a96a4ce1ef9e762b8be02a2a8fc9c2` and sit outside the
session's change to `.agents/skills/compile/SKILL.md`.

## Design

Recommended fixes (author's recommendation; keep each rewrite concise and
reference `agenttools.md` rather than duplicating bootstrap or promotion
mechanics, per root `AGENTS.md` `Progressive disclosure` and
`Instruction changes`):

1. `.agents/skills/agent-harness/references/worker.md:819-821`: rewrite the
   second clause of the bullet so it states that `/compile` builds AgentTools
   Release candidates and `/finalize-changes`
   (`../../finalize-changes/references/agenttools.md`) owns AgentTools
   promotion and bootstrap policy.
2. `.agents/skills/next-plan/SKILL.md:52-54`: rewrite the missing-tooling
   clause so it directs missing provisioned WorktreeCli to wrapper bootstrap
   (worktree creation, `/reset-worktree`, or explicit primary
   `Bootstrap-AgentTools.ps1`, per
   `../finalize-changes/references/agenttools.md`) rather than `/compile`.
3. `.agents/skills/create-follow-up-plans/references/worker.md:97-101`: rewrite
   the `worktree-cli.missing` clause so the worker stops and reports that
   wrapper bootstrap / primary AgentTools bootstrap
   (`../../finalize-changes/references/agenttools.md`) is required to provision
   WorktreeCli, rather than `/compile`.

Rationale: eliminates contradictory routing instructions across the three skills
so agents do not misroute AgentTools promotion or missing-WorktreeCli recovery
to `/compile`, which explicitly refuses bootstrap and promotion.

Exposure: skill instruction prose only. No C++, GLSL, PowerShell script,
determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, affinity,
threading, allocation, shader, build, or live-verification exposure.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/create-follow-up-plans/references/worker.md`

## In scope

- `.agents/skills/agent-harness/references/worker.md` (`## Rules`, lines
  819-821): replace the claim that `/compile` owns AgentTools promotion with
  accurate `/compile` candidate-build vs. `/finalize-changes` promotion
  attribution.
- `.agents/skills/next-plan/SKILL.md` (`## Steps`, step 1, lines 52-54):
  replace the claim that missing WorktreeCli tooling needs primary maintenance
  through `/compile` with wrapper bootstrap routing per `agenttools.md`.
- `.agents/skills/create-follow-up-plans/references/worker.md` (`## Steps`,
  step 3, lines 97-101): replace the `worktree-cli.missing` instruction to
  report primary maintenance through `/compile` with wrapper bootstrap /
  primary AgentTools bootstrap per `agenttools.md`.

## Out of scope

- Every other line and section of those three files.
- `.agents/skills/compile/**`, `.agents/skills/finalize-changes/**`,
  `.agents/scripts/Bootstrap-AgentTools.ps1`,
  `.agents/scripts/Invoke-PlanSchedulerStateCheck.ps1`,
  `.agents/skills/next-plan/scripts/**`, and all other skills, scripts,
  `AGENTS.md` files, and C++ code.

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): edits to instruction files
  covered by root `AGENTS.md` `Instruction changes` that change agent routing
  and reporting behavior for missing WorktreeCli and AgentTools promotion
  references; no Tier-3 surface (no change to build/bootstrap scripts, locks,
  cross-session coordination, C++, serialization, wire, or determinism).
- Invariants:
  - `.agents/skills/compile/SKILL.md:33-37` and
    `.agents/skills/finalize-changes/references/agenttools.md:41-56` remain the
    sole owners of AgentTools bootstrap and promotion policy; the edited sites
    reference `agenttools.md` without duplicating its mechanics.
  - Every relative link added or touched resolves cleanly from its containing
    file.
  - Every edited paragraph is wrapped at ~80 columns per root `AGENTS.md`
    `Prose wrapping`.

## Acceptance criteria

1. `.agents/skills/agent-harness/references/worker.md` (`## Rules`),
   `.agents/skills/next-plan/SKILL.md` (`## Steps`, step 1), and
   `.agents/skills/create-follow-up-plans/references/worker.md` (`## Steps`,
   step 3) no longer attribute AgentTools promotion or missing-WorktreeCli
   primary maintenance to `/compile` and agree with
   `.agents/skills/compile/SKILL.md:33-37` and
   `.agents/skills/finalize-changes/references/agenttools.md:41-56`.
2. Running the skill validator exits 0 and reports `VALID` for each of the
   three touched skills:

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/agent-harness
pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/next-plan
pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/create-follow-up-plans
```

3. `Invoke-StaticChecks.ps1`, run as `.agents/references/change-workflow.md`
   documents it, exits 0 with every triggered check passing.

## Notes

- A search across `.agents/` and `Documents/` at baseline
  `a7afa4ef14a96a4ce1ef9e762b8be02a2a8fc9c2` for `primary maintenance` and for
  `/compile` paired with AgentTools promotion or bootstrap found no other live
  skill or reference file making that attribution.
