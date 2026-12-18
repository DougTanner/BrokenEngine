<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T15:02:55.566Z","dependsOn":[],"tier":2} -->
# Write-Capable Codex-Bridge Worker Execution Support

## Context

`.agents/scripts/Invoke-Codex.ps1` and `.agents/references/codex-bridge.md`
currently support only read-only review dispatches:

- `Invoke-Codex.ps1:148-154` appends `$promptEnding`, declaring every run
  `read-only` and disallowing temporary-directory writes.
- `Invoke-Codex.ps1:163-180` restricts `$routes` to findings-only review skills.
- `Invoke-Codex.ps1:602-605` loads `developer_instructions` strictly from
  `.codex/agents/reviewer.toml`.
- `Invoke-Codex.ps1:652-653` hardcodes `-Sandbox 'read-only'` when calling
  `Get-AgentCodexExecArguments`, even though
  `.agents/scripts/AgentScriptCommon.psm1:880-910` already supports
  `[ValidateSet('read-only', 'workspace-write')][string] $Sandbox`.

Because no shared write-capable Codex-Bridge launcher exists, workflows that
need an external Codex worker to edit files in an iterative authoring loop
(such as Blender 3D asset improvement loops or side-by-side native vs.
Codex-Bridge comparisons) cannot invoke Codex through the repository's managed
receipt, stall-timeout, auth-isolation (`OPENAI_API_KEY` refusal), and
`-CheckModels` infrastructure.

## Design

Author's recommendation (keeping existing read-only review routes strictly
read-only and reusing shared helpers in `AgentScriptCommon.psm1`):

1. **Add write-capable Codex-Bridge execution support:**
   - Either extend `.agents/scripts/Invoke-Codex.ps1` with an explicit
     write-capable worker mode/route table (e.g., selecting `-Sandbox
     'workspace-write'` and `.codex/agents/implementer.toml`
     `developer_instructions` only for explicitly opted-in write-capable worker
     skills/modes) or introduce a thin sibling launcher (e.g.,
     `.agents/scripts/Invoke-CodexWorker.ps1`) that shares the same
     `Get-AgentCodexExecArguments`, `OPENAI_API_KEY` refusal, detached run /
     `-WaitBudgetSeconds` / `-Wait`, stall timeout, `-CheckModels`, and JSON
     receipt lifecycle.
   - Author's recommendation: keep read-only review dispatch and write-capable
     worker dispatch separated by an explicit parameter or dedicated route
     metadata so a routed review skill can never accidentally execute with
     `workspace-write` permissions, and `Invoke-Codex.ps1 -ListRoutes`
     continues listing only the review routes governed by
     `.agents/references/change-workflow.md` `### Delegation roles`.
2. **Worker prompt and output contract:**
   - Use `.codex/agents/implementer.toml` `developer_instructions` for
     write-capable worker runs instead of `.codex/agents/reviewer.toml`.
   - Allow the worker to edit files inside the passed `-Worktree` (including
     temporary scratch files, Blender scripts, and asset sources) under
     `-Sandbox 'workspace-write'` while keeping the same shared handoff
     contract (`.agents/references/subagent-handoff.md` `## Handoffs`),
     auth-isolation guard (refusing inherited `OPENAI_API_KEY`), stall timeout,
     and Antigravity CLI `-WaitBudgetSeconds 0` direct-launch support
     (`.agents/references/codex-bridge.md` step 3).
   - Support an appropriate effort/preset selection from the shared `$presets`
     configuration without hardcoding model slugs in Markdown documentation.
3. **Update `.agents/references/codex-bridge.md`:**
   - Document the write-capable worker invocation, when it applies (explicitly
     invoked asset/worker workflows, never replacing native Change Workflow
     implementation roles), its `workspace-write` sandbox boundary, and how to
     verify it with a stub `codex` executable on `PATH`.

## Critical files

- `.agents/scripts/Invoke-Codex.ps1` (or new companion script under
  `.agents/scripts/` sharing `AgentScriptCommon.psm1`)
- `.agents/scripts/AgentScriptCommon.psm1` (`Get-AgentCodexExecArguments` at
  lines 880-910)
- `.agents/references/codex-bridge.md`
- `.codex/agents/implementer.toml` (read-only role instructions input)

## In scope

- Adding write-capable (`workspace-write`) Codex-Bridge worker execution using
  `.codex/agents/implementer.toml`, `Get-AgentCodexExecArguments`,
  `OPENAI_API_KEY` refusal, stall timeout, wait/resume lifecycle, and structured
  JSON receipt output.
- Preserving strict `read-only` sandboxing and unchanged `-ListRoutes` output
  for every existing review route in `Invoke-Codex.ps1`.
- Documenting the write-capable bridge invocation and verification procedure in
  `.agents/references/codex-bridge.md`.

## Out of scope

- Changing the Change Workflow rule that native `implementer` executes standard
  implementation, propagation, docs, and finalization slices
  (`.agents/references/change-workflow.md` `### Delegation roles`).
- Modifying `.codex/agents/*.toml`, `.claude/agents/*.md`, or
  `.agents/agents/*.md` role bodies or model settings.
- Authoring 3D asset-pipeline skills or running asset comparisons.
- Modifying any C++, shader, or game project files.

## Risk triggers and invariants

- **Change Workflow Tier 2 trigger:** Scoped change to `.agents/scripts/` and
  `.agents/references/codex-bridge.md` that adds new agent-tooling behavior;
  touches no engine runtime, determinism/CRC, wire, serialization, save/replay,
  threading, build/bootstrap coordination, or server trust boundaries.
- **Read-only review isolation invariant:** Every review route listed by
  `Invoke-Codex.ps1 -ListRoutes` must continue running with `-Sandbox
  'read-only'` and `.codex/agents/reviewer.toml` `developer_instructions`.
- **Auth isolation invariant:** Inherited `OPENAI_API_KEY` must still be
  refused with exit `126` so headless Codex runs never silently bill metered
  API credits.
- **No model names in instruction prose:** Keep all Markdown documentation under
  `.agents/` free of model family names and slugs so `Invoke-StaticChecks.ps1`
  `model-names` passes.

## Acceptance criteria

1. Running the write-capable Codex-Bridge launch with a stub `codex` first on
   `PATH` (per `.agents/references/codex-bridge.md` `## Rules`) proves that
   `codex exec` receives `--sandbox workspace-write`, `-C <worktree>`, and
   `developer_instructions` from `.codex/agents/implementer.toml`, refuses an
   inherited `OPENAI_API_KEY` with exit `126`, and returns a valid structured
   JSON receipt and captured handoff output.
2. Running an existing routed review skill through `Invoke-Codex.ps1` with the
   same stub `codex` proves that `--sandbox read-only`,
   `.codex/agents/reviewer.toml`, `$promptEnding`, and `Invoke-Codex.ps1
   -ListRoutes` remain unchanged.
3. `.agents/references/codex-bridge.md` documents the write-capable worker
   interface without violating progressive disclosure, and
   `Invoke-StaticChecks.ps1` passes with exit `0` (including `model-names`,
   `markdown-links`, `file-hygiene`, and `line-length`).

## Notes

- Verify all launcher behavior offline with a stub `codex` on `PATH` before any
  live Codex CLI check; do not hardcode a model slug outside script preset
  configuration.
