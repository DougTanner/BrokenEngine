<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-30T21:10:13.308Z","dependsOn":[]} -->
# Fix Landing and Plan Lifecycle Contracts

## Context

A user-requested audit of the Change Workflow, run against the unchanged tree
at `e1c6ef90f`, found contradictions, gaps, and stale text in the landing flow
(`/finalize-changes`) and the executable-Plan lifecycle (`/next-plan`,
`/save-plan`, the run checkpoint). Every item below was re-confirmed from
current source when this Plan was written; line numbers are at that revision.
They share this Plan because the user directed that the audit's issues be
combined into shared Plan files; this grouping is the author's.

1. **Confirmation contract stated four ways.**
   `.agents/references/change-workflow.md:468` (Step 9) says "Exactly one
   explicit user confirmation authorizes changing primary";
   `.agents/skills/finalize-changes/references/worker.md:17-19` and the
   `primary.disjoint-needs-review` row of
   `.agents/skills/finalize-changes/references/scripts.md:129` restate it, and
   the scripts.md row claims that rule "owns primary-movement policy", which it
   does not. `.agents/skills/finalize-changes/SKILL.md:150-151` instead says
   only standing confirmation or standalone user-authorized Plan rejection
   authorizes primary change, and its standing-confirmation triggers
   (`SKILL.md:180-183`) include `/save-plan` pre-approval, under which no
   explicit confirmation is asked.
2. **Recovery entry step stated two ways.** `finalize-changes/SKILL.md:196-202`
   says a `review-round` landing refusal "returns at the acceptance-table step
   (`references/worker.md` step 3)"; `worker.md:38-40` and `worker.md:297-306`
   (`## Recovery`) enter a fresh preparation worker at step 4. Starting at
   step 3 skips the step-4 movement check and the rebase that put the rebased
   bytes on the session branch.
3. **Claim-exit dependency edits owe an unplanned review round.**
   `.agents/skills/next-plan/references/claim-results.md:170-174` says the
   claim exit (`Complete-NextPlan.ps1`) removes direct-child dependency edges
   and deletes the selected Plan, and that this "is not reviewed before the
   landing gate". `Test-ReviewExemptEntry`
   (`.agents/scripts/SessionChangeInventory.psm1:287-292`) exempts only a
   deleted (`D`) `plan`-class entry and two modified logs; `plan` is in
   `$script:CoherenceReviewClasses` (line 30), and line 376 makes any
   non-exempt entry owe coherence review. So each `M` child Plan whose metadata
   line lost an edge owes a round that no step schedules;
   `change-workflow.md:453-456` lists the after-Step-6 writers that route
   through the next round and omits the claim exit. That this produces
   `inventory.review-round-missing` or `-unfinished`
   (`SessionChangeInventory.psm1:1147-1152`) at the landing table follows from
   reading the code; no script run has shown it yet.
4. **Sync worker pointed at a private reference.** The step script's sync row
   (`.agents/scripts/Get-ChangeWorkflowSteps.ps1:393-396`) sends its
   `implementer` to `finalize-changes/references/scripts.md`
   `### Session fork-point repair` (lines 418-468), which in turn applies the
   `Reconciliation conflict` bullet of `finalize-changes/references/worker.md`
   (lines 309-323); `finalize-changes/SKILL.md:243-245` marks `worker.md`
   private to the session executing that skill. `Repair-SessionForkPoint.ps1:8`
   and `.agents/references/subagent-reporting.md:91-94` also cite the scripts.md
   section.
5. **Stale approval-preparation header.**
   `.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1:3`
   says "Invoked once per landing" and lines 25-27 say a primary advance "does
   not rerun this script"; overlap recovery (`scripts.md:168-181`,
   `worker.md:331-372`) rebases and re-invokes it.
6. **"Two exceptions" to the clean-worktree rule.**
   `.agents/skills/next-plan/references/claim-exceptions.md:65-69` names a
   retained-work resume and the exact `-Plan` dirty-gate exemption as "the two
   exceptions"; `claim-results.md:22-26` (held-claim `reused` skips the dirty
   gate) and `claim-results.md:40-44` (the off-tip held-claim run) add more.
7. **Follow-up footer missing under standing confirmation.** The footer rule
   (`change-workflow.md:109-121`) attaches `Follow-up Plans created:` only to
   the message that asks the landing confirmation question, and the Leftovers
   do-now route (`change-workflow.md:441-447`) depends on the user seeing it
   "before the landing confirmation". Under standing confirmation no question
   is asked (`finalize-changes/SKILL.md:188-190`), the summary itself is
   skipped on some recoveries (`SKILL.md:107-110`), and a `/save-plan` landing
   never asks.
8. **Checkpoint follow-up lines with no location or reader.**
   `.agents/skills/next-plan/references/run-checkpoint.md:44-62` defines a
   `Handoff line recorded` column (`Friction follow-ups:` and
   `Context-efficiency follow-ups:` lines) as "main's own record", and
   `.agents/skills/next-plan/SKILL.md:179-180` makes step 9 done when both are
   recorded. A repository search finds those strings nowhere else: no brief,
   table, handoff field, or log reads them, and nothing says where they go.
9. **`SESSION COMPLETE` needs a claim release that may not happen.**
   `finalize-changes/SKILL.md:96-100` requires "the claim was released".
   Landing deletes the claim best-effort (`scripts.md:391-393`) and reports a
   failed delete as a non-blocking residual
   (`Invoke-FinalizeLanding.ps1:735,752`); an ordinary or `/save-plan` landing
   holds no claim. `.agents/skills/reset-worktree/SKILL.md:23-27` expects the
   reset right after the `SESSION COMPLETE` line.
10. **`/save-plan` landing has no dispatch step.**
    `.agents/skills/save-plan/SKILL.md` steps end at saving (lines 95-114), and
    `### Landing pre-approval` (lines 122-127) only activates standing
    confirmation. No document says main runs the static checks and dispatches
    `/finalize-changes` with `Save-plan paths`, though
    `finalize-changes/references/landing-acceptance-table.md:79-81` requires an
    `Invoke-StaticChecks.ps1` `PASS` on every diff.
11. **"Final preparation" names two things.** `next-plan/SKILL.md:120-121` means
    the last `/prepare-change` `planner` handoff;
    `finalize-changes/SKILL.md:162-163`, `worker.md:49`, and
    `scripts.md:65-66,391-392` mean the claim exit's WorktreeCli terminal-state
    preparation; `finalize-changes/SKILL.md:38` and `next-plan/SKILL.md:285`
    ("Deferral (after final preparation)") are ambiguous between them.
    `Defer-NextPlan.ps1` needs an ordinary live claim
    (`claim-exceptions.md:11-14`), which is gone after the claim exit.
12. **AgentTools landing path lacks an owner and an argument.**
    `finalize-changes/references/agenttools.md:25-27` runs
    `Wait-AgentToolsQuiescence.ps1` "with the durable session owner", a term
    defined nowhere; the canonical lines (`scripts.md:60-61`) carry no
    `-CooperatingSessionOwner`, and `scripts.md:77-79` adds it only "where the
    rules below call for" it, which none do. `Invoke-AgentToolsPromotion.ps1:7-9`
    expects the landing to pass its own session owner.
    `agenttools.md:33-38` requires a post-landing Release rebuild and
    promotion, but the landing worker's steps 9-15 have no such step and its
    `## Rules` (`worker.md:276`) forbid delegating the `/compile` `builder`
    work.
13. **Wrong reset-order citation.** `next-plan/SKILL.md:258-262` cites "that
    skill's `## When to use`" for the `/reset-worktree?` order, where "that
    skill" reads as `/finalize-changes`, whose `## When to use`
    (`SKILL.md:18-23`) says nothing about it; the order is in
    `reset-worktree/SKILL.md:21-27`.
14. **Checkpoint span step after the lens that needs it.**
    `.agents/skills/next-plan-checkpoint-review/references/worker.md` step 2
    (lines 32-38) reports friction "in the transcript span", but step 6
    (lines 56-68) is where the worker first takes the span and exclusions,
    "before applying any lens".
15. **Every sync or carry leaves a stash.** `Repair-AgentWorktreeForkPoint`
    (`.agents/scripts/AgentWorktreeSession.psm1:268-332`) stashes dirty local
    work under a unique tag, and after a verified restore keeps it ("No
    recovery stash is automatically dropped", lines 293, 301);
    `Resume-AgentWorktreeForkPoint` (line 347) does the same.
    `scripts.md:453-458` documents the stash as never dropped. The review-round
    sync and the claim-refresh carry (`claim-results.md:44-48`) both use it, so
    each leaves an entry in the stash stack every worktree shares.
16. **Copied code-owned caps.** `.agents/references/new-plan-file.md:67-69`
    lists "64 `dependsOn` entries, 16 diagnostics or notices, a 256-character
    message"; `.agents/scripts/New-PlanFile.ps1:17-19` owns them as
    `$script:MaximumDependsOn`, `$script:MaximumDiagnostics`, and
    `$script:MaximumMessageLength`, against the root `AGENTS.md`
    progressive-disclosure rule.

All are pre-existing at `e1c6ef90f`; none was caused by a session change.

## Design

The author's recommendations follow, one per item; each is the smallest fix
the confirmed evidence supports. The executing session may choose otherwise
where it states why.

1. Reduce `change-workflow.md:468-470` to a pointer: the `/finalize-changes`
   `### Landing confirmation` contract authorizes changing primary. Replace the
   restatements at `finalize-changes/references/worker.md:17-19` and the
   `scripts.md:129` row with that pointer, dropping the "owns primary-movement
   policy" claim. Recommended because it states the contract once at its owner.
2. Make `finalize-changes/SKILL.md:196-202` say recovery enters at step 4
   (`references/worker.md` `## Recovery`), and drop its own mechanics clause.
3. Extend `Test-ReviewExemptEntry` to exempt an `M` `plan`-class entry whose
   only change is removing entries from the byte-zero metadata line's
   `dependsOn` array (the rest of the file, `createdUtc`, and any `agentCli`
   unchanged), comparing the entry's `Baseline` and `Current` blobs, and
   update the exemption description at
   `finalize-changes/references/landing-acceptance-table.md:75-77` if its
   wording no longer covers the case. Recommended over naming the claim exit in
   `change-workflow.md:453-456`, because that alternative still spends a
   coherence round on one machine-written metadata line at every completion or
   rejection with dependents, and cannot help a standalone rejection that runs
   no round. Settle the trigger first with the scenario case in the acceptance
   criteria, which also proves the fix.
4. Move `### Session fork-point repair` and the hunk-resolution,
   binary-conflict, and abort rules of the `Reconciliation conflict` bullet into
   one shared reference under `.agents/references/` (a recommended name is
   `session-fork-point-repair.md`). Leave a pointer in `scripts.md` and have the
   `worker.md` bullet cite the moved rules for its own conflicts. Retarget
   every citation of the old section: `Get-ChangeWorkflowSteps.ps1:395` (that
   citation string only), `Repair-SessionForkPoint.ps1:8`, and
   `subagent-reporting.md:93-94`.
5. Rewrite `Invoke-FinalizeApprovalPreparation.ps1` header lines 3 and 25-27:
   overlap recovery re-invokes the script after its rebase, and an advance
   without overlap is replayed by landing.
6. Replace the `claim-exceptions.md:65-69` sentence with a pointer to
   `claim-results.md` `## Session baseline and the sync object`, which owns the
   dirty-worktree gate and its exceptions.
7. Attach the footer (`change-workflow.md:109-121`) to the message that
   presents the landing summary, or main's landing report when no summary is
   presented, and word the do-now route (`change-workflow.md:441-447`) to apply
   only while landing has not yet been dispatched.
8. Delete the `Handoff line recorded` column and its paragraph from
   `run-checkpoint.md`, and make `next-plan/SKILL.md` step 9 done when the
   `## Follow-up routing` outputs (WorkflowIncidents rows and Plans) exist.
   Keep any blocked-code routing the deleted rows carried in the routing rule.
9. Change the `SESSION COMPLETE` condition (`finalize-changes/SKILL.md:96-100`)
   to "no Plan claim remains held by this session, or none was held", and
   state that a best-effort claim-delete residual does not withhold the line.
10. Add a final `/save-plan` step: main runs the static-checks runner, then
    dispatches `/finalize-changes` with `Save-plan paths`.
11. Call the WorktreeCli terminal-state preparation "claim exit" (the term
    `next-plan/SKILL.md` step 10 and `claim-results.md` already use) at
    `finalize-changes/SKILL.md:162`, `worker.md:49`, and
    `scripts.md:65-66,391-392`; reword `finalize-changes/SKILL.md:38` to name
    whichever event it means; and make `next-plan/SKILL.md:285` say "after the
    final preparation handoff".
12. Name the owner value in `agenttools.md` and in both canonical lines in
    `scripts.md:60-61`: first read
    `.agents/scripts/WorktreeCliSessionExclusion.psm1` to confirm which
    session identity the exclusion ledger records as `owner` (it requires a
    canonical lowercase GUID, line 165), then cite the
    `Get-AgentWorktreeSessionContext` field that carries it. Give the
    post-landing Release rebuild and promotion an owner: the author recommends a
    main-owned row in `finalize-changes/SKILL.md` after a landed handoff (main
    dispatches a `/compile` `builder` for the candidates, then a fresh
    `implementer` runs `Invoke-AgentToolsPromotion.ps1`), because the landing
    worker may not delegate.
13. Write "(order: `/reset-worktree` `## When to use`)" at
    `next-plan/SKILL.md:261-262`.
14. Fold step 6 of the checkpoint-review `worker.md` into step 1, renumber, and
    update the step ranges in its opening paragraph and step 2's back-reference.
15. In `Repair-AgentWorktreeForkPoint` and `Resume-AgentWorktreeForkPoint`,
    drop the tagged stash once its restore is verified, re-finding its current
    stack position by its SHA (the stack is shared and may have moved); keep it
    on every failure path. Update the result messages, the moved fork-point
    reference's stash paragraph, and `claim-results.md:44-48` if its wording
    implies the stash survives.
16. Replace the caps at `new-plan-file.md:67-69` with a pointer to the
    `$script:Maximum*` values in `New-PlanFile.ps1`.

Exposure: Change Workflow scripts and instructions only. No determinism/CRC,
serialization, `.pack`, replay, wire, affinity, threading, shader, or build
exposure. Items 3 and 15 change script behavior covered by the static-checks
`review-round-scenarios` row (`.agents/scripts/ReviewRoundScenarios/`).

Change Workflow tier: **Tier 2**. Trigger: scoped tool behavior in one
subsystem, the Change Workflow scripts (the review-exemption rule in
`SessionChangeInventory.psm1` and stash retention in
`AgentWorktreeSession.psm1`); every other item is Tier-1 documentation.

## Critical files

- `.agents/references/change-workflow.md` (footer rule, Leftovers do-now
  bullet, Step 9)
- `.agents/references/new-plan-file.md`
- `.agents/references/subagent-reporting.md` (fork-point citation only)
- new shared fork-point repair reference under `.agents/references/`
- `.agents/skills/finalize-changes/SKILL.md`, `references/worker.md`,
  `references/scripts.md`, `references/agenttools.md`,
  `references/landing-acceptance-table.md`,
  `scripts/Invoke-FinalizeApprovalPreparation.ps1`
- `.agents/skills/next-plan/SKILL.md`, `references/claim-exceptions.md`,
  `references/claim-results.md`, `references/run-checkpoint.md`
- `.agents/skills/save-plan/SKILL.md`
- `.agents/skills/next-plan-checkpoint-review/references/worker.md`
- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/AgentWorktreeSession.psm1`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`,
  `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/scripts/ReviewRoundScenarios/` (new or extended cases)

## In scope

- Items 1-16 in `## Context`, through the regions `## Design` names.
- `Test-ReviewExemptEntry` and the metadata-line comparison it needs.
- `Repair-AgentWorktreeForkPoint` and `Resume-AgentWorktreeForkPoint` stash
  disposal and their result messages.
- In `Get-ChangeWorkflowSteps.ps1`, only the sync row's citation string
  (line 395); in `Repair-SessionForkPoint.ps1`, only its header citation.
- Scenario cases under `.agents/scripts/ReviewRoundScenarios/` for items 3
  and 15.

## Out of scope

- Growing `change-workflow.md` part 1 (which holds the footer rule item 7
  rewrites) past the session-start part budget that
  `.agents/scripts/Write-SessionWorkflowContext.ps1` owns; part 1 sat a few
  dozen characters under it at the baseline. Any part 1 edit is measured with
  that script before landing.
- A landing path for a session opened directly on the primary branch.
- Any other review-round rule in `Get-ChangeWorkflowSteps.ps1` or the
  review-round planning in `SessionChangeInventory.psm1`, the session-start
  context budget and hooks, and splitting dense paragraphs other than the
  sentences this Plan rewrites.
- Splitting the finalizer's script reference by dispatch, removing the
  standalone-rejection authorization special case, unifying the primary-sync
  mechanisms, and redefining executable Plans to include Coretide Plans.
- `.agents/skills/next-plan-review/references/concerns.md`, whose "final
  preparation" wording this Plan does not change.
- Any change to WorktreeCli, `Complete-NextPlan.ps1`, or the landing scripts'
  behavior beyond the header text in item 5.

## Acceptance criteria

- A `review-round-scenarios` case shows that a landing candidate whose only
  change after its last round is an `M` child Plan that lost a `dependsOn`
  entry owes no review round, and that an `M` Plan with any other byte change
  still owes coherence review.
- A `review-round-scenarios` case shows a successful `-Advance` sync with
  dirty local work leaves no `fork-point-recovery-` tagged stash, and existing
  cases still show the stash retained when a replay stops or a restore fails.
- A repository search finds no citation of
  `finalize-changes/references/scripts.md` `### Session fork-point repair`
  outside the pointer left there, and no restatement of the confirmation rule
  outside `/finalize-changes` `### Landing confirmation`.
- `Write-SessionWorkflowContext.ps1 -Part 1` exits 0 at the finished tree.
- The static-checks runner passes on the change.

## Notes

- Items 3 and 15 share files with other Change Workflow follow-ups; minor
  overlap is accepted per `Documents/Plans/AGENTS.md` `## Plan files`.
