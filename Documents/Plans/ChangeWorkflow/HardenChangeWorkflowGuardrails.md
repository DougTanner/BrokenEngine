<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T21:11:29.801Z","dependsOn":[]} -->
# Harden Change Workflow Guardrails, Health Audit, and Trust Map

## Context

Several Change Workflow rules in this repository currently rely solely on prose
instructions rather than deterministic hooks or scripts, and long sessions lack
a post-compaction re-grounding reminder and a one-pass session health audit.
Six targeted improvements close those gaps using the existing PowerShell hook
and static-check infrastructure:

1. **Compaction resilience and read-only `/health` audit**: Claude Code's
   unfiltered `SessionStart` hook in `.claude/settings.json` already re-injects
   the four parts of `change-workflow.md` and `risk-tiers.md` on compaction,
   but emits no compact reminder to re-ground from disk and tool state (branch,
   plan claim, open review round, `Temp/` artifacts). Meanwhile, checking stale
   worktrees, lingering engine/tool processes, `WorktreeCli` lock/claim state,
   orphaned `Temp/` files, and open review rounds currently requires multiple
   ad-hoc commands.
2. **Shell `sleep` / polling-loop block**: `.agents/scripts/Invoke-PreToolUseHook.ps1`
   blocks directory changes, `-ExecutionPolicy Bypass`, absolute script paths,
   unsafe `git stash`, in-place `sed`/`perl`, and computed deletions, but does
   not block `sleep`, `Start-Sleep`, or shell polling loops that waste turns
   instead of using reactive wakeup or host scheduling/wait tools.
3. **Subagent write-boundary guardrail**: `PreToolUse` currently matches only
   shell tools (`Bash|PowerShell` in `.claude/settings.json`, `run_command` in
   `.agents/hooks.json`) and does not guard file-writing tools against writes
   outside the session worktree root.
4. **Handoff disk-existence check**: `.agents/scripts/Invoke-SubagentStopHook.ps1`
   checks handoff field presence, ordering, and character cap, but does not
   verify that repo-relative paths cited in `Changed files:` or `Evidence:`
   actually exist on disk (or were legitimately deleted in Git).
5. **Removed-line risk-escalation signal**: `.agents/scripts/Invoke-StaticChecks.ps1`
   scans added lines for `model-names` and `comment-values`, but never scans
   removed C++ lines for deleted assertions, synchronization primitives, or
   trust-boundary checks that may warrant Tier-3 escalation or extra review
   scrutiny.
6. **Code-enforced vs. prompt-enforced trust map**: No single reference table
   records which Change Workflow rules are enforced by code (hooks, scripts,
   `WorktreeCli`) versus prose instructions, and across which hosts.

## Design

### 1. Compaction reminder and read-only `/health` skill

- **Compaction reminder in `.agents/scripts/Write-SessionWorkflowContext.ps1`**:
  Add a `-CompactReminder` switch (alternative parameter set alongside `-Part`,
  still supporting `-InjectStepsJson`). When invoked with `-CompactReminder`,
  emit a concise, self-contained post-compaction re-grounding checklist without
  duplicating `change-workflow.md` prose: re-check current branch/working tree
  (`git status -sb`), active Plan claim (`WorktreeCli plan claim-status`), open
  review-round state (`Get-ChangeWorkflowSteps.ps1`), and any execution card or
  `Temp/` receipts before acting from compacted memory.
- **Host hook wiring**:
  - `.claude/settings.json`: add a `SessionStart` entry with
    `"matcher": "compact"` running
    `pwsh -NoProfile -File .agents/scripts/Write-SessionWorkflowContext.ps1 -CompactReminder`
    alongside the existing unfiltered `SessionStart` entries (which continue to
    re-inject Parts 1-4 on `startup`, `resume`, `clear`, and `compact`).
  - `.agents/hooks.json` and `.codex/config.toml`: leave `SessionStart`
    unchanged because neither host currently exposes a documented `compact`
    hook matcher in this repository's hook schema; record that host difference
    explicitly in the trust map and use `/health` for manual orientation.
- **Read-only `/health` skill**:
  - Add main-session skill `.agents/skills/health/SKILL.md` (no
    `references/worker.md`, `disable-model-invocation: true`,
    `allowed-tools: [Read, Bash, PowerShell]`), following
    `.agents/references/skill-skeleton.md` section order and length caps.
  - Add `.agents/skills/health/scripts/Get-SessionHealth.ps1` (strict mode,
    read-only, sets `GIT_OPTIONAL_LOCKS=0`, writes nothing to disk, exits `0`
    on report and `1` on unexpected error). In one pass, report:
    1. **Worktrees**: parse `git worktree list --porcelain`; report current
       worktree branch/dirty count, any prunable worktrees, and any non-primary
       worktree older than 48 hours by creation time (matching
       `cleanup-worktrees.ps1`).
    2. **Lingering processes**: read-only `Get-Process` query for
       `BrokenEngineSandbox`, `BrokenEngineSandboxServer`, `ModelViewer`,
       `AgentHarness`, `WorktreeCli`, `ServerMonitor`, and any running
       `Coretide*` executables, reporting name, PID, and start time/age.
    3. **`WorktreeCli` lock and claim status**: if `WorktreeCli.exe` is present
       at `Tools/WorktreeCli/Platforms/VisualStudio2026/Output/WorktreeCli.exe`,
       invoke `lock status --repo <common-dir>` and
       `plan claim-status --repo <common-dir> --worktree <root>` read-only;
       otherwise report `unavailable`.
    4. **Orphaned `Temp/` files**: scan `<worktree>/Temp/` (skipping reparse
       points), reporting total file count/bytes and files whose last-write
       time is 48+ hours old.
    5. **Open review-round state**: import `.agents/scripts/SessionChangeInventory.psm1`
       and call `Get-ReviewRoundState -RepositoryRoot <root> -ChainOnly`,
       reporting whether an open round exists (round number, snapshot SHA,
       phase, owed keys), the last closed round, or `none`.

### 2. Block shell `sleep` and polling loops in `Invoke-PreToolUseHook.ps1`

- In `.agents/scripts/Invoke-PreToolUseHook.ps1`:
  - Add `$script:SleepCommands = @('sleep', 'start-sleep')` and a
    `$script:Messages.SleepPolling` message instructing the agent to use
    reactive wakeup, background-task notifications, or host scheduling/wait
    tools instead of `sleep`, `Start-Sleep`, or shell polling loops.
  - Add `Test-SleepCommand($Element)` matching command names in
    `$script:SleepCommands` and the PowerShell .NET sleep call
    `^\[(?:system\.)?threading\.thread\]::sleep$`. Because
    `AgentShellLexer.psm1` already splits statements across `;`, `&&`, `||`,
    `|`, `{`, `}`, `(`, `)`, newlines, and nested `$(...)`/backtick
    substitutions, any `sleep` or `Start-Sleep` inside a `while`/`for`/`until`
    loop is tokenized as its own element and blocked deterministically while
    quoted text, heredocs, and tracked scripts run via `pwsh -File` remain
    unaffected.
  - Call `Test-SleepCommand` inside `Get-ElementViolation`.

### 3. Write-boundary guardrail in `PreToolUse`

- Extend `.agents/scripts/Invoke-PreToolUseHook.ps1` to handle file-writing
  tools in addition to shell tools, reusing its stdin parsing, fail-open error
  handling, Antigravity JSON deny / Claude exit-2 stderr contracts, and
  `AgentShellLexer.psm1` path helpers (`ConvertTo-ComparablePath`,
  `Test-UnderDirectory`):
  - Add `Test-AllowedWritePath([string] $TargetPath, [string] $CwdPath, [bool] $IsAntigravity)`
    and `$script:Messages.WriteBoundary`.
  - A write target is allowed when its comparable full path is inside
    `$CwdPath` (covering the session worktree, `<worktree>/Temp/`, and any
    nested `Projects/<Project>/` clone).
  - Safe exemption: on Antigravity CLI, also allow paths under the host's
    artifact directory (`~/.gemini/antigravity-cli/brain/`).
  - **Host scoping**:
    - Claude Code (`.claude/settings.json`): add a `PreToolUse` matcher for
      `Write|Edit|MultiEdit|NotebookEdit` invoking `Invoke-PreToolUseHook.ps1`.
      In `Invoke-PreToolUseHook.ps1`, inspect `tool_input.file_path` (or
      `tool_input.notebook_path` for `NotebookEdit`) when the payload carries a
      non-empty `agent_id` or `agent_type` (subagent invocation), blocking
      writes outside `$cwdPath`.
    - Antigravity CLI (`.agents/hooks.json`): add a `PreToolUse` matcher for
      `write_file|edit_file` invoking `scripts/Invoke-PreToolUseHook.ps1`. In
      `Invoke-PreToolUseHook.ps1`, inspect `toolCall.args.Path` and block
      writes outside `$cwdPath` and `~/.gemini/antigravity-cli/brain/`.
    - Codex (`.codex/config.toml`): leave unchanged; Codex enforces workspace
      write boundaries natively via its sandbox. Record this in the trust map.

### 4. Disk-existence check in `Invoke-SubagentStopHook.ps1`

- In `.agents/scripts/Invoke-SubagentStopHook.ps1`:
  - Update `Get-HandoffProblem([string] $Message, [string] $Cwd)` to call a new
    helper `Get-HandoffPathProblem([string[]] $Lines, [string] $Cwd)` after the
    existing field/order/length checks when `$Cwd` is a non-empty existing
    directory.
  - Extract candidate paths from the `Changed files:` and `Evidence:` field
    blocks (inline value on the field line plus any subsequent non-field,
    non-fence rows until the next required field header or closing code fence).
    Skip `none` and non-path summary text (tokens lacking both `/` and a file
    extension, such as overflow counts like `5 files`).
  - For each extracted path:
    - Strip surrounding backticks and trailing selectors (` ## ...`, `:line`,
      ` — ...`, ` - ...`).
    - Under `Evidence:`: resolve relative paths against `$Cwd` (allow existing
      absolute paths such as Codex `<out>` files) and require
      `Test-Path -LiteralPath`.
    - Under `Changed files:`: resolve relative paths against `$Cwd`; if absent
      on disk, accept only when Git (`git -C $Cwd status --porcelain=v1 --` or
      `git -C $Cwd diff --name-status HEAD --`, with `GIT_OPTIONAL_LOCKS=0`)
      confirms the path was deleted or renamed away. Otherwise return a problem
      string naming the missing path so Claude Code sends the subagent back
      once (respecting `stop_hook_active`).

### 5. Scan removed C++ lines for risk escalation in `Invoke-StaticChecks.ps1`

- Add a report-only `removed-risk-signals` check to
  `.agents/scripts/Invoke-StaticChecks.ps1` (recommended over
  `Get-ChangeWorkflowSteps.ps1` because `Invoke-StaticChecks.ps1` already owns
  diff-line scanning and report-only rows like `instruction-size`, and avoids
  coupling to the planned `WorktreeCli` migration of `Get-ChangeWorkflowSteps.ps1`):
  - Bump `schemaVersion` from `broken-engine-static-checks/v13` to
    `broken-engine-static-checks/v14` (and update `Test-InvokeStaticChecks.ps1`)
    with no backward-compatibility alias.
  - Add `Get-RemovedLine([string[]] $DiffArguments, [string[]] $Paths, [string] $Root)`
    mirroring `Get-AddedLine`, parsing `--- a/<path>`, `@@ -<oldStart>... @@`,
    and `-` lines in hunks (including deleted tracked files `status -ceq 'D'`).
  - Add `Invoke-RemovedRiskSignalCheck([object] $Inventory)`:
    - Triggers when any changed `cpp` or `dual-language-header` entry exists on
      the baseline side (modified, renamed, or deleted; skips untracked-only
      additions).
    - Tokenizes each removed line with `$script:CppTokenPattern` and inspects
      only non-comment, non-string-literal tokens to avoid comment/log false
      positives.
    - Flags three signal categories:
      - `assert`: `ASSERT`, `CHECK_HRESULT`, `VERIFY_SUCCESS`, `static_assert`,
        `GLM_STATIC_ASSERT`, `IM_ASSERT`, `JSON_ASSERT`
      - `locking`: `std::mutex`, `std::shared_mutex`, `std::lock_guard`,
        `std::unique_lock`, `std::scoped_lock`, `std::shared_lock`,
        `std::atomic`, `SRWLOCK`, `CRITICAL_SECTION`, `AcquireSRWLock`,
        `EnterCriticalSection`, `memory_order_`
      - `trust-boundary`: removed calls or checks matching
        `Validate|Reject|Disconnect|Corrupt` or `return false` / `return;`
        inside `Engine/Source/Network/`, `Engine/Source/Server/`,
        `Engine/Source/File/`, or `Tools/WorktreeCli/`
    - Returns a report-only row:
      `New-CheckRow 'removed-risk-signals' $true 'pass' ([ordered]@{ signalCount = $signals.Count; signals = [object[]] $signals.ToArray() })`.
      It never fails the static-checks exit code by itself; instead it surfaces
      concrete removed-invariant evidence for main and reviewers to evaluate
      Tier-3 escalation.

### 6. Code-enforced vs. prompt-enforced trust map

- Add `.agents/references/workflow-trust-map.md` as the single owning location
  for a concise Markdown table mapping Change Workflow rules to:
  - **Rule / invariant**
  - **Enforcement** (`Code-enforced`, `Partial (code + prompt)`, or
    `Prompt-enforced`)
  - **Mechanism / owner** (exact script, hook, or `WorktreeCli` command, or
    prose owner)
  - **Host coverage** (Claude Code, Antigravity CLI, Codex, or host-agnostic)
- Add a one-line cross-reference to `.agents/references/workflow-trust-map.md`
  in `.agents/references/change-workflow.md` (verifying `session-context` stays
  within the 9,500-character per-part budget).

### 7. Regression tests for hooks and new static check

- Add `.agents/scripts/Test-Hooks.ps1` testing:
  - `Invoke-PreToolUseHook.ps1`: `sleep`, `Start-Sleep`, `while`+`Start-Sleep`,
    Bash `while`+`sleep`, `[Threading.Thread]::Sleep`, negative non-blocking
    quoted/echo cases, and write-boundary allow/deny cases for both Claude Code
    (subagent vs. main) and Antigravity CLI (in-worktree, outside-worktree,
    and artifact-dir exemption).
  - `Invoke-SubagentStopHook.ps1`: existing file passes, deleted-in-Git file
    passes, missing `Changed files:` path blocks, missing `Evidence:` path
    blocks, overflow count summary passes, `stop_hook_active` bypasses.
  - `Write-SessionWorkflowContext.ps1 -CompactReminder` (plain and
    `-InjectStepsJson`).
- Extend `.agents/scripts/Test-InvokeStaticChecks.ps1` to assert
  `broken-engine-static-checks/v14` and test `removed-risk-signals` on a
  scratch C++ file removing `ASSERT(...)`, `std::lock_guard`, and a comment
  mentioning `ASSERT` (confirming comment text does not trigger).

## Critical files

- `.agents/scripts/Write-SessionWorkflowContext.ps1`
- `.claude/settings.json`
- `.agents/hooks.json`
- `.agents/skills/health/SKILL.md` (new)
- `.agents/skills/health/scripts/Get-SessionHealth.ps1` (new)
- `.agents/scripts/Invoke-PreToolUseHook.ps1`
- `.agents/scripts/Invoke-SubagentStopHook.ps1`
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/Test-InvokeStaticChecks.ps1`
- `.agents/scripts/Test-Hooks.ps1` (new)
- `.agents/references/workflow-trust-map.md` (new)
- `.agents/references/change-workflow.md`

## In scope

- `.agents/scripts/Write-SessionWorkflowContext.ps1`: `param(...)` block and
  output path to add `-CompactReminder` (compatible with `-InjectStepsJson`).
- `.claude/settings.json`: `hooks.SessionStart` (add `matcher: "compact"`
  entry) and `hooks.PreToolUse` (add `matcher: "Write|Edit|MultiEdit|NotebookEdit"`
  entry).
- `.agents/hooks.json`: `change-workflow.PreToolUse` (add
  `matcher: "write_file|edit_file"` entry).
- `.agents/skills/health/SKILL.md` and
  `.agents/skills/health/scripts/Get-SessionHealth.ps1`: new read-only
  main-session health audit skill and deterministic helper script.
- `.agents/scripts/Invoke-PreToolUseHook.ps1`: header comment,
  `$script:SleepCommands`, `$script:Messages`, new `Test-SleepCommand`,
  `Get-ElementViolation`, new `Test-AllowedWritePath`, and main Claude/Antigravity
  dispatch block.
- `.agents/scripts/Invoke-SubagentStopHook.ps1`: header comment,
  `Get-HandoffProblem`, new `Get-HandoffPathProblem`, and main stdin handler
  passing `$hook.cwd`.
- `.agents/scripts/Invoke-StaticChecks.ps1`: header comment, `schemaVersion`
  (`v13` -> `v14`), new `Get-RemovedLine`, new `Invoke-RemovedRiskSignalCheck`,
  and `$checks` array in the main runner block.
- `.agents/scripts/Test-InvokeStaticChecks.ps1`: `schemaVersion` assertion and
  `removed-risk-signals` regression cases.
- `.agents/scripts/Test-Hooks.ps1`: new regression test script for
  `Invoke-PreToolUseHook.ps1`, `Invoke-SubagentStopHook.ps1`, and
  `Write-SessionWorkflowContext.ps1 -CompactReminder`.
- `.agents/references/workflow-trust-map.md`: new code-enforced vs.
  prompt-enforced reference table.
- `.agents/references/change-workflow.md`: single cross-reference line pointing
  to `workflow-trust-map.md`.

## Out of scope

- Modifying C++ engine, game, or `Tools/WorktreeCli` source code.
- Adding unsupported or speculative hook event names to `.agents/hooks.json` or
  `.codex/config.toml` (such as unverified `PostCompact` or `SubagentStop`
  events).
- Auto-killing lingering processes, deleting `Temp/` files, or removing
  worktrees in `/health` (cleanup remains owned by `/cleanup-worktrees`).
- Changing `Get-ChangeWorkflowSteps.ps1` or `ReviewRounds.psm1` round-routing
  rules (leaving them clean for the planned `WorktreeCli` migration).
- Making `removed-risk-signals` a hard-failing static check (it remains
  report-only like `instruction-size`).

## Risk tier and invariants

- **Risk tier**: Tier 2 — scoped behavior across Change Workflow hooks,
  static-check script, a new read-only skill, and workflow documentation. No
  C++ runtime, determinism/CRC, wire/serialization, threading, or cross-session
  build/bootstrap coordination surfaces are modified.
- **Invariants**:
  - Hooks must always fail open on unexpected script errors or malformed JSON
    so no host tool or subagent is trapped.
  - `Write-SessionWorkflowContext.ps1` Parts 1-4 must remain at or under
    9,500 characters each (`session-context` static check passes).
  - `/health` and `Get-SessionHealth.ps1` must be strictly read-only (zero
    disk writes, `GIT_OPTIONAL_LOCKS=0`, never kills processes or mutates
    worktrees/locks/claims).
  - `Invoke-PreToolUseHook.ps1` must not block quoted `sleep` strings, tracked
    scripts invoked via `pwsh -File`, in-worktree edits, or Antigravity
    artifact writes.
  - `Invoke-SubagentStopHook.ps1` must still allow `stop_hook_active` repeats
    and legitimate Git-deleted paths in `Changed files:`.
  - `.agents/skills/health/SKILL.md` must pass `Validate-Skill.ps1`,
    `markdown-links`, `line-length`, and `/progressive-disclosure-review`.

## Acceptance criteria

1. `Write-SessionWorkflowContext.ps1 -CompactReminder` (plain and with
   `-InjectStepsJson`) exits `0` and prints a concise post-compaction
   re-grounding checklist; `.claude/settings.json` wires it under
   `SessionStart` with `matcher: "compact"`.
2. Running `.agents/skills/health/scripts/Get-SessionHealth.ps1` in a worktree
   exits `0`, writes nothing to disk, and reports worktrees, lingering
   processes, `WorktreeCli` lock/claim status, `Temp/` age summary, and open
   review-round state.
3. `Invoke-PreToolUseHook.ps1` blocks `sleep`, `Start-Sleep`, `while`/`for`
   polling loops containing them, and `[Threading.Thread]::Sleep` on both
   Claude Code and Antigravity CLI payloads, while allowing quoted strings and
   `pwsh -File` invocations.
4. `Invoke-PreToolUseHook.ps1` blocks subagent file writes outside the session
   worktree root on Claude Code (`Write|Edit|MultiEdit|NotebookEdit`) and
   Antigravity CLI (`write_file|edit_file`), while allowing in-worktree paths
   and Antigravity's `~/.gemini/antigravity-cli/brain/` artifact directory.
5. `Invoke-SubagentStopHook.ps1` blocks handoffs citing non-existent
   `Changed files:` (not deleted in Git) or `Evidence:` paths, and passes valid
   existing paths, Git-deleted paths, overflow count summaries, and
   `stop_hook_active` repeats.
6. `Invoke-StaticChecks.ps1` emits `schemaVersion: broken-engine-static-checks/v14`
   with a report-only `removed-risk-signals` row that detects removed C++
   assertions, synchronization primitives, and trust-boundary checks while
   ignoring comment/string-literal mentions.
7. `.agents/references/workflow-trust-map.md` exists, is linked from
   `.agents/references/change-workflow.md`, and accurately documents
   code-enforced vs. prompt-enforced rules and per-host coverage.

## Verification

- Run static checks against the session diff:
  `pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-StaticChecks.ps1 -RepositoryRoot '<worktree root>' -Baseline <baseline SHA> -IncludeUntracked`
  (must pass `validate-skill`, `markdown-links`, `file-hygiene`, `line-length`,
  `model-names`, `session-context`, and emit `broken-engine-static-checks/v14`).
- Run hook regression tests:
  `pwsh -NoProfile -NonInteractive -File .agents/scripts/Test-Hooks.ps1`
  (must exit `0` with all cases passing).
- Run static-check regression tests:
  `pwsh -NoProfile -NonInteractive -File .agents/scripts/Test-InvokeStaticChecks.ps1`
  (must exit `0` with `PASS: Test-InvokeStaticChecks.ps1`).
- Run `/health` helper directly on the current worktree and verify zero
  working-tree mutations via `git status --porcelain`:
  `pwsh -NoProfile -NonInteractive -File .agents/skills/health/scripts/Get-SessionHealth.ps1`
