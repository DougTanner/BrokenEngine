---
name: cleanup-worktrees
description: >-
  Attempt to remove each eligible linked worktree (never the primary checkout)
  registered to the current Broken Engine repository, wherever it lives, that
  had no recent activity, regardless of dirty or unlanded state, reporting any
  it retains; delete repository-root `Temp/` files and Codex CLI session logs
  under `~/.codex/sessions` whose last-write time passes the script's age
  cutoffs, and aged Antigravity CLI conversations. Use this skill manually each
  morning before creating new sessions, once per primary checkout; it reports
  saved Codex refs without deleting them.
argument-hint: [preview]
allowed-tools: [Read, Bash, PowerShell]
disable-model-invocation: true
---

# Cleanup Worktrees

## Purpose

Clean eligible worktrees registered to the repository (except the primary
checkout), repository-root `Temp/` items, Codex session logs, and Antigravity
CLI history using `scripts/cleanup-worktrees.ps1`.

## When to use

Run this skill manually each morning before creating new sessions. Land, or run
`/eod` in, a session you want to keep first: even an open one loses its worktree
when that was neither created lately nor had a file written directly into its
`Temp/` lately. Each primary checkout (for example `BrokenEngine` and
`BrokenEnginePublic`) only sees its own worktrees, so run it once from each.

## Steps

1. Accept either no argument or `preview`, and stop on any other argument. Done
   when the argument is one of those two.
2. Run the repository-owned script from the current checkout root with no
   switch for cleanup, or `-Preview` for preview. Done when that invocation has
   returned its report.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1
   ```

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1 -Preview
   ```

## Handoff

Return the complete report emitted by `Write-Report` in
`scripts/cleanup-worktrees.ps1`, including:

- cleanup status and checkout identity
- removed worktrees and branches
- retained worktrees with exact reasons
- reported saved `refs/codex/snapshots/*` refs
- residuals as the final line, with distinct errors and one retained-worktree
  count instead of duplicated retained entries

## Rules

- Manual invocation authorizes removal of every eligible worktree — including
  dirty or unlanded ones, with their uncommitted work — with no second
  confirmation.
- Run the script from the invoking checkout; it blocks linked worktrees. On a
  `BLOCKED` report, return the complete report and stop instead of working
  around the block so the user can act on any recovery command it contains.
- Do not recreate failed commands with broader Git or filesystem operations.
- `Get-AgentWorktreeKeepEnd` decides until when a worktree is kept. The script
  owns the other cutoffs (`$cutoff`, `Remove-AgedFiles`, the `--older-than`
  argument of its `agy conversations clean` call) and target path boundaries
  (`$tempRoot`, `$codexRoot`).
- The script deliberately refuses saved-ref deletion and global pruning, and
  never removes a worktree folder Git has not registered. It deliberately
  force-removes eligible worktrees and force-deletes their eligible session
  branches with `git branch -D`; a worktree on any other branch is removed but
  its branch is left.
