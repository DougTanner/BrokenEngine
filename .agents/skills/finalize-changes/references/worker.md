# Finalizer Worker

Worker-only mechanics for `/finalize-changes`.

## Bundled scripts

Every script bundled with this skill lives under `../scripts/`; its command
line, result contract, and lease rules are in [`scripts.md`](scripts.md).

Run them as the root AGENTS.md `## Directives` bundled-scripts bullet requires,
in its canonical invocation form, and stop on a script that cannot be run as
documented: an improvised invocation can send wrong arguments into an operation
that changes primary. `Show-FinalizeApprovalReview.ps1` is the one script this
worker fills in and returns for main to run verbatim; this worker never invokes
it.

Under its landing lease, finalization follows the confirmation contract in
`SKILL.md` `### Landing confirmation` and the exact mechanics in
[`scripts.md`](scripts.md).

Immediately after confirmation the caller claims the landing lock once through
`../scripts/Invoke-FinalizeLockClaim.ps1`, with the landing lease duration
`scripts.md` states, and passes that owner token to
`../scripts/Invoke-FinalizeLanding.ps1` as `-OwnerToken`, which continues under
that same lease through the advance. This supplied-token route keeps the raw
`$SessionLabel`; when `-OwnerToken` is omitted, landing uses
`$SessionLabel/landing`, adopts a live retained claim only when that exact
session and the same canonical worktree match, and otherwise mints its own token
through WorktreeCli `lock token` before claiming under the derived identity.

Ownership rule: a lease is a same-actor continuation when its recorded session
and worktree match the current landing identity; an omitted-token invocation may
also adopt the live owner recorded for that exact derived landing identity;
every other lease is foreign.

## Steps

Ordinary preparation runs steps 1-8; post-confirmation engine-landing recovery
(`## Recovery`) enters at step 4;
landing runs steps 9-15 from `SKILL.md` `### Landing confirmation`'s capsule.
A blocked result that needs recovery returns a handoff: main dispatches a fresh
preparation worker with the recovery capsule `SKILL.md` `## Inputs` defines and,
for an overlap-recovery blocker (original `primary.path-overlap` or step-5
`needs-review`), `Temp/finalize-primary-movement-result.json` as path plus
selector. Every preparation dispatch recovers `primary.path-overlap` itself
under `## Recovery`.

1. Take the claim-exit result first when a claimed Plan finished.
   - Take the `/next-plan` step-10 `Complete-NextPlan.ps1` result the brief
     supplies. When a Plan completion or rejection belongs to the landing and
     the brief carries no such result, stop and report the missing input.
   - Add each changed path listed in the file that result's `changes.path`
     names to the landing set; its fields are in
     [`claim-results.md`](../../next-plan/references/claim-results.md)
     `## Claim-exit result fields`.
   - The claim stays held. Claim exit is not completion.
   - Split the landing set by repository: the engine landing set is every path
     outside discovered private projects (`Projects/<Project>/`), and only it
     goes into the `-OwnedPathsFile`; each private project's paths form its own
     landing set.
   - Done when a completion result and the changed-path file its
     `changes.path` names are in hand, or when no claimed Plan finished, and
     the landing set is split.
2. Create the authorized source landing commit, then squash it onto the
   session's merge-base with primary.
   - Reconciliation never advances primary.
   - Inspect dependency overlap.
   - A `git.baseline-not-in-primary` approval-preparation block follows
     `## Recovery`'s rewritten-history bullet.
   - When the landing content changed after the commit was first created, pass
     approval preparation the `-CommitMessageFile` override `scripts.md`
     documents so the prepared commit's message describes what it now contains.
   - When the brief carries an `Attribution trailer` line, every
     `-CommitMessageFile` text this worker writes ends with exactly that line;
     this worker's own session configuration never overrides it. When the brief
     omits the field or gives `none`, the text ends with no trailer.
   - Only when the brief carries the `-RequireExportOutputsRewritten` switch
     ([`landing-recovery.md`](landing-recovery.md)), add it to the
     candidate-commit invocation. Return a
     `candidate.export-output-not-regenerated` block as a `BLOCKED` handoff
     carrying the script's message verbatim for main to route per
     `landing-recovery.md`.
   - For each non-empty private project set, write
     `Temp/finalize-<Project>-commit-message.txt` describing only its changes
     and run `Invoke-FinalizePrivateProject.ps1 -Prepare -Project <Project>`
     ([`scripts.md#invocation`](scripts.md#invocation)) so step 3's `-Landing`
     inventory covers it. The engine message never names or describes a private
     project file or content.
   - A private-project-only landing (empty engine set) creates no engine commit.
   - Done when one prepared commit atop the session's merge-base with primary
     exists (or private-project-only) and `-Prepare` returned `pass` or `none`
     for each non-empty private project set.
3. Fill the acceptance table on the resulting diff.
   - Load and follow
     [`landing-acceptance-table.md`](landing-acceptance-table.md) first, which
     owns the typed-artifact rules. When its `-Landing` inventory reports an
     `inventory.review-round-*` or `inventory.mapped-deferral-plan-*` refusal,
     return the `BLOCKED` table to main at once with that result's `status`,
     `code`, and `message`, skipping steps 4-8 from every entry to this step,
     step 5's skipped-Steps-1-3 completion sequence and `## Recovery` included.
   - Fill the landing receipt's `acceptanceSkeleton` rows with evidence from the
     handoffs they name, and the `Executable Plan check` row from the
     `Invoke-PlanSchedulerStateCheck.ps1` run
     [`landing-acceptance-table.md`](landing-acceptance-table.md)
     `## Executable Plan check` requires (keeping its
     `Plan files unblocked now:` field for step 8), then add the remaining rows
     per [`landing-acceptance-table.md`](landing-acceptance-table.md)
     `## Acceptance table`.
   - Never withhold the table waiting for a missing one: give each triggered
     handoff that does not exist its own row with the status that reference
     assigns a missing artifact.
   - Consume every typed receipt verbatim, each `broken-engine-build-result/v1`
     envelope included, never summarized, reading an envelope the brief cites as
     a `Temp/` path plus selector from that file.
   - After a meaningful change to that diff, return its changed paths for main
     to route under the
     [Review and resolve correctness step in `change-workflow.md`](../../../references/change-workflow.md#step-6--review-and-resolve-correctness).
   - Reconcile each private project set against its `Projects/<Project>/` rows
     in `landing.reviewed`, and the engine set against the rest. When this
     worker's `Invoke-FinalizePrivateProject.ps1 -Prepare` reports `none`
     (`private-project.no-changes`) with no step-9 proven result for that
     project, its `landing.reviewed` paths count as a recorded no-change
     decision citing that result, since its upstream is primary.
   - Done when every row of that table carries a status.
4. Run the primary-movement check.
   - A private-project-only landing skips steps 4-5 and goes to step 6 for its
     private project line(s).
   - Invoke `Invoke-FinalizePrimaryMovementCheck.ps1` per
     [`scripts.md#invocation`](scripts.md#invocation) and
     [`scripts.md#bundled-scripts`](scripts.md#bundled-scripts): after step 3 on
     ordinary entry, or on direct `## Recovery` entry consuming
     `candidate.commit`, `candidate.tree`, and `candidate.parent` from
     `Temp/finalize-approval-preparation-result.json` (`SKILL.md` `## Inputs`;
     block under `scripts.md#bundled-scripts` if missing, unreadable, or
     malformed).
   - Done when its fixed result and terminal table in
     [`scripts.md#primary-movement-check`](scripts.md#primary-movement-check)
     have been consumed.
5. Branch on that terminal result.
   - On a `pass`, `needs-review`, or `primary.path-overlap` result, before
     acting on it, run
     `pwsh -NoProfile -NonInteractive -File .agents/scripts/Find-DuplicatePlanCandidates.ps1 -CandidateCommit <candidate.commit> -PrimaryCommit <tips.livePrimary>`
     and judge every item of every `addedPlans` row by
     [`duplicate-plan-check.md`](../../../references/duplicate-plan-check.md)
     `## Duplicate judgment`. Return a run that does not pass as a blocker with
     its `message`, and a judged duplicate as a blocker naming both Plans, for
     main to map, extend, or delete its own Plan before landing. The saved file
     in `Save-plan paths`, never a companion Plan there, is blocked only when
     its judged duplicates together already hold all its content. A Plan
     landing on primary after the last such check before landing is not seen
     ([`scripts.md`](scripts.md) `### Landing and recovery`).
   - Act on the terminal mapping in
     [`scripts.md#primary-movement-check`](scripts.md#primary-movement-check),
     which owns every status and code.
   - A blocker returns no launch line and no landing summary, and names the
     candidate parent and live primary whenever either is available.
   - Route `primary.path-overlap` — and `needs-review` when `rebuildProjects`
     is non-empty or on the initial step-4 check of a post-confirmation
     engine-landing recovery entry — to
     `## Recovery`'s overlap recovery in this same dispatch (`## Recovery` owns
     the clean, conflict, `rebuildProjects` build, and abort/refusal outcomes).
   - Any other `needs-review` result (empty `rebuildProjects` on ordinary
     preparation or post-recovery step-4 recheck) follows the lossless
     checker-result handoff in
     [`scripts.md#bundled-scripts`](scripts.md#bundled-scripts) directly to
     steps 6 and 8.
   - Skipped-Steps-1-3 completion sequence (for direct step-4 recovery entry,
     only while the initial full acceptance table is still owed, so at most
     once per dispatch): run step 1, step 2's private-project `-Prepare`
     substep, and full step 3 on the candidate diff (already-landed private
     project paths reconcile under step 3). Block if step 1 or `-Prepare`
     blocks; never block on non-PASS rows of that full step-3 table, which
     continue through steps 6 and 8 for `SKILL.md`
     `### Post-confirmation stops` `(d)`. On direct `pass` while that table is
     still owed, run this sequence before step 6.
   - A candidate/session change still returns its changed bytes through normal
     review. Any later primary movement is handled by landing's existing bounded
     internal rebase and terminal result.
   - Done when the result is a usable terminal, a blocker was returned, or
     `## Recovery` returned a blocker or the meaning-change handoff.
6. Fill in the SmartGit launch line.
   - After a usable terminal result, fill the engine (when non-empty) and each
     private project (when `-Prepare` returned `pass`)
     `Show-FinalizeApprovalReview.ps1` commands from
     [`scripts.md#invocation`](scripts.md#invocation) (redirects included).
   - Emit `none` for a row only on standing-confirmation recovery outside
     standalone Plan rejection — for engine when no code-meaning change occurred
     (empty `rebuildProjects`), and for a private project when no code-meaning
     change occurred or its paired commit is unchanged — and only after
     `Test-FinalizeApprovalReviewReceipt`
     (`.agents/scripts/FinalizeWorkflowCommon.psm1`) returns `$null` for that
     invocation's receipt path, commit, and primary repository; any non-`$null`
     result keeps the filled command for refreshed review.
   - Do not run them: main handles them per `SKILL.md`
     `### Landing confirmation`.
   - Done when each line is filled (or `none`) or a blocker was returned.
7. When `SKILL.md` `### Landing confirmation` or `landing-recovery.md`
   requires a refreshed summary, refill the launch line for the newly reviewed
   commit (or `none` per step 6) and return it with the summary. Done when the
   line names that commit or `none`.
8. Assemble and return one handoff carrying always inline the
   `SmartGit launch:` and any `<Project> SmartGit launch:` rows holding the
   step-6 lines, `Plan files unblocked now:` carrying the field from
   [`landing-acceptance-table.md`](landing-acceptance-table.md)
   `## Executable Plan check` verbatim, any pause warning
   [`agenttools.md`](agenttools.md) requires (including a Plan-marker format
   bump), and the `Landing summary:` rows.
   - Cite under `Evidence`, in the overflow form of
     [`subagent-handoff.md`](../../../references/subagent-handoff.md)
     `## Handoffs`, one gitignored `Temp/` file whose `## Acceptance table`,
     `## Context`, and `## Landing` sections hold the complete step-3 table and
     the landing detail.
   - Write each `Landing summary:` row as one short line in plain words, with
     no repository jargon beyond the tokens `SKILL.md`
     `### Post-confirmation stops` `(d)` needs.
   - One row per distinct landed change whose
     [`landing-acceptance-table.md`](landing-acceptance-table.md) step-2 record
     carries a finding ID or user decision, stating every behavior it changes
     and those IDs or decisions, or `none`.
   - One row for the changed-file count and kind, and one for the session
     branch and `<primary-branch>` (`SKILL.md` `### Landing confirmation`).
   - One row per non-PASS acceptance-table row: its criterion and status token,
     plus `deferred` and its tracked Plan path for a deferral row, or a `/sweep`
     owed mark; its evidence stays in the cited table.
   - One row per private project: its name, commit, and changed-file count.
   - `## Landing` states the checked candidate parent and live primary (and,
     after harmless primary movement, that any internal rebase can land only a
     byte-identical patch).
   - It also states objective decisions, the exact remaining operation, and
     the branch, file-count, and private-project facts of the rows above (or
     `none` when no private project lands).
   - In `## Landing`, retain all existing fields and do not state
     `Primary has not advanced.` when the live tip is newer.
   - Main decides launch and summary presentation per `SKILL.md`
     `### Landing confirmation` and pause `(d)` per
     `### Post-confirmation stops`. That handoff is a terminal return: the
     worker ends its turn with it as its final answer.
   - The preparation dispatch changes nothing on primary, so a brief that says
     to stop before any primary change still ends with this summary, per
     `SKILL.md` `## Inputs`.
   - Done when that single handoff has been returned.
9. Claim the landing lock.
   - Only authorization under `SKILL.md` `### Landing confirmation` (standing
     confirmation or standalone user-authorized Plan rejection) permits claiming
     the landing lock and invoking landing with that owner token, in
     `## Bundled scripts` order.
   - When private projects land, land them in one batch before engine landing:
     run `Invoke-FinalizePrivateProject.ps1 -Land`
     ([`scripts.md#invocation`](scripts.md#invocation)) with that owner token
     and the ordered project specs (binding `Project`, `ApprovedCommit`, and
     each `<Project> SmartGit launch:` receipt), plus the engine commit and
     receipt when non-empty and `-MappedDeferralPlanPaths` when the capsule
     carries mapped deferral Plans. Continue on `landed` or `none`; on any
     blocked step-9 or step-10 return, preserve the full ordered batch specs
     (`Project`, `ApprovedCommit`, and `<Project> SmartGit launch:` receipt
     path for every project in the batch, plus engine commit and receipt when
     mixed) alongside each `projects.<Name>` entry with `status` `landed` or
     `already-landed` as `<Name>=<commit>` (its verified landed SHA) for the
     next acceptance inventory and retry.
   - A private-project-only landing passes `-ReleasePlanClaim` to `-Land` for a
     claimed Plan, skips steps 10-12, releases the lease with
     `Invoke-FinalizeLockClaim.ps1 -Release` only on `landed` or `none`, and
     routes `blocked` through `## Recovery`.
   - Done when the claim returns landing's owner token and any `-Land` returns.
10. Invoke landing with that owner token.
    - That invocation passes `-ApprovalReviewResultFile` naming the receipt that
      main's run of the step-6 line wrote; the receipt gate in
      [`scripts.md`](scripts.md#approval-review-receipt) owns when landing
      blocks on it, and step 14 disposes of such a block like any other blocked
      landing.
    - For a claimed Plan pass `-ReleasePlanClaim` so the machine-local claim is
      deleted best-effort; pass `-MappedDeferralPlanPaths` when the capsule
      carries mapped deferral Plans.
    - Done when landing has returned its result.
11. Read the advance and cleanup landing performed.
    - Landing advances primary by compare-and-swap with rollback, resets and
      verifies both checkouts, and releases the lock.
    - Done when that result reports the advance or the rollback that replaced
      it, both checkouts verified, and the lock released.
12. Read what landing proved it added to the landed commit.
    - An exit-0 landing already proves the landed commit is the reviewed source
      commit, or its clean patch-identical rebase, plus exactly the three
      generated metrics-history files
      ([`scripts.md`](scripts.md#primary-movement-check) owns the generator and
      the output names) and nothing else;
      [`scripts.md`](scripts.md#landing-and-recovery) owns the guard behind that
      proof.
    - Return the message of a run blocked with `history.overlay-invalid`;
      [`scripts.md`](scripts.md#landing-and-recovery) owns what that code
      proves.
    - Done when the exit-0 result is recorded as that proof, or the blocked
      message has been returned.
13. Record the claim outcome and any review-round chain-deletion residual the
    landing result reports; on a private-project-only landing, read both from
    the `-Land` result's `planClaim` and `residuals`. Done when both are
    recorded.
14. Dispose of a landing blocked by primary advancing: landing runs its own
    bounded rebase/retry; never rebase or resolve by hand. Act on the reported
    `disposition` and `lock` projection per
    [`scripts.md`](scripts.md#landing-and-recovery), which owns retry,
    recovery-return, and stop dispositions. Done when acted on.
15. Retain the session branch and worktree; only `/cleanup-worktrees` or
    explicit user direction removes them. Done when this worker has removed
    neither.

`/session-audit` runs only on explicit user request.

## Rules

- Never prompt, delegate, push, create or remove worktrees, or disturb unrelated
  changes.
- Keep history linear: reconcile with `git rebase`, never merge or use
  `--rebase-merges`.
- Resolve checkout, primary, and session identity from
  `Get-AgentWorktreeSessionContext`.

## Recovery

- A `blocked` `Invoke-FinalizePrivateProject.ps1 -Land` stops before engine
  landing with an engine-landing `disposition`
  ([`scripts.md`](scripts.md#landing-and-recovery)). Every blocked return
  preserves the batch specs and `<Name>=<commit>` entries step 9 lists. On
  `recovery` or `review-round`, release the lease
  (`Invoke-FinalizeLockClaim.ps1 -Release`) and return to rebase every pending
  project in the batch whose upstream moved onto `@{upstream}`, re-run
  `-Prepare`, rerun the step script when `review-round` owed a round, and
  continue steps 3-6 to regenerate the acceptance table and receipts (or return
  the meaning-change handoff if code meaning changed); carry each
  already-landed project's `<Project>|<LandedCommit>|<Receipt>` spec forward
  alongside the re-prepared pending project's new spec so the resumed `-Land`
  still passes the complete ordered batch. If `-Prepare` returns
  `private-project.no-changes` for a pending project after a recovery rebase,
  stop, release any lease, and report without auto-releasing the Plan claim or
  auto-completing. Other dispositions (such as `primary.dirty` or
  `primary.advance-failed`) return a user blocker, retaining the lease only on
  `rebase.abort-failed`; once the obstruction clears, re-verify or acquire the
  landing lease and re-invoke `Invoke-FinalizePrivateProject.ps1 -Land` with the
  full original ordered `-ProjectSpec` list and receipts (never a subset;
  already-landed projects skip and pending projects finish).
- Postconfirmation engine `Invoke-FinalizeLanding.ps1` `recovery` or
  `review-round` result: prior landing arguments, baseline, expected tips, and
  acceptance table are invalid; confirmation authority, drift routing, and
  receipt reuse follow `SKILL.md` `### Landing confirmation`,
  `landing-recovery.md`, and step 6, while prior verification handoffs stay
  valid where their evidence still applies under the
  [table rules](landing-acceptance-table.md#reviewed-diff-and-authorization).
  When `lock.released` is true, return for a fresh preparation worker entering
  at step 4 (`SKILL.md` `## Inputs`); otherwise retain the blocker and lease and
  stop. Never change primary before a fresh landing acceptance table and
  `SKILL.md` `### Landing confirmation` complete, or reuse prior landing
  arguments.
- `plans.outdated-dependency` from either script: primary holds Plan content
  this session lacks. After a private-project refusal, release the lease; after
  an engine refusal, the bullet above's `lock.released` rule applies. If the
  message names a Plan in a private project this session has no clone of, stop
  and return the missing clone as a blocker. Otherwise `git fetch` in every
  session clone, in the batch or not, and rebase each whose upstream moved onto
  `@{upstream}`. When an engine commit lands, enter at step 4 as the bullet
  above states, also after a private-project refusal; without one, continue at
  step 2's `-Prepare`. Step 3's check then edits the Plans.
- Reconciliation conflict: resolve under the approved invariants and the
  hunk-resolution, export-output, binary-conflict, and abort rules in
  [`session-fork-point-repair.md`](../../../references/session-fork-point-repair.md#conflict-resolution),
  return the changed paths as step 3 states for a meaningful change, and follow
  `landing-recovery.md`.
- Process died after primary advanced: for private projects, re-verify or
  acquire the landing lease and rerun
  `../scripts/Invoke-FinalizePrivateProject.ps1 -Land` with the full original
  ordered `-ProjectSpec` list, receipts, and arguments (never a subset;
  already-landed projects skip while pending advances, claim release, and
  review-chain cleanup finish, then release the lease if private-project-only).
  For engine landing, re-invoke `../scripts/Invoke-FinalizeLanding.ps1` with
  the original approved arguments. [`scripts.md`](scripts.md) owns the rules by
  which recovery matches the landed commit. If the primary ref advanced before
  its checkout reset, recovery recognizes the ref/tree mismatch, acquires or
  adopts the landing lease, resets and verifies the primary checkout, then
  continues ordinary recovery; initial non-recovery sanity remains strict. Then
  delete the claim.
- Overlap recovery for a triggering step-5 movement-check result: this
  preparation worker recovers it in the same dispatch, without manager or user
  authorization, running the rebase in
  [`scripts.md`](scripts.md#primary-movement-check)'s
  `Invoke-FinalizeApprovalPreparation.ps1` entry; its exit status alone decides
  clean or conflict. Every meaning-change handoff overlap recovery returns
  includes in `Build required` the client and server builds of each game that
  triggering result's `rebuildProjects` lists. For a standalone Plan rejection,
  main routes that handoff per `SKILL.md` `### Landing confirmation`'s
  separate-confirmation sequence, even with unchanged paths and no further
  primary movement.
  - Exit 0 (clean):
    - Before rerunning preparation, inspect the rebased diff for code-meaning
      changes and — when `Complete-NextPlan.ps1`'s `claim.disposition` is
      `rejected` — patch-byte changes against this dispatch's pre-rebase
      candidate (`candidate.commit`/`candidate.parent`).
    - If either changed, or `rebuildProjects` is non-empty, return the
      meaning-change handoff without asking (`## Rules`), naming changed
      regions and any `Build required` targets above (even without a meaning
      change). Main then runs needed reviews, `/compile`, fix rounds, and
      `/create-follow-up-plans` when `landing-recovery.md` requires, then
      dispatches fresh preparation re-resolving tips, verified-candidate pair,
      and baseline per that `scripts.md` entry.
    - Otherwise, read `verifiedCandidate.supplied` from the prior
      `Temp/finalize-approval-preparation-result.json` before overwriting it
      (passing the re-resolved verified-candidate pair when `true`, omitting it
      when `false`), then re-invoke approval preparation with those re-resolved
      inputs.
    - Next, run step 5's skipped-Steps-1-3 completion sequence if the initial
      full acceptance table is still owed — or re-run step 3 for changed
      regions once that full table exists (ordinary preparation or any later
      primary-advance repeat) — then re-run step 4 and act on step 5 under
      ordinary preparation rules; a re-run `primary.path-overlap` repeats this
      recovery. That inspection and step-3 work cover the rebased tip a
      re-resolved pair now names, keeping a supplied gate supplied.
    - Return a blocked or failed approval-preparation re-invocation as a
      blocker, and any changed-region step-3 non-PASS row as `BLOCKED` for main
      except `/sweep` `UNVERIFIED` owed rows and verified landing-table
      deferral rows
      ([`landing-acceptance-table.md`](landing-acceptance-table.md)
      `## Acceptance table`). Those rows (continuing through steps 6 and 8 for
      `SKILL.md` `### Post-confirmation stops` `(d)`) and full step-3 tables
      follow step 5 after the step-4 recheck.
  - Any other exit leaving a rebase in progress (conflict): resolve under
    `Reconciliation conflict` and finish the rebase. When every conflict was a
    Plan metadata (`Documents/Plans/AGENTS.md`) `dependsOn` merge,
    `rebuildProjects` is empty, and this is not standalone Plan rejection,
    re-invoke approval preparation with the re-resolved inputs above and
    continue through step 3 (`plan validate`) and steps 4-6, where
    `Test-FinalizeApprovalReviewReceipt` verifies the resolved commit's
    dependency deltas and preserved bytes and decides `none` vs refreshed
    review. Any other conflict returns resolved regions as the meaning-change
    handoff (with `Build required`) before candidate preparation.
  - Abort instead when approved decisions, including any user answer the
    continuation capsule carries, do not determine a valid resolution (such as
    contradicting intents): run `git rebase --abort`. After that abort, or any
    other exit leaving no rebase in progress (refused to start), prove the
    session tip is again the candidate commit with no rebase in progress, and
    return the triggering movement-check result (`primary.path-overlap` or
    `needs-review`, preserving its
    [`scripts.md#bundled-scripts`](scripts.md#bundled-scripts) artifact) as a
    blocker for the user, carrying the rebase's stderr verbatim. If that proof
    fails, keep the blocker and stop.

  This is not the rewritten-history case below, which the fork-point repair
  script handles
  ([`session-fork-point-repair.md`](../../../references/session-fork-point-repair.md)).
- Primary history rewritten under the session: run the canonical invocation of
  `.agents/scripts/Repair-SessionForkPoint.ps1` in
  [`scripts.md#invocation`](scripts.md#invocation) and act on its result per
  [`session-fork-point-repair.md`](../../../references/session-fork-point-repair.md),
  returning a `blocked` result as a blocker with the script's message. Never
  perform the rebase by hand. After a repair that replayed the session, apply
  overlap recovery's Exit 0 (clean) inspection above to the replayed session in
  place of the pre-rebase candidate. Compare it against the pre-repair range
  the refusal message names, or after a step-4 detection the prior preparation
  result's `candidate.parent`..`candidate.commit`, since a resumed repair
  returns no `forkPoint`. This route always returns the meaning-change handoff,
  its `Build required` naming the client and server builds of every game
  project, before approval preparation reruns with its re-resolved inputs.

## Exceptional references

When the landing-commit/landed diff contains a non-Markdown path under
`Tools/WorktreeCli/`, `Tools/AgentHarness/`, or `Tools/ToolCommon/`, or
`Common/Sha256Hasher.h`, `Common/ProcessPriority.h`, or
`Common/DebugDefines.h`, load `agenttools.md` for shared-artifact idle waiting,
disclosure, promotion, and bootstrap coordination. This is the sole AgentTools
trigger; non-triggering routes do not load it.
