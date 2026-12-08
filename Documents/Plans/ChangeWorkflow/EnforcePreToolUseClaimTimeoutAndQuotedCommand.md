<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:17.981Z","dependsOn":[],"tier":2} -->
# Enforce claim timeout and single-quoted `-Command` in `Invoke-PreToolUseHook.ps1`

## Context

Two recurring shell-invocation failures in `.agents/skills/next-plan` are
currently guarded only by prose rather than mechanically enforced by
`.agents/scripts/Invoke-PreToolUseHook.ps1`:

- Calling `Invoke-NextPlanClaim.ps1` with the default 120 s Claude Code shell
  timeout instead of `>= 600000` ms moves the claim to the background, forcing
  main to end its turn without a claim and read the background output file
  later (2026-12-07). `.agents/skills/next-plan/SKILL.md:64-65` states the
  `>= 600000` ms requirement in prose only.
- Calling `pwsh ... -Command "...$var..."` from a PowerShell outer shell
  expands `$var` in the outer shell before child `pwsh` parses it, causing
  `ParserError` failures and repeated commands (two rows on 2026-12-05).

Current source confirms `.agents/scripts/Invoke-PreToolUseHook.ps1:44-58`
enforces directory changes, `-ExecutionPolicy Bypass`, absolute script paths,
stash, in-place edits, computed deletions, sleep, and write boundaries, but
neither inspects `tool_input.timeout` for `Invoke-NextPlanClaim.ps1` nor
rejects double-quoted `pwsh ... -Command "..."` containing unescaped `$`
variables in PowerShell outer shells.

## Design

Recommended approach:

1. In `.agents/scripts/Invoke-PreToolUseHook.ps1`:
   - Add a timeout check for Claude Code `Bash` and `PowerShell` tool calls
     whose command invokes `Invoke-NextPlanClaim.ps1`: when
     `tool_input.timeout` is missing or `< 600000`, block the call with a clear
     message naming the required `>= 600000` ms timeout parameter.
   - Add a quoting check when the outer shell is PowerShell (Claude Code
     `PowerShell` tool or Antigravity CLI `run_command`): when a tokenized
     command invokes `pwsh` / `powershell` with `-Command` / `-c` followed by
     a double-quoted argument containing an unescaped `$` variable (not
     `` `$ ``), block the call and direct single-quoted `-Command '...'`.
   - Document both rules in the script's top header comment (`:1-38`).
2. In `.agents/skills/next-plan/SKILL.md:64-65`:
   - Keep the concise timeout note aligned with the hook's enforcement without
     duplicating hook mechanics.

Rationale: root `AGENTS.md` `## Directives` (`Instruction changes`) directs
turning rules a program can decide into a script or hook, leaving prose for
judgment.

## Critical files

- `.agents/scripts/Invoke-PreToolUseHook.ps1`
- `.agents/skills/next-plan/SKILL.md`

## In scope

- Adding the `Invoke-NextPlanClaim.ps1` `tool_input.timeout >= 600000` check
  for Claude Code `Bash`/`PowerShell` inputs in
  `.agents/scripts/Invoke-PreToolUseHook.ps1`.
- Adding the PowerShell outer-shell double-quoted `pwsh -Command "...$var..."`
  check in `.agents/scripts/Invoke-PreToolUseHook.ps1`.
- Keeping `.agents/skills/next-plan/SKILL.md:64-65` consistent with the hook.

## Out of scope

- Modifying Antigravity CLI `run_command` timeout behavior (which uses
  `WaitMsBeforeAsync` rather than a 600000 ms synchronous timeout).
- Parsing arbitrary code inside single-quoted `-Command '...'` bodies.

## Risk tier and invariants

- **Tier 2** (scoped tool behavior and instruction edits changing agent
  behavior, per `.agents/references/risk-tiers.md`).
- Invariants: existing PreToolUse hook rules, exit codes (`0` allow, `2` block
  on Claude Code; `0` with JSON deny on Antigravity CLI), and fail-open error
  handling on malformed input remain unchanged; valid single-quoted
  `pwsh -Command '...'` and double-quoted `-Command` calls without unescaped
  `$` remain allowed.

## Acceptance criteria

- Feeding `Invoke-PreToolUseHook.ps1` a Claude Code `Bash` or `PowerShell`
  payload invoking `Invoke-NextPlanClaim.ps1` with omitted or `< 600000`
  `timeout` exits `2` with a stderr message naming the `600000` ms requirement;
  the same payload with `timeout: 600000` exits `0`.
- Feeding `Invoke-PreToolUseHook.ps1` a PowerShell-shell payload running
  `pwsh -NoProfile -NonInteractive -Command "foreach ($p in @('a')) { $p }"`
  blocks with a message directing single-quoted `-Command '...'`; the
  single-quoted form and double-quoted `-Command` without unescaped `$`
  (e.g., `-Command "& '.agents/scripts/New-PlanFile.ps1' ..."`) are allowed.
- The static-checks runner (`Invoke-StaticChecks.ps1`) reports every triggered
  row passing.

## Notes

- Pre-existing workflow friction consolidated from audited `WorkflowIncidents.md`
  entries for `.agents/skills/next-plan` shell invocations.
