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

Every delegation brief (in the prompt for native dispatches) supplies these
four required core fields:

```text
Role: <delegation role>
Objective: <one sentence>
Scope: <files, regions, artifacts; cited sources per below>
Governing paths: <non-AGENTS.md binding paths, or none>
```

Include any of these seven optional fields only when applicable or required by
the skill's `## Inputs` (add only skill-required extra fields):

```text
Skill: <skill>
Required sections: <skill-specific/opt-in sections>
Exclusions: <off-limits scope and bans>
Fixed decisions: <user/manager decisions>
Baseline: <SHA, worktree/branch from Get-AgentWorktreeSessionContext>
Acceptance: <uncited checks/observations>
Return: <shared handoff + skill extensions, or skill ## Handoff form>
```

Omitted optional fields default to `none`, except omitted `Required sections:`
returns every section the named skill's `## Handoff` declares (explicit values
narrow returned sections or enable opt-in ones, keeping the full shared handoff
when [`subagent-handoff.md`](subagent-handoff.md) `## Handoffs` requires it)
and omitted `Return:` defaults to the role definition and named skill's
`## Handoff` (or `subagent-handoff.md` `## Handoffs` when no skill overrides
it). In implementation/fix briefs, `Objective`, `Scope`, and `Fixed decisions`
state required behavior and leave code (conditions, guards, helper bodies) to
the worker; a code shape enters `Fixed decisions` only when user-chosen under
[`authority-order.md`](authority-order.md).

Each limit main adds when composing a brief, in any field (off-limits scope, a
ban, a required end state), names what set it: the user, the approved plan or
card, another worker's files, or a repository rule requiring or expressly
permitting it. Omit any other limit, leaving reads, edits, waits, retries,
scratch paths, and leftover state to the cited skill, script, or card check.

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

In every brief, cite each readable source — review outputs (`Temp/`, Codex
`<out>`), diagnostic/measurement/harness files, file-backed handoffs, committed
`Head`, and plan snapshots/cards — once in the skill's named field (else
`Scope`) by worktree-relative path + selector (line, finding ID, `##` heading)
or SHA. In every field, keep framing (IDs/locators, dispositions, scope,
trigger, short notes, required fields) concise; never repeat or paraphrase
values cited sources hold (hashes, spans, diagnostics, problems, remedies) or
paste blocks from them, docs, skills, Plans, transcripts, unrelated handoffs,
or raw XML/logs (deleted Plan: approved text or Git-history path). Pass each
saved review finding only as one
`<review output path> — <finding ID> — <disposition> — <added decision, or none>`
row, each path and finding ID pair counting as one citation (added decision: a
manager/user decision not in that output); non-finding review outputs keep
their skill-required path + selector. Pass compact inline evidence only when no
readable file holds it. Exception: pass each `/verify-external-claims` claim
(even if a cited file holds it) only as one inline
`<claim ID> — <exact proposition> — <verdict> — <main's disposition>` row (plus
its `Sources` row when `/create-follow-up-plans` relies on it).

Authorization source: the approved plan's `## In scope` and `## Out of scope`
sections, or the explicit user-instruction list for unplanned work, plus the
execution card when one exists, and scope recorded as approved under
[`risk-tiers.md`](risk-tiers.md) or the Change Workflow Leftovers rule. Supply
it at Tier 2+ for `/repo-code-review`, `/glsl-review`, and `/coherence-review`,
or at any tier when a skill's `## Inputs` requires it for the dispatched case;
omit it otherwise.

### Continuation capsule

After a pause (confirmation, external verdicts, interview answers, accepted
finding, recovery), add `Continuation capsule:` to the fresh same-role brief
with only what the step consumes per `## Task brief` above:

- objective and scope;
- prior artifacts (commits, paths, affected snapshot `##` sections, receipts,
  tokens, non-finding review outputs) and saved review findings;
- unblocking user answers and unresolved issues;
- next action and skill.

Never the prior worker's transcript or reasoning.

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
owns, and `Repair-SessionForkPoint.ps1`'s `baseline` (including `-Advance`
before a review round). Every other machine-derivable identity value in a brief
remains copied from `Get-AgentWorktreeSessionContext` output, never retyped from
memory or scrollback. From the session worktree root:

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
and `Scope` directly per `## Inputs`. Public subagent `SKILL.md` files (paired
with `references/worker.md`, per
[`skill-skeleton.md`](skill-skeleton.md#section-placement)) and small
main-readable `.agents/` references may each be read whole once per checkpoint
span; reuse the file already in context when another step or subsection is
needed, honor any dispatch recipe's no-read rules, and cite `## Handoff` in
`Return:` rather than pasting it.
`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
owns the whole-read allowlist, canonical peer identity, and cap
(`$script:MainOwnedReferenceDocs`, `Get-MainWorkflowRefKey`,
`$script:WorkflowRefMaxChars`). Pass `references/worker.md` and worker-only
references by path in `Governing paths:` instead of opening them in main;
other main-permitted files
([`change-workflow.md`](change-workflow.md#resolving-ambiguity)
`### Resolving Ambiguity`) stay section-bounded per `AGENTS.md`
`## Directives` Bounded reading. Each skill's `## Inputs` owns command form
and producer (e.g., `.agents/skills/adversarial-review/SKILL.md` `## Inputs`).

## Handoffs

The handoff form a worker returns and the field-authoring rules are owned by
[`subagent-handoff.md`](subagent-handoff.md), `## Handoffs`.

What main does with each field:

| Field | What main does with it |
| --- | --- |
| `Status` | Routes the work: PASS advances; NEEDS_ACTION decides each finding, routing a review round's accepted findings as its `-CloseRound` output names and sending accepted plan findings back into the plan; BLOCKED resolves or asks the user. |
| `Findings` | Decided one at a time; rejections follow [change-workflow.md `### Delegation roles`](change-workflow.md#delegation-roles). Disputed or unquoted repository source checks are settled per [change-workflow.md `### Resolving Ambiguity`](change-workflow.md#resolving-ambiguity). |
| `Changed files` | Marks a file-changing dispatch, which [the Review and resolve correctness step in change-workflow.md](change-workflow.md#step-6--review-and-resolve-correctness) routes. |
| `Decisive checks` | Feed the acceptance table. |
| `Build required` | Goes to a `builder`. |
| `Evidence` | Cite to later workers per `## Task brief`; to act on moved rows (dispatching or presenting), extract via `locator` per [`change-workflow.md`](change-workflow.md#resolving-ambiguity) `### Resolving Ambiguity`. |
| `Residuals` | Go into the message that reports the task, or to `/create-follow-up-plans`. A contradiction main must decide before work continues, and that a code read settles, is settled per [change-workflow.md `### Resolving Ambiguity`](change-workflow.md#resolving-ambiguity). |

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
Codex bridge run instead follows [`codex-bridge.md`](codex-bridge.md)
`## Steps`.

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
   (`### Continuation capsule` above) is built from the partial evidence
   available, so completed exploration is not repeated.

On Antigravity CLI, if a role-pinned subagent fails with HTTP 429
(`RESOURCE_EXHAUSTED`), dispatch the replacement with `TypeName="self"` and
carry the role's body from `.agents/agents/<role>.md` in the brief.
