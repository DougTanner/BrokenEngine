<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T20:41:55.778Z","dependsOn":[],"tier":2} -->
# Fix: Reset-AgentWorktree.ps1 exit-0 runs leave no `Reset worktree` line in background output

## Context

`.agents/skills/reset-worktree/SKILL.md` step 1 runs
`pwsh -NoProfile -NonInteractive -File .agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`
in the background, and step 2 (`SKILL.md:38`) requires reporting the script's
final `Reset worktree` line on exit 0.

Observed symptom (2026-12-06, one `/next-plan` run, Claude Code): two runs of
that exact command, launched in the background from Claude Code's PowerShell
tool, both exited 0, and each run's captured output file was empty — no
`Reset worktree` line and no other output. The main session had no receipt to
report and checked `git status` and `HEAD` separately to confirm the reset.

Relevant source facts:

- `Reset-AgentWorktree.ps1:110` emits the `Reset worktree` line with
  `Write-Host` (PowerShell's information stream), after the setup call at
  `:108` (`Initialize-AgentWorktreeSession.ps1`).
- When the session branch is behind the primary tip, `:90`-`:97`
  fast-forwards, re-runs the updated script in a child process with
  `& pwsh -NoProfile -NonInteractive -File $PSCommandPath` (`:92`), and then
  `exit 0` (`:97`), so the receipt on that path comes only from the child.
- The supplied evidence does not record which of the two paths each run took.

Root cause is not confirmed. Unconfirmed hypothesis: `Write-Host` output, or
the child process's output on the `:92` path, is not captured by the Claude
Code background shell. The whole-file emptiness may point elsewhere (for
example to how the background task's output is read), so the hypothesis is
only a starting point.

Tier trigger: Tier 2 — one tool's scoped behavior (a Change Workflow skill
script's output contract); no determinism, wire, serialization, threading,
trust, or cross-subsystem surface.

## Design

1. Confirm the root cause with `/external-diagnose-bug` before any edit:
   reproduce a background launch of the step 1 command from Claude Code's
   PowerShell tool on a landed, clean session worktree, on both the
   fast-forward path (session branch behind the primary tip) and the
   no-advance path (already at the tip), and establish which output is lost
   and why.
2. Make the smallest fix inside the region `## In scope` bounds, so the exit-0
   output a background launch captures carries the `Reset worktree` line. The
   mechanism is left to the diagnosis. If the proven fix lies outside that
   region (for example in the host tool or in a shared module), surface it for
   re-planning instead of widening scope.

## Critical files

- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`
- `.agents/skills/reset-worktree/SKILL.md`

## In scope

- Root-cause investigation of the empty background output described in
  `## Context`.
- `Reset-AgentWorktree.ps1`: the output emission of the success path — the
  fast-forward hand-off at `:89`-`:98` and the receipt at `:109`-`:111`.
- `.agents/skills/reset-worktree/SKILL.md` `## Steps` steps 1-2: only if the
  diagnosis shows the documented invocation or receipt wording must change.

## Out of scope

- The script's refusal checks, Temp deletion, review-ref deletion, private
  clone handling, and `Initialize-AgentWorktreeSession.ps1` behavior.
- Changes to other scripts' output, shared modules under `.agents/scripts/`,
  or the host tool.
- Recording this symptom in
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`.

## Acceptance criteria

- The recorded symptom no longer reproduces: a background launch of the
  `SKILL.md` step 1 command from Claude Code's PowerShell tool that exits 0
  yields captured output containing the `Reset worktree` line, on both the
  fast-forward path and the no-advance path.
- A nonzero exit still reports its refusal or error on stderr, unchanged.

## Notes

- Reproduction needs a landed wrapper session worktree that is clean and holds
  no commits the primary tip lacks; the reset deletes that worktree's `Temp`
  directory. The supplied evidence records no further setup beyond the
  background launch described in `## Context`.
