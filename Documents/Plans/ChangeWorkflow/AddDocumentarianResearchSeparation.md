<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-04T13:13:52.492Z","dependsOn":["Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md"],"tier":1} -->
# Add Neutral Documentarian Research Separation for Complex Investigations

## Context

In Broken Engine, `locator` already returns raw `file:line` and quotes, and
`/plan-alternatives` enforces blindness against the drafted plan. However,
during Tier-3 `/prepare-change` and `/external-diagnose-bug` investigations,
the worker sees the user's desired fix or an unproven root-cause hypothesis
while first exploring the codebase, which can bias initial exploration toward
confirming that proposal instead of neutrally mapping current invariants and
data flow first.

Adopting a neutral "documentarian, not critic" current-state exploration stance
for Tier-3 `/prepare-change` and pre-hypothesis `/external-diagnose-bug`
mapping reduces confirmation bias without adding a new subagent role, a new
Change Workflow step, or extra turns for Tier-1/2 work.

## Design

Tighten and extend existing instructions in three files, keeping every
`## Steps` item at or under 320 characters per
`.agents/references/skill-skeleton.md` `## Section order` item 4 and respecting
root `AGENTS.md` `Instruction changes` (minimal prose growth, positive action
form).

### 1. `.agents/skills/prepare-change/references/worker.md`

- In `## Steps` (new step 3 inserted after step 2 at lines 13–16, shifting
  existing steps 3–5 at lines 17–40 to steps 4–6 and updating step 4's Tier-1
  skip reference from "steps 3 to 5" to "steps 3 to 6") and `## Rules` (lines
  42–69):
  - Add a Tier-3 documentarian current-state mapping rule: after step 2
    classifies a preparation as Tier 3 (ordinary or `mode: claimed-plan`) and
    before step 4 drafts the plan mechanism or execution card, set aside any
    proposed mechanism and map how the affected subsystems work today
    (`file:line`, invariants, ownership, and data/control flow) in a neutral
    documentarian stance with no critique or solutionizing.
  - Explicitly scope this to Tier-3 preparation so Tier-1 and Tier-2
    preparations skip it with no extra step or turn.

### 2. `.agents/skills/external-diagnose-bug/SKILL.md`

- In `## Inputs` (lines 29–37):
  - Extend the dispatch brief instruction by one clause: omit any
    user-proposed fix from the brief (or tag it as an unproven hypothesis,
    matching the existing Review and resolve correctness rule on line 35) so
    the worker's initial codebase mapping stays blind to proposed fixes.

### 3. `.agents/skills/external-diagnose-bug/references/worker.md`

- In `### Reproduce and minimize` step 8 (lines 71–74) and `## Rules` (lines
  148–154):
  - Add the neutral documentarian codebase-mapping stance before
    `### Rank hypotheses` (step 9): while tracing the reproducing path in
    steps 1–8, map how the code executes today (`file:line`, invariants, and
    data/control flow) as a neutral documentarian, not a critic — blind to any
    proposed fix or unproven root-cause claim, with no critique or solutionizing
    until evidence confirms a hypothesis.

## Critical files

- `.agents/skills/prepare-change/references/worker.md`
- `.agents/skills/external-diagnose-bug/SKILL.md`
- `.agents/skills/external-diagnose-bug/references/worker.md`

## In scope

- `.agents/skills/prepare-change/references/worker.md` (`## Steps` new step 3
  after tier classification, renumbering steps 3–5 to 4–6, and `## Rules`):
  add Tier-3 neutral documentarian current-state mapping setting aside any
  proposed mechanism prior to drafting the mechanism and execution card.
- `.agents/skills/external-diagnose-bug/SKILL.md` (`## Inputs`): omit any
  proposed fix from the brief or mark it as an unproven hypothesis.
- `.agents/skills/external-diagnose-bug/references/worker.md`
  (`### Reproduce and minimize` step 8 and `## Rules`): enforce neutral
  documentarian current-state tracing before ranking hypotheses.

## Out of scope

- Adding any new subagent role under `.agents/agents/`, `.claude/agents/`, or
  `.codex/agents/`.
- Adding any new Change Workflow step or editing
  `.agents/references/change-workflow.md` or `AGENTS.md`.
- Adding extra exploration turns or phases for Tier-1 or Tier-2 `/prepare-change`
  runs.
- Editing `.agents/skills/prepare-change/SKILL.md` (its dispatcher contract
  does not change).

## Risk tier and invariants

- **Risk tier**: Tier 1 — documentation and skill instruction prose
  (`.agents/references/risk-tiers.md`).
- **Invariants**:
  - Both skill packages remain valid under `Validate-Skill.ps1`
    (`SECTION001`, `BODY002`, `HANDOFF001`, `VOCAB001`).
  - Every numbered item under `## Steps` in both `references/worker.md` files
    stays at or under 320 characters per `skill-skeleton.md` `## Section order`
    item 4.
  - No new role, no new workflow step, and no Tier-1/2 overhead are introduced.

## Acceptance criteria

1. `.agents/skills/prepare-change/references/worker.md` requires neutral
   documentarian current-state mapping (`file:line`, invariants, data/control
   flow; no critique or solutionizing; setting aside any proposed mechanism)
   after step 2 classifies Tier 3 and before drafting the plan/card, with
   Tier-1/2 unchanged.
2. `.agents/skills/external-diagnose-bug/SKILL.md` `## Inputs` and
   `references/worker.md` enforce omitting/tagging proposed fixes and tracing
   current behavior neutrally as a documentarian before ranking hypotheses.
3. Every edited `## Steps` item in both `references/worker.md` files is at or
   under 320 characters and all prose is wrapped at ~80 columns.
4. `pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-StaticChecks.ps1 -RepositoryRoot '<worktree root>' -Baseline <baseline SHA> -IncludeUntracked`
   exits `0` with `validate-skill`, `markdown-links`, `line-length`,
   `file-hygiene`, and `model-names` passing.
5. Change Workflow triggered `/external-skill-creator` validation and
   `/progressive-disclosure-review` pass with no unresolved findings.
