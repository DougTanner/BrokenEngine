<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:19.184Z","dependsOn":[],"tier":2} -->
# Optimize `/update-claude-docs` Zero-Edit Syncs and `Get-AffectedAgentsDocs.ps1`

## Context

Audited workflow incidents in `.agents/skills/update-claude-docs/` show two
unnecessary-work defects in current source:

1. **Unconditional static-check rerun after zero `AGENTS.md` edits**:
   `.agents/skills/update-claude-docs/references/worker.md:54-67` step 6
   unconditionally instructs the worker to run
   `Invoke-StaticChecks.ps1 -IncludeUntracked` even when step 5 made no edits to
   any `AGENTS.md` file. Because the docs worker's static-check pass exists to
   verify its own `AGENTS.md` edits and `line-length` wrapping, running the
   full runner on a zero-edit sync repeats work already covered by main's step
   script.
2. **Full token measurement and per-file chain output when callers only need
   governing paths**:
   `.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1:4-11`
   and `:435-481` always spawn `Measure-DocumentToken` and `Measure-CodeToken`
   child `pwsh` processes and emit full per-file chain arrays plus budget
   tables. When main only needs the distinct governing `AGENTS.md` paths for
   subagent briefs, that work is wasted and inflates output returned to main.

## Design

Recommended approach:

- In `.agents/skills/update-claude-docs/references/worker.md` (`:54-67`,
  step 6):
  - Gate step 6's `Invoke-StaticChecks.ps1` run on having edited at least one
    `AGENTS.md` file. When no `AGENTS.md` file was edited, skip the static
    checks and return the zero-edit sync verdict directly.
- In `.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1`
  (`:4-11`, `:435-481`):
  - Add an optional `-GoverningPathsOnly` switch. When passed, compute the
    distinct sorted governing `AGENTS.md` paths for the supplied changed paths,
    skip `Measure-DocumentToken` and `Measure-CodeToken` child invocations, and
    emit a compact output containing only those distinct governing paths.
  - Keep the default output (when `-GoverningPathsOnly` is omitted) unchanged
    for `/update-claude-docs` workers that need full chains and token budgets.

## Critical files

- `.agents/skills/update-claude-docs/references/worker.md`
- `.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1`

## In scope

- `.agents/skills/update-claude-docs/references/worker.md`: step 6 zero-edit
  skip condition (`:54-67`).
- `.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1`:
  `-GoverningPathsOnly` switch, token-measurement skip, and compact output
  emission (`:4-11`, `:420-486`).

## Out of scope

- Changing token-budget formulas, overrides, or `AGENTS.md` content rules in
  `content-rules.md`.
- Modifying `Invoke-StaticChecks.ps1` or unrelated skills.

## Risk tier and invariants

Tier 2 — scoped tool behavior and instruction-prose behavior change
(`.agents/references/risk-tiers.md`). No C++ determinism/CRC, wire,
serialization, save/replay, threading, trust-boundary, or build/bootstrap
surfaces are touched.

Invariants to preserve:

- When `/update-claude-docs` edits at least one `AGENTS.md` file, step 6 still
  runs `Invoke-StaticChecks.ps1` and rewraps every `line-length` failure in
  edited files.
- Omitting `-GoverningPathsOnly` preserves `Get-AffectedAgentsDocs.ps1`'s
  existing JSON schema, chains, and token-budget output verbatim.
- Unknown dash-prefixed arguments still fail with exit 1
  `input.unknown-parameter` (`:387-394`).

## Acceptance criteria

- `.agents/skills/update-claude-docs/references/worker.md` step 6 skips
  `Invoke-StaticChecks.ps1` when no `AGENTS.md` file was edited and still runs
  it when any `AGENTS.md` file was edited.
- Running `Get-AffectedAgentsDocs.ps1 -GoverningPathsOnly <paths...>` returns
  only the distinct sorted governing `AGENTS.md` paths without spawning
  `Measure-Tokens.ps1` or `Measure-CodeTokens.ps1`.
- Running `Get-AffectedAgentsDocs.ps1 <paths...>` without `-GoverningPathsOnly`
  returns the existing full chains and budget sizes unchanged.
- `Invoke-StaticChecks.ps1` passes all triggered rows on the edited tree.

## Notes

- Consolidated from four audited workflow-incident keys (4 rows total)
  targeting `update-claude-docs/references/worker.md` and
  `Get-AffectedAgentsDocs.ps1`.
