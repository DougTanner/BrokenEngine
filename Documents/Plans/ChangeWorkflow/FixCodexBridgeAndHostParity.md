<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-30T21:14:14.693Z","dependsOn":[]} -->
# Fix the Codex bridge contract and host-parity gaps

## Context

A user-requested audit of the Change Workflow at
e1c6ef90f35ea2669c26678816ea900874fca237 found these pre-existing gaps in the
Codex bridge and in parity across the three session hosts (Claude Code, Codex,
Antigravity CLI). Each was confirmed from source at that commit; line numbers
are at that commit. They share this Plan because the user directed that the
audit's issues be combined into shared Plan files; this grouping is the
author's.

1. A bridge run never receives the reviewer role body (audit H1).
   `.agents/references/codex-bridge.md:9-10` says "since `codex exec` loads no
   role definition, the brief's `Role` line carries it". The `Role` line holds
   only the role name: `Invoke-CodexAttempt` in
   `.agents/scripts/Invoke-Codex.ps1:250-265` pipes only the caller's prompt
   file to `codex -a never exec --sandbox read-only ... --disable hooks
   --ephemeral`, and the launch copies that prompt unchanged (lines 487-503).
   So the reviewer rule "A reviewer that finds an input its assigned skill's
   `## Inputs` requires ... missing from the brief returns `BLOCKED` naming it"
   (`.claude/agents/reviewer.md:11-13`, `.agents/agents/reviewer.md:11-13`)
   never reaches a bridge review, which is the default review path on Claude
   Code and Antigravity CLI.
2. The Codex `reviewer` role lacks that rule (audit H2).
   `.codex/agents/reviewer.toml:3` `developer_instructions` holds only the
   role line, the Codex no-dispatch sentence, and the handoff sentence. At the
   baseline every other role's three definitions agree: each `.claude/agents`
   and `.agents/agents` body, whitespace-collapsed, equals its
   `.codex/agents/<role>.toml` `developer_instructions` without the sentence
   "Never dispatch another agent; return delegated work to the caller.", and
   all eight `description` values match. No static check compares them:
   `.agents/scripts/Invoke-StaticChecks.ps1` routes these files only to
   `instruction-size` and `model-names` (header lines 11-16).
3. The bridge fallback runs reviews in an `implementer` (audit H3).
   `codex-bridge.md:126-130` falls back by "dispatching a native `implementer`
   with the same brief, its `Role` line changed to `implementer`", for every
   later routed brief of the session. `.agents/references/change-workflow.md:39`
   assigns every findings-only review to `reviewer`;
   `.agents/skills/plan-audit/SKILL.md:7,27` runs "inside one delegated
   `reviewer`" and reports a blocker when it is unavailable. The swap drops the
   reviewer body and gains nothing: on Claude Code both roles set the same
   model and effort, and on Antigravity both are `model: inherit`.
4. A model check failure halts while a run failure falls back (audit H4).
   `codex-bridge.md:51-53` halts on any non-zero `-CheckModels` exit, and lines
   131-132 exclude a step 1 error from the run-failure route. Per
   `Invoke-Codex.ps1` `.NOTES` (lines 53-59) the check exits 1 when the `codex`
   CLI is missing or the catalog call fails, and 2 when a preset slug is absent
   from the catalog or a newer `gpt-<version>-<family>` is listed. A spent
   quota, by contrast, falls back at once (lines 115-125). So a non-Codex
   session without a working Codex install, or after a model release, cannot
   run any routed review.
5. The relaunch rule retries exits that cannot succeed (audit M1).
   `codex-bridge.md:115-125` counts any non-zero launcher exit as a run failure
   and relaunches it up to 2 more times after 10 s and 60 s. `Invoke-Codex.ps1`
   `.NOTES` lines 41-43: 126 (inherited `OPENAI_API_KEY` refused), 127 (CLI not
   found), and 1 (unrouted `-Skill`/`-Mode` or script error) "None of these
   retry". A malformed result already retries once inside the run unless
   `-NoRetry` is passed (lines 33-39), so one review can take six Codex
   attempts; the `[-NoRetry]` option in the launch template (line 93) has no
   rule for when to pass it.
6. Bridge runs have no stall route (audit M2).
   `.agents/references/subagent-reporting.md:165-167` takes bridge runs out of
   the no-progress route at lines 183-193 and sends them to `codex-bridge.md`,
   whose step 4 (line 108) says "Duration alone is not a failure" and sets no
   bound. On Antigravity CLI, step 3 (lines 84-90) passes
   `-WaitBudgetSeconds 0`, which waits "without a deadline until the run
   exits" (`Invoke-Codex.ps1:19`; `Wait-Run`, lines 268-272), so a hung
   `codex exec` never returns. The run record already holds the worker's
   `processId` and `processStartTicks` (`Wait-Run`, lines 316-327).
7. No rule covers an Antigravity main session waiting on its workers (audit
   M3). `subagent-reporting.md:5-8` names only Codex `fork_turns: "none"` and
   Claude's fresh prompt, and lines 152-164 give waiting rules for Claude and
   Codex only, although `change-workflow.md:30-34,49` makes Antigravity CLI a
   full main-session host.
8. The Antigravity 429 fallback contradicts the role rule (audit M4).
   `Documents/Investigations/ChangeWorkflow/AntigravityWorkaroundCleanup.md`
   item 4 (lines 157-163) lists as a current workaround an "Operational
   fallback to `TypeName="self"`" when a role-pinned subagent hits HTTP 429
   and `Model="inherit"` fails; `WorkflowIncidents.md:64` records one use.
   `change-workflow.md:47-48` says "Delegate only by a `subagent_type` from the
   table above", and no file under `.agents/` states the fallback.
9. The Codex native-wait rule depends on undefined limits (audit M5).
   `subagent-reporting.md:159-162` allows a native wait only when its minimum
   duration "complies with all higher-priority blocking-wait limits"; no
   tracked file names such a limit, while `.codex/config.toml:4-8` sets the
   `multi_agent_v2` minimum, default, and maximum wait to one value.
10. `gaea2-*` invocation differs on Codex (audit M6). The four
    `.agents/skills/gaea2-{diagnose,load,modify,save}/SKILL.md` set
    `disable-model-invocation: true` (manual-only on Claude Code and
    Antigravity CLI per `client-compatibility.md:35-37,109-112`) but have no
    `agents/openai.yaml`, so Codex allows implicit invocation
    (`client-compatibility.md:86-90`). Every other skill setting
    `disable-model-invocation: true` has an `agents/openai.yaml` with
    `allow_implicit_invocation: false`.
11. The behavior map has no Antigravity column (audit L2).
    `.agents/skills/external-skill-creator/references/client-compatibility.md:22-27`
    maps owners for Claude Code and Codex only, though `## Antigravity CLI`
    (lines 107-116) owns that host's behavior.
12. Workaround audits point to tracker files that do not exist (audit L3).
    `Documents/Investigations/ChangeWorkflow/CodexCliWorkaroundAudit.md:15` and
    each item's "If still present" section (lines 85, 122, 170, 227, 298, 366,
    404) say to record the issue URL in `CodexCliWorkaroundCleanup.md`;
    `ClaudeCodeWorkaroundAudit.md:16` and lines 62, 99, 143, 185, 234, 283, 316
    name `ClaudeCodeWorkaroundCleanup.md`. Neither file exists.
13. The job-object tracker omits the `/sweep` site (audit L4).
    `AntigravityWorkaroundCleanup.md` item 1 (lines 34-88) lists the bridge,
    finalize, and harness sites, but not `.agents/skills/sweep/SKILL.md:89-93`,
    whose "Async-task hosts (Antigravity CLI; kills detached children)" launch
    branch exists for the same cause.

## Design

Recommendations below are the author's, each with its rationale; they bind
only once the user chooses them.

- Role body on bridge runs (items 1 and 3). Recommendation: the launch in
  `Invoke-Codex.ps1` writes the detached prompt copy as the
  `.codex/agents/reviewer.toml` `developer_instructions` value, a blank line,
  then the caller's prompt, and fails with exit 1 when that value cannot be
  read. Every route runs a review in the `reviewer` role (synopsis lines 3-4,
  `change-workflow.md:39`), so the launcher reads that one role file rather
  than parsing the brief's `Role` line. Rationale: the role reaches every
  run by construction, with no brief-authoring step to miss, and the
  in-run retry reuses the same copy. Rejected: requiring each brief to quote
  the reviewer body, which depends on every author doing so. Rewrite the
  `codex-bridge.md:9-10` clause to say the launcher supplies the reviewer
  role's instructions, and the `.NOTES` launch description to match.
- Fallback role (item 3). Fall back to a native `reviewer` with the brief's
  `Role` line unchanged, keeping the removal of step 2's verdict-line ending,
  and send later routed briefs this session to a native `reviewer`.
- Model check result (item 4). Recommendation: after a `-CheckModels` exit 1,
  tell the user once with the receipt's diagnostics and take the `## Rules`
  fallback for the session; after an exit 2, tell the user once with the
  receipt's blocked slugs and proceed to launch, since a preset slug the
  catalog lacks then fails its run and reaches the same fallback. Rationale:
  a review never halts on an environment fact the native reviewer does not
  depend on, and a newer model still reaches the user. Rewrite step 1's halt
  sentence and the `## Rules` sentence "Step 1 owns a step 1 block or error"
  to match.
- Relaunch (item 5). Recommendation: fall back at once on launcher exit 126,
  127, or 1, and pass `-NoRetry` on every relaunch, so one review takes at
  most four Codex attempts. Rationale: the launcher states those exits do not
  retry, and keeping `-NoRetry` in use is smaller than removing a parameter
  the receipt reports.
- Stall bound (item 6). Recommendation: `Wait-Run` treats a live run whose
  stderr record has not been written for longer than a new script constant as
  stalled: it stops the worker process (matched by `processStartTicks`) and
  its `codex` child, and returns a `failed` receipt whose `reason` names the
  stall, which `## Rules` already routes as a run failure. Rationale: the
  launcher decides it on every host, including the deadline-free Antigravity
  wait, with no new prose rule. First confirm from a healthy run's stderr
  record that `codex exec` writes to it during the run, and set the constant
  above the longest gap observed; if that record does not grow during a
  healthy run, stop and surface the signal choice for re-planning. Document
  the stall status in `.NOTES` and replace "Duration alone is not a failure"
  with a pointer to it.
- Antigravity waiting (item 7). Make the waiting paragraph at
  `subagent-reporting.md:152-167` host-neutral: every main session does
  independent work first and relies on the host's completion delivery, using
  a native wait only under the rule item 9 settles; the Claude `TaskOutput`
  prohibition stays a Claude clause. Add Antigravity CLI's dispatch to the
  isolation default at lines 5-8 only as far as the claiming session confirms
  `invoke_subagent` starts a fresh context.
- Antigravity 429 (item 8). Recommendation: before editing, reproduce a 429
  on a role-pinned `invoke_subagent` with `Model="inherit"` on the installed
  `agy`, and check upstream issue #1856. If it no longer reproduces, delete
  the `TypeName="self"` bullet from item 4's current workaround and its
  cleanup bullet. If it reproduces, state the exception, with the role body
  carried in the brief, in the terminal-failure route of
  `subagent-reporting.md`, citing it from `change-workflow.md:47-48` only if
  part 1 has room. Rationale: the incident shows the role cannot otherwise run
  on that host. Rejected for the reproducing case: deleting the tracker bullet
  and reporting a 429 as a blocker, which leaves the role unable to run there.
- Codex wait limit (item 9). Recommendation: confirm through
  `/verify-external-claims` whether the Codex host imposes any limit on a
  blocking tool wait below the value `.codex/config.toml`
  `[features.multi_agent_v2]` sets. If none does, replace the conditional
  sentence with a direct statement that a Codex main session uses the native
  wait as `.codex/config.toml` configures it; if one does, lower the
  configured values to comply and state that, naming the owning setting
  rather than its number. Rationale: either outcome leaves the sentence naming
  only a defined limit.
- `gaea2-*` (item 10). Recommendation: add the two-line `policy` companion
  `agents/openai.yaml` with `allow_implicit_invocation: false` to each of the
  four packages. Rationale: these skills rewrite Gaea project files, every
  other manual-only skill already has the companion, and Cross-Client Check
  items 3-4 (`client-compatibility.md:124-126`) ask each host to match the
  intent. Rejected: recording the difference as deliberate, for which no
  reason is on record.
- Behavior map (item 11). Add an Antigravity CLI owner column pointing at
  `## Antigravity CLI`.
- Tracker pointers (item 12). Recommendation: point each "record the issue
  URL" instruction at the item's own section in the same audit file.
  Rationale: each audit item already carries the workaround, check, and
  cleanup a separate tracker would repeat.
- `/sweep` site (item 13). Add the `sweep/SKILL.md` async-task launch branch
  to item 1's current workaround and cleanup bullets.
- Role parity check (item 2). Add `.agents/scripts/Invoke-StaticChecks.ps1`
  row `role-parity`, triggered when a file under `.claude/agents/`,
  `.agents/agents/`, or `.codex/agents/` changes. For every role name present
  in any of the three directories it fails when the role is missing from one,
  or when `name`, `description`, or the body differs; the body compares the
  whitespace-collapsed Markdown body after the frontmatter with the
  whitespace-collapsed `developer_instructions` value minus the no-dispatch
  sentence. Model, effort, tools, and every other setting are ignored. Then
  add the missing paragraph to `.codex/agents/reviewer.toml`
  `developer_instructions`, which the row then passes.

## Critical files

- `.agents/scripts/Invoke-Codex.ps1`
- `.agents/references/codex-bridge.md`
- `.agents/references/subagent-reporting.md`
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.codex/agents/reviewer.toml`
- `.agents/skills/gaea2-{diagnose,load,modify,save}/agents/openai.yaml` (new)
- `.agents/skills/external-skill-creator/references/client-compatibility.md`
- `Documents/Investigations/ChangeWorkflow/AntigravityWorkaroundCleanup.md`
- `Documents/Investigations/ChangeWorkflow/CodexCliWorkaroundAudit.md`
- `Documents/Investigations/ChangeWorkflow/ClaudeCodeWorkaroundAudit.md`
- Conditional (item 8 only): `.agents/references/change-workflow.md`

## In scope

- `Invoke-Codex.ps1`: the launch block's detached prompt copy, `Wait-Run`'s
  live-run branch and one new constant, and the `.NOTES` lines describing the
  launch, receipt reasons, and wait.
- `codex-bridge.md`: `## Purpose` lines 9-10, step 1's halt paragraph, the
  step 3 launch template only if `-NoRetry` wording changes, step 4's duration
  sentence, and `## Rules` bullets 1-2.
- `subagent-reporting.md`: `## Delegated execution context` lines 5-8 and
  `## Whether a worker is still running, and interruption` lines 152-167; when
  item 8's 429 reproduces, one clause in the terminal-failure route.
- `Invoke-StaticChecks.ps1`: the header row list, row selection, and the new
  `role-parity` row function.
- `.codex/agents/reviewer.toml`: `developer_instructions` only.
- The four new `agents/openai.yaml` companions.
- `client-compatibility.md`: `## Behavior Map` table only.
- `AntigravityWorkaroundCleanup.md` items 1 and 4;
  `CodexCliWorkaroundAudit.md` and `ClaudeCodeWorkaroundAudit.md`: the
  phase-2 bullet and each "If still present" paragraph.
- `change-workflow.md:47-48`, only when item 8's 429 reproduces and only
  within the part 1 budget.

## Out of scope

- Growing `change-workflow.md` part 1 (`### Subagents`, `### Delegation roles`,
  and `### User Interaction`) past the session-start part budget that
  `.agents/scripts/Write-SessionWorkflowContext.ps1` owns; part 1 sat a few
  dozen characters under it at the baseline. Any part 1 edit is measured with
  that script before landing.
- The session-start budget gate (the `session-context` row of
  `.agents/scripts/Invoke-StaticChecks.ps1`), the SubagentStop and PreToolUse
  hooks (`.agents/scripts/Invoke-SubagentStopHook.ps1` and
  `.agents/scripts/Invoke-PreToolUseHook.ps1`), and where the host-only notes
  live (root `AGENTS.md` `## Environment`,
  `.agents/references/subagent-handoff.md` `## Handoffs`, and
  `.agents/references/subagent-reporting.md` `## Task brief`).
- The canonical `pwsh -NoProfile -NonInteractive` form in bridge examples.
- Routing the bridge from the step script, restating the job-object cause
  once, the Codex PreToolUse hook, the BOM-strip split, the Claude output
  style, and the routed-skill example list.
- `Invoke-Sweep.ps1` and any other Codex launcher; `$routes` and `$presets`.
- Role bodies other than `.codex/agents/reviewer.toml`, and every model,
  effort, and tool setting.
- Creating `CodexCliWorkaroundCleanup.md` or `ClaudeCodeWorkaroundCleanup.md`.

## Risk tier

Tier 2. Trigger: scoped behavior, one subsystem's tool behavior (the Change
Workflow Codex launcher, bridge rules, static-checks runner, and role and skill
metadata); no determinism, wire, serialization, save, threading, or
trust-boundary surface.

## Acceptance criteria

- With a stub `codex` first on `PATH` (`codex-bridge.md` `## Rules` last
  bullet) that echoes its stdin to the out-file, a launch's out-file begins
  with the reviewer `developer_instructions` text followed by the prompt.
- With a stub `codex` that writes to stderr once and then sleeps past the
  stall constant, `-WaitBudgetSeconds 0` returns a `failed` receipt naming the
  stall, and neither the worker nor the stub process remains.
- The static-checks runner, with a changed file under `.codex/agents/`,
  reports `role-parity` `pass` after the reviewer edit; with a scratch edit
  removing that paragraph again it reports `fail` naming `reviewer` and the
  body; with no role file changed the row is `skipped`.
- `/external-skill-creator` validate mode passes for each `gaea2-*` package.
- `codex-bridge.md` names `reviewer` as the fallback role, falls back on a
  `-CheckModels` exit 1 and on launcher exits 126, 127, and 1, and passes
  `-NoRetry` on relaunches.
- `subagent-reporting.md` states a waiting rule that covers an Antigravity
  CLI main session, and its native-wait sentence names no undefined limit.
- `Write-SessionWorkflowContext.ps1 -Part 1` exits 0 at the finished tree.

## Notes

- Items 1 and 2 both change what a bridge review receives: after the launcher
  edit, the Codex reviewer's `developer_instructions` are what a bridge run
  reads, so the parity row also keeps bridge runs aligned with the native
  reviewers.
