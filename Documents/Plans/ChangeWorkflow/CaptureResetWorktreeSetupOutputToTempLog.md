<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:37:46.058Z","dependsOn":[],"tier":2} -->
# Capture Reset-AgentWorktree.ps1 Setup Output to a Temp Log on Success

## Context

`.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1:108-111` invokes
`Initialize-AgentWorktreeSession.ps1` without redirecting its output stream:

- `Initialize-AgentWorktreeSession.ps1:122-131` runs
  `Bootstrap-AgentTools.ps1`, `Provision-WorktreeThirdParty.ps1`, and
  `Build-WorktreeTarget.ps1` for `DataPacker` and `ModelViewer`, writing
  transcript blocks and MSBuild output directly to stdout.
- Recorded workflow incident (2026-11-26,
  `agy/0af11ee1-d402-4c18-a665-00b5ce3d1efe`): running `Reset-AgentWorktree.ps1`
  on a successful reset dumped 6,437 characters of MSBuild and setup output into
  the main session context, even though main only needs the exit status and the
  final reset summary line on success.

## Design

The author recommends capturing all output from the
`Initialize-AgentWorktreeSession.ps1` invocation in
`.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1:108-111` to a
gitignored log file under the worktree's `Temp/` directory (for example
`Temp/reset-worktree-setup.log`, created after line 104 clears `Temp/`):

1. Ensure `$temp` exists before calling `Initialize-AgentWorktreeSession.ps1`,
   then redirect all streams (`*>&1`) into `Temp/reset-worktree-setup.log`
   (UTF-8 without BOM) while preserving failure detection (checking both
   thrown exceptions and `$LASTEXITCODE`).
2. On success, print only the concise reset summary line and the relative log
   path (`Temp/reset-worktree-setup.log`) so main context stays clean while the
   full setup log remains inspectable.
3. On failure, emit the captured error tail and the log path to stderr and exit
   non-zero so troubleshooting does not require a second run.

Rationale: this keeps the full MSBuild and bootstrap transcript available on
disk without polluting main's context on every routine `/reset-worktree`, and
avoids changing `Initialize-AgentWorktreeSession.ps1` itself, which interactive
worktree creation (`Start-AgentWorktreeSession.ps1`) still relies on for live
progress output.

## Critical files

- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`

## In scope

- Redirecting `Initialize-AgentWorktreeSession.ps1` output in
  `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1:103-116` to a
  log file under `Temp/`.
- Printing only the concise summary and log path on success, and printing the
  captured error tail plus log path to stderr on failure.

## Out of scope

- Changing `Initialize-AgentWorktreeSession.ps1`, `Bootstrap-AgentTools.ps1`,
  `Provision-WorktreeThirdParty.ps1`, or `Build-WorktreeTarget.ps1`.
- Changing `Start-AgentWorktreeSession.ps1` interactive console output.
- Any C++, shader, or project file changes.

## Risk tier and invariants

- **Tier 2** (scoped tool behavior in `.agents/skills/reset-worktree/`).
- No C++, determinism/CRC, serialization, wire, or shared bootstrap-lock
  semantics change.
- Failure exit codes and error messages must remain surfaced to stderr so a
  failed reset never appears to succeed silently.
- `.ps1` files must remain UTF-8 without BOM.

## Acceptance criteria

- Running `Reset-AgentWorktree.ps1` on a clean reset writes the setup/MSBuild
  output to `Temp/reset-worktree-setup.log` and emits only the concise reset
  summary and log path on stdout (under 500 characters).
- When `Initialize-AgentWorktreeSession.ps1` fails (non-zero exit or thrown
  error), `Reset-AgentWorktree.ps1` exits non-zero and prints the error tail
  and log path to stderr.
- The static-checks runner, invoked per `.agents/references/change-workflow.md`
  (Run targeted pre-review checks), passes every triggered row.

## Notes

- Line 104 of `Reset-AgentWorktree.ps1` deletes `$temp` before invoking
  `Initialize-AgentWorktreeSession.ps1`, so recreate `$temp` before writing the
  setup log.
