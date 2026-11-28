# Bundled Scripts

Use the bundled scripts; never reconstruct their Git, lock, or WorktreeCli
operations. Parse their single fixed-shape JSON result and show only status,
code, message, next-stage state, short counts/paths, and retry or authority
outcome when applicable. Never return a nested tool response or file/XML/log
body. The public `Invoke-FinalizePrimaryMovementCheck.ps1` invocation below
redirects its complete stdout losslessly to the ignored repository-relative
`Temp/finalize-primary-movement-result.json` artifact. The caller parses that
artifact for every result. For `status` `needs-review` and `code`
`primary.disjoint-needs-review`, the finalizer handoff returns the artifact path
and selector `$`; main reads the complete typed
`broken-engine-finalize-primary-movement/v3` result, including the
foreign-commit manifest, losslessly from that artifact. Never inline-copy,
summarize, or reconstruct it: the artifact remains byte-identical through the
SmartGit/summary handoff or, when step 5 routes `needs-review` into overlap
recovery ([`worker.md#steps`](worker.md#steps),
[`worker.md#recovery`](worker.md#recovery)), through an unrecovered blocker
handoff; a successful recovery's step-4 recheck overwrites it with the terminal
result for the refreshed handoff (byte-identical if `needs-review`). Other
results surface only short status, code, message, counts, and paths after
parsing. Exit/result/schema mismatches block. For
`Invoke-FinalizeApprovalPreparation.ps1`, preserve the complete command stdout
losslessly in the ignored repository-relative
`Temp/finalize-approval-preparation-result.json` artifact during the invocation
below. The two `Show-FinalizeApprovalReview.ps1` invocations likewise redirect
their single-line stdout to the respective receipt paths below. Pass those
receipts intact to the corresponding landing invocations.

## Invocation

Use the canonical invocation form in root AGENTS.md `## Directives`.
In both SmartGit lines, use `-HandoffOnly` for `<review-mode>` when main will run
the line in ordinary agy. Omit that placeholder for direct Claude Code, Codex,
or desktop execution. Quote the remaining angle-bracket values as PowerShell
literals, doubling apostrophes. `<owner-token>` is a canonical lowercase GUID
in `8-4-4-4-12` form. For the lock claim, either omit
`-LandingOwner` so `Invoke-FinalizeLockClaim.ps1` creates and returns one, or
create one explicitly with `WorktreeCli lock token`; later commands that supply
the already-held token carry it and do not create one. `<baseline>` is the
`Baseline` that `Get-AgentWorktreeSessionContext` reports when run from the
command's `<current-worktree>` after that branch's most recent rebase; a rebase
invalidates an earlier-resolved value, so re-resolve it from a fresh run, never
from earlier command text or the dispatch brief. `<session-label>` is the
`SessionId` that `Get-AgentWorktreeSessionContext` reports; pass that
identical value to every command below that takes `-SessionLabel`.

```text
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeCandidateCommit.ps1 -CurrentWorktree '<current-worktree>' -PrimaryWorktree '<primary-worktree>' -CurrentBranch '<session-branch>' -PrimaryBranch '<primary-branch>' -Baseline '<baseline>' -ExpectedCurrentTip '<current-tip>' -ExpectedPrimaryTip '<primary-tip>' -OwnedPathsFile 'Temp/finalize-owned-paths.txt' -CommitMessageFile '<message-file>'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1 -CurrentWorktree '<current-worktree>' -PrimaryWorktree '<primary-worktree>' -CurrentBranch '<session-branch>' -PrimaryBranch '<primary-branch>' -ExpectedCurrentTip '<current-tip>' -ExpectedPrimaryTip '<primary-tip>' > 'Temp/finalize-approval-preparation-result.json'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizePrimaryMovementCheck.ps1 -CurrentWorktree '<session>' -PrimaryWorktree '<primary>' -CurrentBranch '<session-branch>' -PrimaryBranch '<primary-branch>' -CandidateCommit '<candidate-commit>' -CandidateTree '<candidate-tree>' -CandidateParent '<candidate-parent>' > 'Temp/finalize-primary-movement-result.json'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeLockClaim.ps1 -WorktreeCliExecutable '<worktreecli-exe>' -GitCommonDirectory '<git-common-dir>' -SessionLabel '<session-label>' -Worktree '<current-worktree>'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeLockClaim.ps1 -WorktreeCliExecutable '<worktreecli-exe>' -GitCommonDirectory '<git-common-dir>' -SessionLabel '<session-label>' -Worktree '<current-worktree>' -LandingOwner '<owner-token>' -Release
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeLockClaim.ps1 -WorktreeCliExecutable '<worktreecli-exe>' -GitCommonDirectory '<git-common-dir>' -SessionLabel '<session-label>' -Worktree '<current-worktree>' -LandingOwner '<owner-token>' -LeaseSeconds '3600'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1 -CurrentWorktree '<current-worktree>' -PrimaryWorktree '<primary-worktree>' -CurrentBranch '<session-branch>' -PrimaryBranch '<primary-branch>' -ExpectedCurrentTip '<current-tip>' -ExpectedPrimaryTip '<primary-tip>' -SessionLabel '<session-label>' -ApprovedSessionCommit '<approved-commit>' -ApprovedCandidateTree '<approved-tree>' -ApprovalReviewResultFile 'Temp/finalize-approval-review-result.json' -OwnerToken '<owner-token>'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Show-FinalizeApprovalReview.ps1 -PrimaryWorktree '<primary-worktree>' -ApprovedTip '<landing-commit>' <review-mode> > 'Temp/finalize-approval-review-result.json'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeCoretide.ps1 -Prepare -CurrentWorktree '<current-worktree>' -CommitMessageFile 'Temp/finalize-coretide-commit-message.txt'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-FinalizeCoretide.ps1 -Land -CurrentWorktree '<current-worktree>' -PrimaryWorktree '<primary-worktree>' -OwnerToken '<owner-token>' -ApprovedCoretideCommit '<coretide-commit>' -ApprovalReviewResultFile 'Temp/finalize-coretide-approval-review-result.json'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Show-FinalizeApprovalReview.ps1 -PrimaryWorktree '<primary-worktree>/Projects/Coretide' -ApprovedTip '<coretide-commit>' <review-mode> > 'Temp/finalize-coretide-approval-review-result.json'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Wait-AgentToolsQuiescence.ps1 -RepositoryRoot '<current-worktree>'
pwsh -NoProfile -File .agents/skills/finalize-changes/scripts/Invoke-AgentToolsPromotion.ps1 -PrimaryRoot '<primary-worktree>' -WorktreeCliCandidate '<worktreecli-candidate>' -AgentHarnessCandidate '<agentharness-candidate>' -LandedCommit '<landed-commit>'
pwsh -NoProfile -File .agents/scripts/Repair-SessionForkPoint.ps1
```

Add `-ReleasePlanClaim` to the landing command when a claimed Plan reached final
preparation, `-ApprovedEngineCommit '<approved-commit>'
-EngineApprovalReviewResultFile 'Temp/finalize-approval-review-result.json'` to
the Coretide `-Land` command when an engine commit lands too,
`-RequireExportOutputsRewritten` to the candidate-commit command
when the rules below call for the regeneration check,
`-CommitMessageFile '<message-file>'` to the approval-preparation
command when the rules below call for the message override,
`-VerifiedCandidateCommit '<reviewed-commit>' -VerifiedCandidateTree
'<reviewed-tree>'` to that same approval-preparation command to prove the
reconciled session tree still equals a tree that was already reviewed,
`-SavePlanPaths '<comma-separated paths>'` to the landing and Coretide `-Land`
commands when the brief carries `Save-plan paths`, and `-LeaseSeconds`,
`-CooperatingSessionOwner`, or `-WaitSeconds` only where the rules below call
for a non-default value.
A landing claim's `-Worktree` is `'<current-worktree>'`, because landing accepts
the lease only when its recorded worktree matches the landing identity.
A recovery invocation after a crash repeats that same landing command with its
original approved arguments.

## Contracts

### Primary movement check

`Invoke-FinalizePrimaryMovementCheck.ps1` is read-only: it takes no lease and
does not change a ref, checkout, index, or worktree. It emits one fixed-shape
JSON result. The schema version is
`broken-engine-finalize-primary-movement/v3`. Its top-level fields are
`schemaVersion`, `status`, `code`, `message`, `candidate`, `tips`,
`ownedPaths`, `foreignCommits`, `changes`, and `rebuildProjects`:

- `status` is exactly `pass`, `needs-review`, `blocked`, or `error`.
- `candidate` is `{commit,tree,parent}`, with each member individually nullable.
  `tips` is `{session,livePrimary,relation}`.
- `ownedPaths` and `foreignCommits` are evidence objects `{totalCount,items}`,
  and every evidence object holds every item. `ownedPaths.items` contains the
  normalized relative POSIX paths the candidate commit changes against
  `candidate.parent`. `foreignCommits.items` contains foreign commit
  identities ordered oldest-to-newest; the aggregate changed-path manifest is
  in `changes`.
- `changes` is `{totalCount,items,overlapPaths,exportOutputPaths}`, where
  `overlapPaths` and `exportOutputPaths` are `{totalCount,items}` evidence
  objects. Each `changes.items` row has exactly `(path,status,oldMode,newMode)`,
  while `overlapPaths.items` and `exportOutputPaths.items` hold path strings.
  `overlapPaths` lists every overlapping path truthfully; `exportOutputPaths`
  lists overlap paths whose session-worktree `export-output` attribute is `set`:
  tracked export outputs.
- `rebuildProjects` is the ordinal-sorted array of game project names
  (`Get-AgentGameProjects`) the session must rebuild with the foreign changes:
  every game when `changes.items` and `ownedPaths.items` each hold a `.cpp` or
  `.h` path under `Common/`, `Engine/`, or `Projects/`, plus each game for
  which both hold a path `Test-AgentDataInputPath`
  (`.agents/scripts/AgentScriptCommon.psm1`) accepts for that game. It is
  empty when no game qualifies and on every result that exits before the
  foreign changes are read.
- Path collections are ordinal-sorted and deduplicated. Foreign commit items
  retain oldest-to-newest order, and change rows sort by the tuple
  `(path,status,oldMode,newMode)`.

The fixed terminal mapping is:

| Exit | Status | Codes | Finalizer action |
| ---: | --- | --- | --- |
| 0 | `pass` | `ok`, `primary.tree-identical` | Follow the [finalizer worker workflow](worker.md#steps) for terminal handling and the SmartGit/summary sequence. |
| 0 | `needs-review` | `primary.disjoint-needs-review` | Non-blocking movement classified by `Invoke-FinalizePrimaryMovementCheck.ps1`. Follow the [finalizer worker workflow](worker.md#steps) for terminal handling and the SmartGit/summary sequence; the Verify and land step's rule that exactly one explicit user confirmation authorizes changing primary owns primary-movement policy. The normal postconfirmation claim uses the existing 3,600-second lease and owner-token continuation. |
| 2 | `blocked` | `primary.path-overlap` | Blocking overlap classified by `Invoke-FinalizePrimaryMovementCheck.ps1`; run overlap recovery in [finalizer worker workflow](worker.md#recovery). |
| 2 | `blocked` | `candidate.session-tip-changed`, `candidate.tree-mismatch`, `candidate.parent-mismatch`, `primary.not-descendant` | Stop before SmartGit or the landing summary and return a blocker. |
| 1 | `error` | `input.invalid`, `assessment.failed` | Stop before SmartGit or the landing summary and return a blocker. |

Malformed JSON, a schema mismatch, or an exit/status mismatch is itself a
blocker. `code` and `message` are retained verbatim for the caller; no caller
reconstructs the assessment from Git output.

- `Invoke-FinalizeCandidateCommit.ps1` stages only the authorized caller
  paths, preserves disjoint state, and accepts an owned path whose index and
  worktree copies merely differ, landing its on-disk bytes and re-staging them;
  an owned path left unmerged (a conflict stage in the index) still blocks with
  `git.owned-path-mixed-state` and a message naming the remedy.
  `-OwnedPathsFile` names a `Temp/` file the worker writes, BOM-less UTF-8 with
  each repository-relative path followed by one LF, holding the session's full
  caller-owned landing set, never a hand-trimmed subset: an entry with nothing
  to stage — one the expected-tip tree and the worktree both lack, because it
  was already committed as a deletion or was created and deleted within the
  session — is a satisfied no-op, so a re-preparation dispatch passes the same
  set unchanged. A mistyped entry is not rejected here;
  `Invoke-FinalizeApprovalPreparation.ps1` blocks it with `git.session-dirty`
  only when its intended file has a pending change, which then stays
  uncommitted. With `-RequireExportOutputsRewritten`, a landing-set path whose
  `export-output` attribute, read by Git's attribute lookup in the session
  worktree, is `set` but which is unchanged between `<baseline>` and the
  candidate tree blocks with `candidate.export-output-not-regenerated`, naming
  every such path, before any ref, index, or worktree change; without the
  switch no such check runs.
- `Invoke-FinalizeCandidateCommit.ps1` never advances primary. Its result is
  `broken-engine-finalize-candidate/v5`, carrying only the candidate.
- `Invoke-CodeQualityMetricsHistory.ps1 -Mode Generate` uses the exact
  `RepositoryRoot,BaseCommit,OutputDirectory` interface and
  writes only `CodeQualityMetricsHistory.jsonl`,
  `CodeQualityMetricsHistory.svg`, and `CodeQualityMetricsHistoryOverlay.svg`
  into that directory. Production reads history
  bytes from the supplied immutable BaseCommit; it never uses a working-tree
  JSONL suffix. The producer alone decides which rows it appends and what they
  contain.
- `Invoke-FinalizeApprovalPreparation.ps1` squashes the session work to
  one commit whose parent is the session's merge-base with primary, and never
  requires the session to already contain the live primary tip. Overlap
  recovery from the primary-movement check ([`worker.md`](worker.md#recovery))
  runs exactly `git rebase <tips.livePrimary>` from the session worktree root
  with the triggering result's immutable `tips.livePrimary` SHA, verifies the
  freshly resolved live primary tip still descends from `tips.livePrimary`
  (`git merge-base --is-ancestor <tips.livePrimary> <resolved-primary-tip>`,
  blocking instead of re-invoking if not), then re-invokes this script with
  `-ExpectedCurrentTip` re-resolved to the rebased tip, `-ExpectedPrimaryTip`
  set to that resolved live primary tip (keeping `candidate.parent` at
  `tips.livePrimary` so the step-4 recheck classifies any later advance), and
  any `-VerifiedCandidateCommit`/`-VerifiedCandidateTree` pair re-resolved to
  that rebased tip and its tree, other arguments unchanged. Carrying the
  pre-rebase pair forward instead blocks such a recovery with
  `candidate.tree-changed`, because the rebased tree also holds the foreign
  commits' content; the pre-rebase tree is no longer what anyone is landing.
  That rebase also invalidates any `<baseline>` already resolved for
  `Invoke-FinalizeCandidateCommit.ps1`, which `## Invocation` requires
  re-resolving. It returns the only landing commit sent to verification. That
  commit inherits the oldest session commit's message unless the optional
  `-CommitMessageFile` supplies an existing non-empty file whose text replaces
  it; the override also rebuilds the commit when the session range holds a
  single commit, so a candidate that gained content after creation can be
  re-messaged to describe it. The optional `-VerifiedCandidateCommit` and
  `-VerifiedCandidateTree` pair is supplied together or not at all; each must be
  a lowercase 40-character object ID naming an existing commit and that same
  commit's own tree; supplying one alone, a malformed ID, a missing commit, or a
  tree that is not that commit's tree fails with exit 1, `input.invalid`. When
  supplied, the script compares the reconciled session tip's tree against
  `-VerifiedCandidateTree` before squashing and blocks with exit 2,
  `candidate.tree-changed`, when they differ. The result's `verifiedCandidate`
  block reports `supplied`, true when the pair was passed, and `matched`, true
  once the comparison passed; a run omitting the pair reports both as false and
  performs no comparison.
- `Invoke-FinalizeLockClaim.ps1` makes one blocking lease claim —
  WorktreeCli owns the bounded wait and the guarded expiry recovery — and
  separately performs standalone release through `-Release` with the held
  lease's owner token.
  A claim emits its single result only when that wait resolves, so under
  contention it legitimately blocks for the full `-WaitSeconds` bound — 300
  seconds by default. Run every claim invocation, with or without
  `-LandingOwner`, under a host command timeout comfortably above that bound:
  at least 360,000 ms for the default, scaled up correspondingly for a longer
  `-WaitSeconds`. A contention result that arrives after that bound still
  reports `attempts: 1` and `retryAfterMilliseconds` equal to the poll
  interval; neither field records elapsed time, so judge whether the wait
  happened by wall-clock, never by those fields. `-Release` never enters the
  wait and is exempt. That timeout is a setting on the shell tool or runner,
  never text appended to the canonical command, which stays byte-identical. A
  host kill returns no structured result while the surviving child can still
  claim the lease: without `-LandingOwner` the minted owner token dies with
  that result, orphaning the lease under a token nobody holds and blocking
  every later claim until natural expiry, while a claim that supplied
  `-LandingOwner` still knows its token and releases the orphaned lease with
  `-Release`.
  The post-confirmation landing claim uses the landing lease
  duration — `-LeaseSeconds 3600`, its default, so omitting the parameter is
  correct; a refresh keeps a lease's original duration, so landing refuses to
  continue a shorter one. Live contention is retryable; only validated expiry
  recovers through WorktreeCli's compare-and-swap against the recorded owner,
  run only when no registered worktree has a Git operation in progress;
  unverifiable state requires user authority and is never overridden.

### Approval review receipt

`Show-FinalizeApprovalReview.ps1` emits one JSON line
(`broken-engine-finalize-approval-review/v2`) carrying `schemaVersion`,
`status`, `code`, `message`, `approvedTip`, `reviewedRepository`,
`reviewedPatchId`, `reviewedChanges`, `executable`, `arguments`,
`manualCommand`, and `processId`. `approvedTip` is the expanded 40-character
reviewed commit; `reviewedRepository`, `reviewedPatchId`, and `reviewedChanges`
bind the receipt to the primary repository and reviewed diff. Landing reads
those fields and `status` from `-ApprovalReviewResultFile`.

The default call reports `opened` when SmartGit starts. `-HandoffOnly` checks
for a normal launcher exit within its deadline and a surviving SmartGit process
that matched the resolved executable and Windows session before launch. A cold
start, timeout, or unconfirmed handoff reports `failed`. For `unavailable` or
`failed`, provide the receipt's `message` and exact `manualCommand` for desktop
PowerShell from the session worktree root. Reuse the review if it is already open
for the candidate. Treat the desktop command as pending until its result is known.

When the review returns `internal.error` because the agent host denied access
to the supplied primary worktree before launch, first request the CLI's
official per-command host execution under its normal approval policy, falling
back to the filled-in [invocation](#invocation) for the user to run in
interactive desktop PowerShell if host execution is unavailable or provides
no verified launch attempt. Keep `-HandoffOnly` for the host retry unless
durable interactive launch is verified in that context. Omit it for desktop.
Run either retry from the session worktree root with the same primary worktree,
exact approved tip, and receipt redirection. Collect the exit code and receipt.
Continue after exit 0 and a receipt that satisfies the gate below. A user
decline of the operation, invalid input, or any other internal error blocks the
summary.

The review outcome stays non-blocking — `opened`, `unavailable`, and `failed`
all satisfy the gate, because only an attempted launch is required, not a
successful one. An `error` status does not satisfy it.
`Test-FinalizeApprovalReviewReceipt`
(`.agents/scripts/FinalizeWorkflowCommon.psm1`) owns the `v2` schema and
repository/commit/patch-identity checks, blocking with `approval-review.missing`
(absent or invalid `v2` receipt), `approval-review.candidate-mismatch`
(repository or diff identity mismatch), or `approval-review.not-launched` (no
attempted launch). All three are exit 2, `blocked`, `terminal`, and happen
before the landing changes anything on primary. The landing lease claimed after
confirmation is already live, and the worker releases it with `-Release` exactly
as for any other blocked landing. `Invoke-FinalizeCoretide.ps1 -Land` applies
the same gate to the Coretide receipt and, when the engine pair is passed, to
the engine receipt.

During recovery ([`SKILL.md`](../SKILL.md#landing-confirmation)), a
non-meaning-change rebase reuses the `v2` receipt only when
`Test-FinalizeApprovalReviewReceipt` passes; a genuine meaning change reruns the
review and overwrites the artifact.

### Landing and recovery

- `Invoke-FinalizeLanding.ps1` exclusively advances primary by compare-and-swap
  under the landing lock, rolls back on postcondition failure, and releases the
  lock. Before it registers the session, scans recovery, or claims or refreshes
  any lock itself, it enforces the
  [approval review receipt](#approval-review-receipt) contract on the receipt
  named by `-ApprovalReviewResultFile`. Its guarded primary checkout — the
  advance to the candidate and the rollback restore alike — waits out a foreign
  `.git/index.lock` on the primary repository, re-running the same checkout
  every 500 milliseconds while git reports that lock. That waiting is bounded by
  the `-IndexLockWaitSeconds` budget across the whole invocation, and every
  sleep pays for one more attempt, so a lock clearing right at the bound still
  lands; only when that last attempt still reports the lock does the run return
  the truthful terminal `git.rollback-failed` result, and it never reports a
  landed commit or tree it did not verify. A run that waited reports one
  `git.index-lock-wait` diagnostic naming the seconds spent, on a landed result
  as well as a failed one. Allow a landing invocation on the default budget a
  command timeout of up to 28 minutes; its worst case is about 23 minutes — the
  omitted-token route's 300-second lock-claim wait, this index-lock budget at
  its `-IndexLockWaitSeconds` default, the cleanup worktree wait bounded by
  `$script:CleanupWorktreeWaitSeconds`, and the landing's own Git work, plus
  about 2 minutes (unvalidated) for its at most one history commit Snapshot
  (when one is taken is in
  [`HistoryContract.md`](../../code-quality-metrics/references/HistoryContract.md)
  `## Source table and decision`) — so a caller raising that budget must raise
  its host timeout by the same amount. A caller whose host's foreground command
  limit is shorter than that timeout runs the landing invocation in the
  background and awaits its completion. Pass the post-confirmation claim's owner
  token as `-OwnerToken` so landing continues under that same lease, which it
  accepts only as a same-actor continuation under the `worker.md`
  `## Bundled scripts` ownership rule, preserving the raw `$SessionLabel`.
  Without `-OwnerToken`, it derives `$SessionLabel/landing`, first inspects the
  lock, and adopts a live owner only when that exact derived session and the
  same canonical worktree match and the recorded integer lease duration is at
  least the 3600-second landing duration; it immediately refreshes a matching
  retained lease before proceeding, preserving ownership across a possible
  rebase; otherwise it mints its own token through WorktreeCli `lock token` and
  claims under the derived identity. A recovery invocation applies the identity
  matching rule without the duration gate to release a live retained claim
  because it performs no rebase or advance; foreign, mismatched, and
  unverifiable claims are untouched. Under the held 3600-second lease, after any
  internal rebase, it runs Generate with the primary tip it now builds on as
  BaseCommit. Landing measures the approved source patch from the confirmed
  candidate's own parent, so a candidate whose parent is behind live primary —
  including one where the intervening commits only rewrote the three generated
  history paths — is the ordinary bounded internal rebase case rather than a
  blocked result, and `-ExpectedPrimaryTip` remains the approved primary
  ancestor used for recovery matching. The producer receives a new, absent child
  directory beneath an existing ignored `Temp` parent; it never reuses an output
  directory, and landing makes no capture decision of its own. All three
  generated files are then committed over the approved source commit through a
  temporary index as one sole-parent commit with the frozen approved metadata;
  no branch ref moves while that object is built. The final result carries the
  script's emitted `schemaVersion` and separates `approvedSource`,
  `rebasedSource`, `historyUpdate`, and `final` commit/tree fields. The reviewed
  PNG deletion remains an ordinary source change; only the three generated paths
  are allowed after confirmation. When primary advanced first it makes at most
  one internal rebase requiring a provably identical patch outside those three
  paths (`Get-FinalizePatchId`, `.agents/scripts/FinalizeWorkflowCommon.psm1`).
  Before each primary advance attempt, the one after its internal rebase
  included, it refuses, exit 2 `blocked` before any primary change and with the
  session branch on the confirmed commit, a commit `Test-ReviewRoundCoverage`
  (`.agents/scripts/SessionChangeInventory.psm1`) reports uncovered, with that
  function's code; `Invoke-FinalizeCoretide.ps1 -Land` applies the same check
  to the commit it fast-forwards.
  Report the commit from the result's `landed` block rather than `candidate`. A
  blocked result reports its `disposition` and a `lock` projection; act on
  those, never a memorized code list. A `retryable-wait`
  result may be re-invoked with the approval-bound arguments after its reported
  `retryAfterMilliseconds`. When it acquired no lock (`lock.claimed` false),
  simply re-invoke — on the caller-token route claim the landing lock anew
  through `Invoke-FinalizeLockClaim.ps1` first and pass the new owner token.
  When it acquired but did not release the lock (`lock.claimed` true,
  `lock.released` false), the claim is retained: handle it per the release
  paragraph below before claiming anew. A `recovery` or `review-round` result
  follows [`worker.md`](worker.md#recovery) `## Recovery`; a `terminal` result
  ends this landing attempt and stops without recovery (including `rebase.abort-failed`, which leaves restoration unproven
  and retains the lease). `landing.retry-exhausted` is `retryable-wait` and
  leaves the confirmed session commit restored. Blocked
  `history.overlay-invalid` means the temporary overlay tree changed something
  other than exactly the three reserved history paths; its message names the
  unexpected paths, and any reserved path the overlay failed to add. That guard
  runs before the compare-and-swap advance, so the run changed nothing on
  primary and the message is the whole evidence. A rolled-back
  `candidate.postcondition-failed` landing likewise leaves the session branch
  and worktree at the approved tip — not at the commit its own internal rebase
  produced — so re-invoking it with the original approved arguments passes
  strict sanity and needs no fresh approval preparation. Re-invoking a crashed
  landing that left primary advanced, with the original approved arguments, is
  idempotent, including against a tip its own internal rebase produced. Recovery
  walks first-parent from the primary ref back to `-ExpectedPrimaryTip` and
  accepts a commit only when it has exactly one parent, carries the frozen
  approved commit metadata, contains all three generated history paths, and its
  patch identity excluding those three paths equals the approved patch identity.
  No match is ordinary foreign primary movement, not a blocker, when the primary
  head itself does not carry the frozen metadata; a head that does carry it with
  no matching commit blocks, as do multiple matches and a primary head that does
  not descend from `-ExpectedPrimaryTip`. It never assigns indices or reruns
  historical Snapshot, never rewrites a newer primary ref, and reconciles a
  proven-stale primary checkout plus the original session branch/worktree only
  after guarded checks prove each expected state; it never overwrites a
  mismatched checkout state. After the recovery lock, guarded checkout
  reconciliation re-reads the ref and proves the expected primary and session
  checkouts before resetting them. Before resetting the session checkout, its
  branch ref must be exactly the approved source/recovered commit or a proven
  single-parent patch-equivalent; an arbitrary ancestor is never a valid reset
  target. Pass `-ReleasePlanClaim` when a claimed Plan reached final
  preparation; the script then deletes the claim best-effort. Without the switch
  it invokes no `plan` command at all.
- `Invoke-FinalizeCoretide.ps1` prints one result (`schemaVersion`, `status`,
  `code`, `message`, `disposition`, `coretideCommit`, `planClaim`,
  `residuals`; header owns status/exit, rebase, `none` idempotency,
  and which refusals are `recovery` or `review-round`). `-Prepare` `pass`
  fetches `coretideCommit` into primary Coretide moving no ref for SmartGit
  (`error` `primary.coretide-absent` if missing). `-Land` requires a live
  session/worktree `-OwnerToken` lease (`landing-lock.not-held`) and advances
  primary to and reports the verified commit; a `blocked` result's
  `disposition` takes the landing values, acted on as the bullet above states.
  Pass `-ReleasePlanClaim` only for Coretide-only Plan landings.

Release every caller-owned lease with `Invoke-FinalizeLockClaim.ps1 -Release`
before an open-ended user wait, except on `rebase.abort-failed`
([`worker.md`](worker.md#recovery)). After every landing (succeeded or failed,
supplied- or omitted-token), the lock releases once every registered worktree is
inspectable and provably free of Git operation markers, re-inspecting until
clear or `$script:CleanupWorktreeWaitSeconds` elapses. If unproven, the claim is
retained and reported, and an otherwise successful landing reports blocked
`cleanup.incomplete`: a supplied token's retained claim stays the
caller's lease, released the same way once the worktrees are provably clear; an
omitted-token claim is discoverable by a later invocation only when its derived
session and canonical worktree match, and every foreign or unverifiable claim
stays untouched until its normal expiry or external repair.

### Session fork-point repair

`.agents/scripts/Repair-SessionForkPoint.ps1` repairs one session branch whose
fork point left the primary branch's history because primary was rewritten under
it. `finalize-changes` and the `claim.session-diverged` block message of
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` are its documented
callers; for the `finalize-changes` route, the `Recovery` entry in
[`worker.md`](worker.md#recovery) owns when to run it. Its
`-Advance -Baseline <session baseline>` mode is the sync row of
`.agents/scripts/Get-ChangeWorkflowSteps.ps1`, run by an `implementer` before a
review round. It resolves the session from the worktree root it is run in,
touches no lock, lease, or primary ref, and never rebases primary.

Under `-Advance` it fast-forwards the session Coretide clone onto its upstream,
then replays the session branch from `-Baseline` onto the primary tip,
recording the tip as the session baseline once the replay finishes, even when
only the restore failed; each side runs only while behind, so a rerun resumes
at the side still behind. `rebased` and `baseline` describe the session branch:
`baseline` is the primary tip after a finished replay, else the unchanged
session baseline.

It emits one compressed JSON line whose schema version is
`broken-engine-fork-point-repair/v1`, carrying exactly `schemaVersion`,
`status`, `code`, `message`, `exitCode`, `forkPoint`, `primaryTip`, `branch`,
`baseline`, and `rebased`:

| Exit | Status | Codes | Caller action |
| ---: | --- | --- | --- |
| 0 | `pass` | `ok` | The session branch was replayed onto `primaryTip` and `baseline` was recorded as the session's new baseline; under `-Advance`, the session is current and `baseline` is its baseline. Continue. |
| 2 | `blocked` | `fork-point.not-recoverable`, `fork-point.repair-refused` | `fork-point.not-recoverable` (`rebased` false) means the resolved fork point is an ancestor of primary and no changes were made. On `fork-point.repair-refused` without `-Advance`, do not rerun the whole repair when `rebased` is true (replay already completed). Under `-Advance`, resolve a restore conflict or a stopped replay by the procedure below. Otherwise return `message` as a blocker; the JSON fields and `message` report the cause, state, and any recovery command. |
| 1 | `error` | `session.unresolved` | The session worktree could not be resolved. Return the message as a blocker. |

When repair is needed, the shared helper preserves staged, unstaged, and
untracked work in a uniquely named stash, replays session commits, and restores
local work with its index. The stash is retained on success and failure, and is
never dropped; the helper's diagnostic identifies it by SHA and names this
procedure. A failed restoration leaves the resulting state for manual
resolution and, without `-Advance`, does not publish a baseline.

Recovery procedure, by the stash SHA the diagnostic names, each command run
with `git -C <worktree>` for the worktree it names (the session worktree or its
Coretide clone):

- Git refused the index (`stash apply --index` reports conflicts in index and
  restores nothing): run `git stash apply <sha>` without `--index`; staged-only
  bytes stay in the retained entry's index parent (`<sha>^2`).
- Partial restore: resolve each conflicted path, then mark it resolved with
  `git reset -q -- <path>`, leaving the work uncommitted. An untracked path
  that primary also added keeps primary's bytes; the session's copy is in
  `<sha>^3`.
- Stopped replay (`-Advance`, a session commit conflicted): resolve, `git add`
  the paths, and finish with `git rebase --continue`; when the diagnostic names
  a stash, restore it with `git stash apply --index <sha>`, following the
  bullet above that matches any failure; then record the result's `primaryTip`
  with
  `git config --worktree --replace-all brokenengine.session.baseline <tip>`,
  and report it as `baseline` without rerunning `-Advance`.

The sync's `implementer` resolves each conflict under the
`Reconciliation conflict` bullet of [`worker.md`](worker.md#recovery), reading
its `changes.exportOutputPaths` as the paths whose `export-output` attribute is
set and its `tips.livePrimary` as the tip synced onto. Where that bullet aborts
to a blocker, it aborts a stopped replay with `git rebase --abort` and restores
any stash as above, or, after a restore conflict, returns blocked with the
stash retained.
