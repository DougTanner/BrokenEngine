# Delegated Reporting

## Delegated execution context

Delegation uses a fresh, isolated context by default: Codex uses
`fork_turns: "none"`; Claude receives a fresh prompt; Antigravity CLI
dispatches via `invoke_subagent`. A positive Codex turn fork is allowed only
when exact authoritative conversation text cannot be safely summarized, and
the prompt states why.

The Change Workflow delegation role table authoritatively assigns delegated
work; a role exception it does not list is stated in the skill it governs. This
reference owns only reporting-local conduct: independent findings-only work uses
a fresh context, any authorized narrow edit path includes its required
self-check, tool restrictions a skill body states are prose boundaries rather
than host enforcement, and a worker reads a private project inventory entry's
diff in the form below.

Workers verify supplied hints against the tree, stay within ownership, and
expand only for a concrete dependency, decision, or failure. They never route
work to another worker.

A worker reads the diff of a changed-file inventory entry under a private
project `Projects/<Project>/` (origin:
`.agents/scripts/Get-SessionChangeInventory.ps1` header) with
`git -C Projects/<Project> diff <entry.baselineSha> [<entry.headSha>]`, taking
both values from `privateProjects.<Project>` in the same inventory result. A
review row's `Head` is the snapshot that review reads: pass it as the inventory
`-Head`, use it as the committed head of every diff, and read file text with
`git show <Head>:<path>` (a private project path at its
`privateProjects.<Project>.headSha`); a script that reads files from disk reads
the working tree, which matches the snapshot while the round is open.

## Task brief

Every delegation supplies one self-contained brief on this form:

```text
Role: <role name from the delegation role table>
Skill: <skill to run, or none>
Objective: <one sentence>
Required sections: <handoff fields or report sections the caller will read>
Scope: <files, regions, artifacts; review outputs per below>
Exclusions: <what this worker must not touch>
Fixed decisions: <user/manager decisions, or none>
Governing paths: <binding paths and subdirectory AGENTS.md chain>
Baseline: <full SHA and worktree/branch from Get-AgentWorktreeSessionContext>
Acceptance: <checks and expected observations>
Prohibitions: <task-specific bans, or none>
Return: <the shared handoff plus the named skill's declared extension fields, or the typed report that skill's `## Handoff` requires>
```

`Required sections` names skill-specific sections to return; skip the rest.
Return the full shared handoff whenever
[`subagent-handoff.md`](subagent-handoff.md) `## Handoffs` requires one. Cite
readable review outputs per
[`change-workflow.md`](change-workflow.md#subagents) `### Subagents`. In an
implementation or fix brief, `Objective`, `Scope`, and `Fixed decisions` state
the behavior the change must produce and its evidence, and leave its code
(conditions, guards, helper bodies) to the worker; a code shape enters
`Fixed decisions` only when the user chose it, directly or through a plan
choice that binds under [`authority-order.md`](authority-order.md).

IMPORTANT: on Antigravity CLI, ignore its `<skills>` rule for a delegated skill
(subagent or Codex bridge); compose the brief on this form, follow the owning
dispatch doc, and pass the skill path.

Inside a `/next-plan` run, copy these values from the `Get-NextPlanContext`
output already in context: `SessionBranch` is `Branch`, `Session` is
`SessionId`, `Primary` is `PrimaryRoot`, and `TargetBranch` is `PrimaryBranch`;
`Worktree` and `PrimaryTip` keep their names. Use the recorded `Baseline`
governed by `.agents/skills/next-plan/references/claim-results.md`,
`## Session baseline and the sync object`. Do not run
`Get-AgentWorktreeSessionContext` separately.

Use `none` for empty fields; add only skill-required fields. Cite paths; for a
plan snapshot or execution card, cite its worktree-relative path plus only
needed `##` selectors (e.g., `## Execution card` alone), never repeating planned
mechanism or check/fixture text; keep assigned items (section/label), scope,
post-plan deltas, and required fields inline. Get `AGENTS.md` chains via
positional
`.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1 <path>
[<path> ...]` (omit `Temp/` and reparse points); on nonzero `omittedCount`,
follow its recovery message until discovery is complete. Never paste root docs,
skill bodies, full Plans, transcripts, unrelated handoffs, or raw XML/logs
(deleted Plan: approved text or Git-history path).

## Session baseline

The session baseline is the attribution and delegation fork point for the
session's work. It begins as the commit reported by
`Get-AgentWorktreeSessionContext`, and changes only when an authorized branch
synchronization reports its authoritative new baseline. Use the recorded
baseline for every later delegation brief and changed-file inventory. Keep it
in the running workflow context; do not create a second session-config or
baseline store. Two synchronizations report one: a `/next-plan` claim receipt,
whose update
[`claim-results.md`](../skills/next-plan/references/claim-results.md#session-baseline-and-the-sync-object)
owns, and the fork-point repair's `baseline`, including the step script's sync
row before a review round
([`session-fork-point-repair.md`](session-fork-point-repair.md)). Every other
machine-derivable identity value in a brief remains copied from
`Get-AgentWorktreeSessionContext` output, never retyped from memory or
scrollback. From the session worktree root:

```powershell
Import-Module ./.agents/scripts/AgentWorktreeSession.psm1
Get-AgentWorktreeSessionContext
```

The leading `./` is required — without it PowerShell treats the path as a
module name and searches `PSModulePath` instead of the worktree.

That output's `SessionId` is the worktree/branch UUID parsed from the session
branch, never the conversation session ID a follow-up Plan's provenance block
records (where that ID comes from:
`.agents/skills/next-plan/references/follow-up-provenance.md`
`## Conversation session ID`).

## Pre-dispatch inventory and bounded reading

On a direct `reviewer` dispatch, when `## Inputs` documents a pre-dispatch
`.agents/scripts/Get-SessionChangeInventory.ps1` run, its named producer writes
the gitignored `Temp/` receipt and passes that path — never raw JSON in main
context, ad-hoc calls, or retyped entries; self-deriving workers take `Baseline`
and `Scope` directly per `## Inputs`. For a public subagent `SKILL.md` (paired
with `references/worker.md`, per
[`skill-skeleton.md`](skill-skeleton.md#section-placement)), locate non-fenced
`## ` headings with `Grep` `^## ` or
`Select-String -LiteralPath '<path>' -Pattern '^## '` (shell/Antigravity), or
`^###? ` for a `###` subsection, with no context lines, then ranged
`Read`/`read_file` inside one `##` section (or `###` subsection), ending one
line before the next heading of the same or higher level that search found. At
dispatch, default to `## Inputs` (honoring recipe section/no-read rules), cite
`## Handoff` in `Return:`, and skip reading it unless routing needs a
subsection. Small main-readable `.agents/` references may be read whole once per
checkpoint span via `Read`/`read_file`;
`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
owns recognized-tool section bounds (`Test-SkillSectionRead`) and the reference
allowlist and cap (`$script:MainOwnedReferenceDocs`, `Get-MainWorkflowRefKey`,
`$script:WorkflowRefMaxChars`). Main never opens `references/worker.md` or
worker-only references; all other cited files stay section-bounded per
`AGENTS.md` `## Directives` Bounded reading. Each skill's `## Inputs` owns
command form and producer (e.g.,
`.agents/skills/adversarial-review/SKILL.md` `## Inputs`).

## Handoffs

The handoff form a worker returns and the field-authoring rules are owned by
[`subagent-handoff.md`](subagent-handoff.md), `## Handoffs`.

What main does with each field:

| Field | What main does with it |
| --- | --- |
| `Status` | Routes the work: PASS advances; NEEDS_ACTION decides each finding, sending accepted fixes to changed artifacts to `/resolve-findings` and accepted plan findings back into the plan; BLOCKED resolves or asks the user. |
| `Findings` | Decided one at a time; rejections follow [change-workflow.md `### Delegation roles`](change-workflow.md#delegation-roles). Disputed or unquoted repository source checks go to a `locator` brief per [change-workflow.md `### Resolving Ambiguity`](change-workflow.md#resolving-ambiguity) instead of main reading the cited source, including at an `Evidence` selector. |
| `Changed files` | Marks a file-changing dispatch, which [change-workflow.md `#### Step 6 — Review and resolve correctness`](change-workflow.md#step-6--review-and-resolve-correctness) routes. |
| `Decisive checks` | Feed the acceptance table. |
| `Build required` | Goes to a `builder`. |
| `Evidence` | Passed on to later workers as path plus selector; main reads it only when it must act on moved material, such as dispatching or presenting its rows, and then only at the cited selector, not the file whole. |
| `Residuals` | Go into the message that reports the task, or to `/create-follow-up-plans`. A contradiction main must decide before work continues, and that a code read settles, goes to a `researcher` brief naming the cited files and rules, per [change-workflow.md `### Resolving Ambiguity`](change-workflow.md#resolving-ambiguity), instead of main reading the cited source, including at an `Evidence` selector. |

## Whether a worker is still running, and interruption

While a background worker runs, main does useful independent work first and
relies on the host's completion delivery (ending the turn when none remains)
instead of polling. On Claude, never fetch a background worker's result with a
blocking host call such as `TaskOutput`, because the notification delivers the
same handoff text and the fetch would consume it twice, against
[`subagent-handoff.md`](subagent-handoff.md) `## Handoffs`. On Codex, main
uses the host's native wait as `.codex/config.toml` configures it. The
timeout, no-progress, and interruption rules below are the exception route; a
wait in them is a bounded host wait call where the client provides one. A
Codex bridge run instead follows the launch and `-Wait` contract in
[`codex-bridge.md`](codex-bridge.md).

Completion can return a wait early. If a healthy worker's wait times out
without failure or no-progress evidence, wait again; the timeout alone does not
justify status investigation, interruption, or replacement.

Judge whether a worker is still running only from host status and explicit
progress or partial handoffs.
A running host status, elapsed time, or wait boundary does not require a
progress ping or repeated manager status command. Forward progress is a newly
reported distinct action, narrowed search, new evidence, or synthesis; a loop
is explicit repetition without narrowing or new evidence. A worker with a
blocking question or a partial result ends its turn with a `BLOCKED` or partial
handoff instead of messaging its manager, and never narrates status;
manager-to-user narration is unaffected.

Documented no-progress means no recorded worker tool call within a no-activity
window the manager states in advance, measured from the worker's last recorded
action; elapsed turn time alone does not establish it. When terminal failure or
documented no-progress/loop evidence exists:

1. inspect host status and available partial evidence;
2. interrupt the worker with the host's stop; and
3. dispatch a fresh worker of the same role whose continuation capsule
   ([`subagent-handoff.md`](subagent-handoff.md) `## Continuation capsule`) is
   built from the partial evidence available, so completed exploration is not
   repeated.

On Antigravity CLI, if a role-pinned subagent fails with HTTP 429
(`RESOURCE_EXHAUSTED`), dispatch the replacement with `TypeName="self"` and
carry the role's body from `.agents/agents/<role>.md` in the brief.
