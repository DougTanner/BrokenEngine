<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T01:40:05.878Z","dependsOn":[],"tier":3} -->
# Serialize /compile Shared data record publication with its game build

## Context

`/compile` of a game target writes the harness launch record (the Shared data
record, `Write-AgentSharedDataRecord` in `.agents/scripts/AgentScriptCommon.psm1`)
for each build target after that target's `Invoke-WorktreeCliBuild` returns:
the Shared branch writes or removes it in the `foreach ($buildTarget ...)` loop
under `if (-not $runGeneration)` in
`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` (`Remove-SharedDataRecord`
after the post-build `Test-SharedDataUnchanged` recheck, then
`Write-AgentSharedDataRecord ... $sharedDataListing`), and the Local generation
branch writes it with an empty listing after each successful build target.

WorktreeCli serializes same-target builds in one worktree with a per-target
lock file under `.claude\build-locks` (`AcquireBuildLock` in
`Tools/WorktreeCli/BuildCommand.cpp`), held by `RunBuildExecution` only for the
MSBuild run; the handle is released when `RunBuildExecution` returns, before
the `build` command emits its result and before `/compile` writes or removes the
record.

Root cause, from code reading of the current source: record publication and
removal run outside every same-target lock. Two concurrent `/compile`
invocations of the same game target and configuration in one worktree can
interleave so the record describes a different build than the executable on
disk — for example, an older Local build writes its record after a newer
Shared build has replaced the executable and written its own record. The
harness claim (`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`)
reads the data directory from that record and runs
`Compare-AgentSharedDataRecord`, which returns early without comparing any
listing when the recorded data directory is under the worktree root, so a
`-ServerOnly` claim accepts the mismatched record. The executable's
`--verify-data` check that follows only proves the pack version matches.

The defect predates the Shared data publish identity change: at that change's
baseline the record write already followed the WorktreeCli build call outside
its lock.

## Design

Extend same-target serialization so that, per worktree, game project, build
target, and configuration, each build and the record write or removal that
follows it run under one exclusive hold; a second `/compile` of the same target
and configuration waits for the first to finish publishing its record. The
choice of mechanism is pre-staged in `## Unresolved decisions`.

## Unresolved decisions

1. Where the extended hold lives.
   - (a) `/compile` takes its own exclusive hold (a named mutex or lock file
     keyed by worktree, game project, build target, and configuration, following
     an existing pattern such as the named mutex in
     `.agents/scripts/AgentScriptCommon.psm1`) before
     `Invoke-WorktreeCliBuild` for each game build target and releases it after
     the record write or removal. WorktreeCli stays unchanged and its inner lock
     still serializes non-`/compile` callers. Keeps the change inside the
     `/compile` skill.
   - (b) WorktreeCli `build` performs the record publication itself under its
     lock. Moves record format knowledge into C++ and requires a WorktreeCli
     promotion through `/compile`.
   - Recommendation: (a), because the record is a `/compile` artifact and the
     change stays in one PowerShell owner.

## Critical files

- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `Tools/WorktreeCli/BuildCommand.cpp` (only under decision 1(b))

## In scope

- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`: the Shared and
  Local game build-target loops — acquiring and releasing the hold around each
  `Invoke-WorktreeCliBuild` call through its record write or
  `Remove-SharedDataRecord` call.
- `.agents/scripts/AgentScriptCommon.psm1`: one hold helper, only if no existing
  helper fits.
- `.agents/skills/compile/references/runtime-data-mode.md`: one sentence stating
  that record publication is serialized per target and configuration, if that
  reference already describes record writing.
- `Tools/WorktreeCli/BuildCommand.cpp` `RunBuildExecution`: only under decision
  1(b).

## Out of scope

- The record format, `Compare-AgentSharedDataRecord`, and the harness claim and
  launch scripts.
- Mode selection in `Resolve-CompileContext.ps1`, the Shared data stamp, and
  DataPacker.
- Serializing builds of different targets or configurations, or across
  worktrees.

## Risk triggers and invariants

- Tier 3: build coordination that can block other sessions' and invocations'
  builds (a new or widened exclusive hold around game builds).
- Invariant: after any set of concurrent `/compile` invocations of one game
  target and configuration in one worktree completes, that target's Shared data
  record describes the build that produced the executable on disk, or is absent.
- Invariant: builds of different targets or configurations do not wait on each
  other beyond what WorktreeCli already imposes.
- No determinism, CRC, wire, `.pack`, or `kiVersion` exposure.

## Acceptance criteria

- By code reading: every `Write-AgentSharedDataRecord` and
  `Remove-SharedDataRecord` call for a game build target runs inside the same
  exclusive hold as the build it describes, and the hold is released on every
  exit path, including a thrown error.
- A Shared `/compile` and a Local `/compile` game build still succeed, and a
  following `/agent-harness` claim of the built target succeeds.

## Notes

- Found by adversarial review while adding the publish identity to the Shared
  data stamp; the concurrent interleaving was established by source trace, not
  reproduced in a live run.
