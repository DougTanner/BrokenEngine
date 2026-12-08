<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:15.213Z","dependsOn":[],"tier":3} -->
# Narrow `/compile` Recommended Targets and Harden `shared-data.refresh-overlap`

## Context

Audited workflow incidents in `.agents/skills/compile/scripts/` show three
defects in current source:

1. **Over-broad `Engine/` and shader target recommendations**:
   `.agents/skills/compile/scripts/Resolve-CompileContext.ps1:138-144`
   (`Get-ContextRecommendedTargets`) matches broad `'Engine/'` for both Client
   Debug, Server Debug, and ModelViewer Debug, and matches
   `"Projects/$Project/Data/Shaders/"` for Server Debug as well as Client
   Debug. As a result, server-only changes under `Engine/Source/Server/`
   recommend unnecessary Client Debug and ModelViewer Debug builds, and
   client-only or shader-only changes recommend unnecessary Server Debug
   builds.
2. **Unnecessary `shared-data.refresh-overlap` abort when a concurrent refresh
   produced a compatible new stamp**:
   `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1:382-390` checks
   `$stamp -cne [string]$context.sharedDataStamp` inside
   `Invoke-AgentBootstrapLock` and aborts immediately with
   `shared-data.refresh-overlap`, skipping remaining build targets even when
   the concurrent refresh wrote a new valid stamp that still satisfies
   `Get-AgentDataInputChanges` for the session's current files.
3. **Omitted `SharedDataStamp.txt` path in `shared-data.refresh-overlap`
   diagnostic**:
   `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1:387` mentions
   `SharedDataStamp.txt` in prose without printing the exact `$stampPath`
   returned by `Get-AgentSharedDataStampPath $primary $gameProject`, making
   recovery harder to verify.

## Design

Recommended approach:

- In `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
  (`Get-ContextRecommendedTargets`, `:138-144`):
  - Narrow path-prefix matching using target-specific affinity so
    `Engine/Source/Server/` triggers only Server Debug,
    `Engine/Source/Client/` and `Projects/<Project>/Data/Shaders/` do not
    trigger Server Debug, and changes outside `Projects/ModelViewer/`,
    `Common/`, shared client-rendering `Engine/` paths, or BES shaders do not
    trigger ModelViewer Debug.
  - Keep shared paths (e.g., `Common/`, `Engine/Source/Frame/`,
    `Engine/Source/Network/`, and other client+server `Engine/` directories)
    recommending both Client and Server Debug so no required build is dropped.
- In `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` (`:382-390`):
  - Compute `$stampPath = Get-AgentSharedDataStampPath $primary $gameProject`
    once and include `$stampPath` in the `shared-data.refresh-overlap`
    diagnostic message.
  - When `$stamp` is non-empty and differs from `$context.sharedDataStamp`
    under `Invoke-AgentBootstrapLock`, re-check whether the session's data
    inputs still match `$stamp` (using the same `Get-AgentDataInputChanges`
    compatibility rule that mode selection uses) before aborting: if the new
    published Shared data is valid and has no data-input delta against the
    session, proceed with the fresh listing under the lock; otherwise abort
    with `shared-data.refresh-overlap` naming `$stampPath`.

## Critical files

- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`

## In scope

- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`:
  `Get-ContextRecommendedTargets` (`:130-152`).
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`: Shared-data stamp
  recheck and diagnostic message inside `Invoke-AgentBootstrapLock`
  (`:380-395`).

## Out of scope

- Changing `runtime-data-mode.md` Shared vs. Local mode-selection policy or
  adding a mode-override flag.
- Modifying `WorktreeCli` C++ code, `Invoke-AgentBootstrapLock` locking
  mechanics, or MSBuild project files.

## Risk tier and invariants

Tier 3 — build/bootstrap coordination that can block other sessions
(`.agents/references/risk-tiers.md`), because `Invoke-CompileBuild.ps1` edits
the `Invoke-AgentBootstrapLock` critical section and Shared-data stamp
freshness check.

Invariants to preserve:

- Never proceed in Shared mode when `SharedDataStamp.txt` is missing,
  unreadable, or inconsistent with the session's data inputs; stale Shared data
  must still abort or fall back to a Local rerun.
- `Get-ContextRecommendedTargets` must never omit a target that compiles a
  changed file (check project affinity rules in
  `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/AGENTS.md` and
  `ModelViewer` project membership before narrowing prefixes).
- Keep the `Invoke-AgentBootstrapLock` critical section bounded and
  non-blocking for other sessions.

## Acceptance criteria

- Given a server-only diff under `Engine/Source/Server/`,
  `Resolve-CompileContext.ps1` recommends `<Project>Server` Debug and omits
  `<Project>` Client Debug and `ModelViewer` Debug.
- Given a client-only diff under `Engine/Source/Client/` or a shader-only diff
  under `Projects/<Project>/Data/Shaders/`, `Resolve-CompileContext.ps1` omits
  `<Project>Server` Debug.
- Given a shared diff under `Common/` or shared `Engine/Source/` directories,
  `Resolve-CompileContext.ps1` still recommends both Client and Server Debug.
- In `Invoke-CompileBuild.ps1`, when `SharedDataStamp.txt` is updated
  concurrently to a new valid stamp with no data-input delta for the session,
  the Shared listing proceeds instead of aborting; when the stamp is missing or
  incompatible, `shared-data.refresh-overlap` aborts and includes the exact
  `$stampPath` in its diagnostic.
- `Invoke-StaticChecks.ps1` passes all triggered rows on the edited tree.

## Notes

- Consolidated from three audited workflow-incident keys (5 rows total)
  targeting `Resolve-CompileContext.ps1` and `Invoke-CompileBuild.ps1`.
