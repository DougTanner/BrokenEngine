# Finalizer Worker

Worker-only mechanics for `/finalize-changes`.

## Bundled scripts

Every script bundled with this skill lives under `../scripts/`; its command
line, result contract, and lease rules are in [`scripts.md`](scripts.md).

Run them in root AGENTS.md's canonical bundled-script form and stop if one
cannot run as documented (never improvise arguments on primary-changing ops).
Fill in `Show-FinalizeApprovalReview.ps1` for main to run verbatim; never
invoke it here.

Under its landing lease, finalization follows `SKILL.md`
`### Landing confirmation` and [`scripts.md`](scripts.md).

After confirmation, claim the landing lock once via
`../scripts/Invoke-FinalizeLockClaim.ps1` (`scripts.md` landing lease duration)
and pass `-OwnerToken` to `../scripts/Invoke-FinalizeLanding.ps1` to continue
under that lease with raw `$SessionLabel`. Without `-OwnerToken`, landing uses
`$SessionLabel/landing`, adopting a live retained claim only on exact
derived-session and canonical-worktree match, else minting a token via
WorktreeCli `lock token` and claiming under that derived identity.

Ownership rule: a lease is same-actor when its recorded session and worktree
match the current landing identity (or, when `-OwnerToken` is omitted, the
exact derived landing identity); every other lease is foreign.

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
   - After a usable terminal, fill the engine (when non-empty) and each
     `-Prepare` `pass` private project `Show-FinalizeApprovalReview.ps1`
     command from [`scripts.md#invocation`](scripts.md#invocation) (redirects
     included).
   - Outside standalone Plan rejection (`Complete-NextPlan.ps1 -Reject`), emit
     `none` in two cases only: (1) without calling
     `Test-FinalizeApprovalReviewReceipt`, for every `<Project> SmartGit
     launch:` row when the engine set is empty and every full-batch project
     opts in — each prepared project returned `projects.<Project>.autonomous:
     true` and any step-9 carried already-landed project carries no
     non-autonomous receipt and passes `Test-AgentProjectAutonomousMode`
     (`.agents/scripts/AgentScriptCommon.psm1`); or (2) on
     standing-confirmation recovery, for engine with no code-meaning change
     (empty `rebuildProjects`) or a private project with no code-meaning change
     or an unchanged commit, only when `Test-FinalizeApprovalReviewReceipt`
     (`.agents/scripts/FinalizeWorkflowCommon.psm1`) returns `$null` for its
     receipt, commit, and primary repo (any non-`$null` keeps the filled
     command).
   - Do not run them; main handles them per `SKILL.md`
     `### Landing confirmation`.
   - Done when each line is filled (or `none`) or a blocker was returned.
7. When `SKILL.md` `### Landing confirmation` or `landing-recovery.md`
   requires a refreshed summary, refill the launch line for the newly reviewed
   commit (or `none` per step 6) and return it with the summary. Done when the
   line names that commit or `none`.
8. Assemble and return one handoff carrying inline `SmartGit launch:`, any
   `<Project> SmartGit launch:` rows (step 6), one
   `<Project> autonomous: <true|false>; receipt: <none|v2>` row per full-batch
   project (prepared `-Prepare` and carried already-landed; `receipt: none`
   when step 6 took the autonomous `none` branch or an already-landed spec has
   no receipt, else `v2`), `Plan files unblocked now:` verbatim from
   [`landing-acceptance-table.md`](landing-acceptance-table.md)
   `## Executable Plan check`, any [`agenttools.md`](agenttools.md) pause
   warning (including a Plan-marker format bump), and `Landing summary:` rows.
   - Cite under `Evidence`
     ([`subagent-handoff.md`](../../../references/subagent-handoff.md) overflow
     form) one gitignored `Temp/` file with `## Acceptance table`, `## Context`,
     and `## Landing` holding the full step-3 table and landing detail.
   - Write each `Landing summary:` row as one short plain-word line without
     jargon beyond tokens `SKILL.md` `### Post-confirmation stops` `(d)` needs:
     one row per distinct landed change whose
     [`landing-acceptance-table.md`](landing-acceptance-table.md) step-2 record
     has a finding ID or user decision (behavior changed + IDs/decisions, or
     `none`); one row for changed-file count and kind; one for session branch
     and `<primary-branch>` (`SKILL.md` `### Landing confirmation`); one per
     non-PASS table row (criterion, status token, plus `deferred` and tracked
     Plan path, or `/sweep` owed mark; evidence stays in the cited table); and
     one per private project (name, commit, changed-file count).
   - `## Landing` records checked candidate parent and live primary (noting,
     after harmless primary movement, that internal rebase lands only a
     byte-identical patch), objective decisions, exact remaining operation, and
     the branch, file-count, and private-project facts above (or `none`).
     Retain all existing fields and never write `Primary has not advanced.`
     when the live tip is newer.
   - Main decides launch/summary per `SKILL.md` `### Landing confirmation` and
     `(d)` per `### Post-confirmation stops`. End the turn on this terminal
     handoff; a brief saying "stop before any primary change" still ends here
     (`SKILL.md` `## Inputs`). Done when returned.
9. Claim the landing lock.
   - Only `SKILL.md` `### Landing confirmation` authorization (standing
     confirmation or standalone user-authorized Plan rejection) permits
     claiming the lock and landing with that owner token (`## Bundled scripts`
     order).
   - Land private projects in one batch before engine landing via
     `Invoke-FinalizePrivateProject.ps1 -Land`
     ([`scripts.md#invocation`](scripts.md#invocation)) with that owner token,
     ordered project specs (3-part `Project|ApprovedCommit|<Receipt>`, or
     2-part `Project|ApprovedCommit` whenever the capsule flags the project
     `receiptless`, regardless of confirmation trigger), engine commit and
     receipt when non-empty, and `-MappedDeferralPlanPaths` when carried.
     Continue on `landed` or `none`; on any blocked step-9 or step-10 return,
     preserve the full ordered batch specs (3-part or 2-part, plus engine
     commit/receipt when mixed) alongside each `landed`/`already-landed`
     `projects.<Name>` entry as `<Name>=<commit>` for the next inventory and
     retry.
   - Private-project-only landing passes `-ReleasePlanClaim` to `-Land` for a
     claimed Plan, skips steps 10-12, releases the lease via
     `Invoke-FinalizeLockClaim.ps1 -Release` only on `landed` or `none`, and
     routes `blocked` to `## Recovery`.
   - Done when the claim returns the owner token and any `-Land` returns.
10. Invoke landing with that owner token, passing `-ApprovalReviewResultFile`
    (main's step-6 receipt; [`scripts.md`](scripts.md#approval-review-receipt)
    owns receipt blocks, disposed per step 14), `-ReleasePlanClaim` for a
    claimed Plan (best-effort claim delete), and `-MappedDeferralPlanPaths`
    when carried. Done when landing returns.
11. Confirm landing's result reports the compare-and-swap primary advance or
    its rollback, both checkouts verified, and the lock released. Done when
    confirmed.
12. Record an exit-0 landing as proof the landed commit is the reviewed commit
    (or its patch-identical rebase) plus only the three generated
    metrics-history files ([`scripts.md`](scripts.md#primary-movement-check),
    [`scripts.md`](scripts.md#landing-and-recovery)), or return a blocked
    `history.overlay-invalid` message verbatim. Done when recorded or returned.
13. Record the claim outcome and any review-round chain-deletion residual from
    the landing result (or `-Land`'s `planClaim` and `residuals` when
    private-project-only). Done when recorded.
14. Never rebase or resolve by hand on a primary-advance block; landing runs
    its own bounded rebase/retry. Act on `disposition` and `lock` per
    [`scripts.md`](scripts.md#landing-and-recovery). Done when acted on.
15. Retain the session branch and worktree (only `/cleanup-worktrees` or
    explicit user direction removes them). Done when neither is removed.

`/session-audit` runs only on explicit user request.

## Rules

- Never prompt, delegate, push, create or remove worktrees, or disturb unrelated
  changes.
- Keep history linear: reconcile with `git rebase`, never merge or use
  `--rebase-merges`.
- Resolve checkout, primary, and session identity from
  `Get-AgentWorktreeSessionContext`.

## Recovery

- Blocked `Invoke-FinalizePrivateProject.ps1 -Land` stops before engine landing
  with an engine-landing `disposition`
  ([`scripts.md`](scripts.md#landing-and-recovery)) and preserves step 9's
  batch specs and `<Name>=<commit>` entries. On `recovery` or `review-round`,
  release the lease (`Invoke-FinalizeLockClaim.ps1 -Release`), rebase every
  pending project whose upstream moved onto `@{upstream}`, re-run `-Prepare`,
  rerun the step script if `review-round` owed a round, and continue steps 3-6
  to refresh the table and receipts (or return the meaning-change handoff if
  code meaning changed), carrying each already-landed project's
  `<Project>|<LandedCommit>|<Receipt>` (or 2-part `<Project>|<LandedCommit>`
  when receiptless) spec alongside re-prepared specs for a full ordered batch.
  If `-Prepare` returns `private-project.no-changes` for a pending project
  after a recovery rebase, stop, release any lease, and report without
  auto-releasing the Plan claim or auto-completing. Other dispositions
  (`primary.dirty`, `primary.advance-failed`, etc.) return a user blocker,
  retaining the lease only on `rebase.abort-failed`; once cleared, re-verify or
  acquire the lease and re-invoke `-Land` with the full original ordered
  `-ProjectSpec` list (including receipts when present; never a subset;
  already-landed projects skip).
- Postconfirmation engine `Invoke-FinalizeLanding.ps1` `recovery` or
  `review-round`: prior landing arguments, baseline, expected tips, and
  acceptance table are invalid; confirmation authority, drift routing, and
  receipt reuse follow `SKILL.md` `### Landing confirmation`,
  `landing-recovery.md`, and step 6, while valid prior verification handoffs
  remain usable
  ([`landing-acceptance-table.md`](landing-acceptance-table.md#reviewed-diff-and-authorization)).
  If `lock.released` is true, return for fresh preparation at step 4
  (`SKILL.md` `## Inputs`); else retain blocker and lease and stop. Never
  change primary before a fresh table and `SKILL.md` `### Landing confirmation`
  complete, or reuse prior landing arguments.
- `plans.outdated-dependency` from either script: release the lease after a
  private-project refusal, or follow the `lock.released` rule above after an
  engine refusal. If the message names a Plan in an uncloned private project,
  stop and return the missing clone as a blocker; else `git fetch` in every
  session clone (batched or not) and rebase each whose upstream moved onto
  `@{upstream}`. Re-enter at step 4 when an engine commit lands (including after
  a private-project refusal), else at step 2's `-Prepare`; step 3's check then
  edits the Plans.
- Reconciliation conflict: resolve under approved invariants and
  [`session-fork-point-repair.md`](../../../references/session-fork-point-repair.md#conflict-resolution),
  return changed paths per step 3 on a meaningful change, and follow
  `landing-recovery.md`.
- Process died after primary advanced: for private projects, re-verify or
  acquire the lease and rerun `../scripts/Invoke-FinalizePrivateProject.ps1
  -Land` with the full original ordered `-ProjectSpec` list (2-part when
  receiptless) and arguments (never a subset; already-landed skip while pending
  advances, claim release, and review-chain cleanup finish, then release the
  lease if private-project-only). For engine landing, re-invoke
  `../scripts/Invoke-FinalizeLanding.ps1` with the original approved arguments
  ([`scripts.md`](scripts.md) owns commit matching; if primary ref advanced
  before checkout reset, recovery acquires/adopts the lease, resets and
  verifies the primary checkout, and continues, while initial sanity stays
  strict), then delete the claim.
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
