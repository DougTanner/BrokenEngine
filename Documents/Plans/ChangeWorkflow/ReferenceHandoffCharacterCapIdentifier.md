<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T14:35:46.844Z","dependsOn":[],"tier":1} -->
# Reference `$script:HandoffCharacterCap` instead of copying `4,000` in `subagent-handoff.md`

## Context

Root `AGENTS.md` `## Directives` (`Progressive disclosure`) states: "A doc names
the owning identifier and never copies a number, default, range, or tuning value
that code owns."

In `.agents/references/subagent-handoff.md:43-44` (`## Handoffs`), the doc
hardcodes the numeric cap: "The whole returned handoff stays under 4,000
characters; no skill sets its own cap." Meanwhile,
`.agents/scripts/Invoke-SubagentStopHook.ps1:26` defines and enforces
`$script:HandoffCharacterCap = 4000` in `Get-HandoffProblem` (line 52), while
its comments at lines 2-4 and 25 claim the doc owns the cap
(`# Mirrors the cap owned by .agents/references/subagent-handoff.md ## Handoffs.`).

This duplicated numeric cap was pre-existing at
`66515d7495119618eaafece23f17a32ca431b704` and was recorded as a pre-existing
progressive-disclosure residual.

## Design

The author recommends making `.agents/scripts/Invoke-SubagentStopHook.ps1`
(`$script:HandoffCharacterCap`) the sole numeric owner of the handoff character
cap so documentation cannot drift from the enforced limit:

- In `.agents/references/subagent-handoff.md` (`## Handoffs`, lines 43-44),
  replace `4,000 characters` with a reference to `$script:HandoffCharacterCap`
  in `.agents/scripts/Invoke-SubagentStopHook.ps1`, keeping the overflow and
  no-per-skill-cap rules in `subagent-handoff.md`.
- In `.agents/scripts/Invoke-SubagentStopHook.ps1` (header lines 2-4 and comment
  at line 25), update the ownership comments so they no longer point back to
  `subagent-handoff.md` as the owner of the numeric cap, avoiding circular
  ownership while still citing `subagent-handoff.md` `## Handoffs` for the
  shared handoff form and overflow rule.

## Critical files

- `.agents/references/subagent-handoff.md`
- `.agents/scripts/Invoke-SubagentStopHook.ps1`

## In scope

- `.agents/references/subagent-handoff.md` (`## Handoffs`, line 44 character-cap
  sentence)
- `.agents/scripts/Invoke-SubagentStopHook.ps1` (comments at lines 2-4 and 25
  only)

## Out of scope

- Changing the value of `$script:HandoffCharacterCap` (`4000`) or any runtime
  logic in `.agents/scripts/Invoke-SubagentStopHook.ps1`
- Editing historical Plan files under `Documents/Plans/` or unrelated
  references under `.agents/`

## Risk tier and invariants

Expected Tier 1 (mechanical documentation and comment cleanup with no runtime
behavior change). `$script:HandoffCharacterCap` remains `4000` and
`Get-HandoffProblem` behavior is unchanged. No C++, shader, determinism/CRC,
serialization/`.pack`/`kiVersion`, replay, wire, affinity, threading,
allocation, build, or live `/agent-harness` exposure.

## Acceptance criteria

- `.agents/references/subagent-handoff.md` `## Handoffs` names
  `$script:HandoffCharacterCap` in
  `.agents/scripts/Invoke-SubagentStopHook.ps1` and does not copy the numeric
  `4,000` literal.
- `.agents/scripts/Invoke-SubagentStopHook.ps1` comments no longer claim
  `subagent-handoff.md` owns the numeric cap, and the script's runtime logic and
  `$script:HandoffCharacterCap` value are unchanged.
- The static-checks runner
  (`pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-StaticChecks.ps1`)
  passes every triggered row.

## Notes

- Independent minor file overlap with
  `Documents/Plans/ChangeWorkflow/HardenChangeWorkflowGuardrails.md` and
  `Documents/Plans/ChangeWorkflow/BoundExternalGrillPlanDeltaHandoff.md`; no
  directional dependency exists.
