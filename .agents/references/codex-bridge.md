# Codex Bridge

## Purpose

Runs one routed review brief or opt-in write-capable worker brief
(`## Write-capable workers`) on Codex headless in a worktree from a non-Codex
host, returning its result and out-file path without entering this session. A
bridge run is a delegated context
([`subagent-reporting.md`](subagent-reporting.md)
`## Delegated execution context`), not an inline run.

## When to use

Dispatched per the Codex-bridge rule in
[`change-workflow.md`](change-workflow.md) `### Delegation roles`.

## Inputs

- Prompt — fresh repo-relative `Temp/` task brief (`subagent-reporting.md`
  `## Task brief`) with scoped host evidence per step 2. When one review round
  launches two or more bridge reviews, write the task-brief fields every launch
  of the round shares once to one fresh repo-relative `Temp/` `<shared>` file
  and keep in Prompt only the fields this launch does not share (at least
  `Skill:`); the two files together are that launch's task brief
  (`Invoke-Codex.ps1` `.NOTES`).
- Worktree — this session's worktree.
- `-Skill` — bare skill name from the `-ListRoutes` key (`$routes` and
  `$presets` own preset selection and validation).
- `-Mode` — pass the `<mode>` suffix whenever the `-ListRoutes` key is
  `<skill>:<mode>`; omit otherwise.

## Steps

1. Select the launch environment before checking models. Use the direct shell
   on hosts such as Claude Code. On Antigravity CLI, use the official
   per-command host request when available and granted, with the configured
   Codex PATH (confirm worker survival across calls only for workflows that
   resume after the launch shell exits; direct launches follow step 3). When
   that environment is unavailable, unproven, or declined, honor any declined
   action and take the `## Rules` session-wide native `reviewer` fallback.

   Once per non-Codex session before the first launch, run the check from the
   adopted worktree root in the selected environment with the same PATH and
   temporary-root overrides as the launch.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-Codex.ps1 -CheckModels
   ```

   Branch on receipt `status` (`Invoke-Codex.ps1` `.NOTES` owns exit codes and
   fields): `pass` proceeds; `blocked` reports blocked slugs once and proceeds;
   `error`, no receipt, or any other non-zero exit reports diagnostics once and
   takes the `## Rules` native `reviewer` fallback. Done when handled.
2. On the launch host, reuse complete evidence or produce only what the
   read-only review requires. Skip Git for file-only briefs.
   - For a required worktree comparison, use the skill's baseline, optional
     committed head, and `git --literal-pathspecs diff --no-color --no-ext-diff
     --no-textconv --find-renames` with `--` plus scoped literal paths. Preserve
     rename endpoints, deletion sides, and binary metadata. For approved
     untracked additions use `git diff --no-index` against `/dev/null` with the
     same output options (exit 1 means differences). Use the owning repository
     and inventory revisions per `subagent-reporting.md`
     `## Delegated execution context`.
   - The reviewer reads accessible historical commits, refs, complete diffs,
     contracts, and filtered worktree registration directly.
   - Leave helpers the skill's `## Inputs` has the reviewer run to the
     reviewer, passing only inputs that section names. For other inventory and
     Git-dependent helpers, use the skill's `## Inputs`, supply native status
     and intact parsed results, and report producer failures or coverage gaps
     before launch. The reviewer selects from official rows.
   - For inaccessible transcript stores, supply only evidence the skill's
     `## Inputs` admits.

   Cite evidence under `Scope` as source material. Store large evidence in
   fresh, worktree-readable `Temp/` files.

   `Invoke-Codex.ps1` appends the bridge-only `read-only` and final verdict-line
   rules (`$promptEnding`) to every launch.
3. Run the public launch once from the same worktree root and environment as
   step 1, with a fresh repo-relative `Temp/` `<out>`. For direct launch and
   wait on blocking-shell hosts such as Claude Code, use a timeout `>= 600000`
   ms; to run several launches at once there, make each a foreground call with
   `-WaitBudgetSeconds 1` and resume each `running` receipt with step 4. For a
   direct Antigravity CLI launch, pass `-WaitBudgetSeconds 0` to
   `Invoke-Codex.ps1` via `run_command` with `WaitMsBeforeAsync: 10000` and
   await its asynchronous wakeup, because `run_command` has no 600s cap and its
   Windows Job Object terminates detached children if the parent exits early
   with `running`. Resolve an ambiguous return using the receipt and run
   identity before falling back.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-Codex.ps1 -Skill <skill> [-Mode <mode>] -Worktree '<worktree>' -PromptFile '<prompt>' [-SharedPromptFile '<shared>'] -OutFile '<out>' [-WaitBudgetSeconds <n>]
   ```

   `Invoke-Codex.ps1` `.NOTES` owns receipt, stdout, separator, and wait. Done
   when the receipt returns: for a launch or `-Wait` call the Claude Code host
   moves to the background, in its completion notification or, when that lacks
   the receipt or, on `completed`, the result, in one read of the task's output.
4. After the original shell exits with `running`, use the actual run ID and
   resume with one call per receipt under step 3's wait rule.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-Codex.ps1 -Wait '<runId>'
   ```

   Active runs can take several minutes; `Invoke-Codex.ps1` `.NOTES` owns the
   stderr-inactivity stall timeout. Done on `completed`, `malformed`, or
   `failed`.
5. Proceed on `completed` (`retried: true` needs no action); route every run
   failure `## Rules` names to `## Rules`. Done when handled.

## Rules

- A run fails on a `failed` or `malformed` receipt (`Invoke-Codex.ps1` `.NOTES`
  owns exit-code semantics), a non-zero `Invoke-Codex.ps1` exit, or a
  `completed` result main judges malformed (leaked notes or wrong task). Read
  the receipt's `reason`, launcher stderr on a non-zero exit, and the run and
  stderr records from the launch environment (`$recordDirectory`,
  `Get-RunRecordPath`, `Get-StderrRecordPath` in `Invoke-Codex.ps1`) when
  available. On a launcher exit refusing the brief (`Invoke-Codex.ps1`
  `.NOTES`), fix the brief and relaunch.
- Dispatch a native `reviewer` fallback carrying the launch's task brief text
  unchanged (for `-SharedPromptFile`, `<shared>` + blank line + `<prompt>`):
  - Single-run fallback (for this run alone, keeping Codex enabled for later
    routed briefs): any `failed` or `malformed` receipt or malformed `completed`
    result, including content-filter or policy refusals, unless records show the
    Codex usage limit is exhausted.
  - Session-wide fallback (for this run and every later routed brief in the
    session, without launching Codex, reporting once to the user with the
    failure cause and any script, auth, or config error to fix): an
    unavailable, unproven, or declined step 1 direct shell, a step 1
    `-CheckModels` failure, any non-brief-refusal non-zero `Invoke-Codex.ps1`
    exit, or records showing the Codex usage limit is exhausted.
- Verify launcher changes without Codex CLI from PowerShell 7 by running step
  3's launch command with a stub `codex` first on `PATH`:
  ```powershell
  $p = $env:PATH; try { $env:PATH = "<stub dir>;$p"; <step 3 launch command> } finally { $env:PATH = $p }
  ```

## Write-capable workers

Opt-in for authoring, asset, or worker workflows only; keep Change Workflow
`implementer` slices native (`change-workflow.md` `### Delegation roles`).
Launch via step 3 with `-Skill implementer` (`$workerRoutes`, omitted from
`-ListRoutes`), reusing steps 1, 3, 4, and `## Rules`'s stub-`codex` command;
`Invoke-Codex.ps1` `.NOTES` owns its sandbox, role instructions, single attempt,
output checks, and verbatim stdout. On failure or `malformed`, use `## Rules`'s
diagnostics and brief-refusal relaunch only — skip the native `reviewer`
fallback and return the result for caller reconciliation of partial edits.

## References

- [../scripts/Invoke-Codex.ps1](../scripts/Invoke-Codex.ps1) — launcher
  (`.NOTES` owns routes, role instructions, sandbox, retries, receipts, exit
  codes, and `-CheckModels`).
