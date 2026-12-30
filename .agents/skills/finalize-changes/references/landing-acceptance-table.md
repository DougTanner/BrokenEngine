# Landing acceptance table

Contract for the acceptance table the finalizer fills on the prepared landing
diff.

## Reviewed diff and authorization

1. Derive the reviewed diff from the read-only inventory:
   `pwsh -NoProfile -NonInteractive -File
   .agents/scripts/Get-SessionChangeInventory.ps1 -RepositoryRoot '<absolute
   repository toplevel>' -Baseline <primary-tip full SHA> -Head <session branch
   tip, or the squashed landing commit when one exists> -Landing -OutputPath
   Temp/finalize-landing-inventory.json`, adding `-SavePlanPaths '<path>','...'`
   for `Save-plan paths`, `-LandedPrivateProjectCommit '<Name>=<sha>','...'` for
   step-9 proven private project commits (`worker.md` step 9), and
   `-MappedDeferralPlanPaths '<path>','...'` when any deferred criterion or
   filed finding maps to a tracked Plan, using the root AGENTS.md
   `-Command "& '...'"` array form whenever any passes multiple values. Read
   that JSON result file. Its `landing.reviewed` rows give
   status, path, old path, and baseline/current modes for that three-dot diff,
   covering additions/deletions, renames, symlinks, and gitlinks. That list is
   diff-derived and contains no untracked file, so add the untracked files
   declared as authorized additions and reconcile each of them through
   `landing.porcelain`, never through `landing.reviewed`.
2. Reconcile the diff paths against the declared owned paths, each
   `Projects/<Project>/` group against its private project landing set. Each
   changed region must name its authorizing Plan clause or user instruction,
   and beside it every accepted review finding ID (Plan review,
   `/external-grill-plan`, or `/resolve-findings`) and every user decision (the
   `/plan-alternatives` pick, an `/external-grill-plan` decision ID, or an
   approved user delta) that prompted or chose the change, read from the
   records the brief carries. A finding ID or decision alone authorizes
   nothing. In a Plan the `## Executable Plan check` result lists in
   `updatedPlans`, that result authorizes the listed `dependsOn` names and no
   other byte. Extra, missing without a recorded no-change decision, or
   unauthorized bytes block.
3. Confirm every handoff still applies to this diff. The review-round check of
   the `-Landing` run decides whether review handoffs still apply; a later
   change invalidates any other handoff only where it changed bytes that
   handoff's result depends on; for a sync after an `/agent-harness` run, the
   reuse bullet of the Implement and propagate step in
   [`change-workflow.md`](../../../references/change-workflow.md) decides.
4. Inventory ignored/non-worktree state from the same run's `landing.porcelain`
   and `landing.submodules` rows, recording exact path, owner/persistence
   contract, evidence, and `unchanged`, `intentionally persisted`, `restored`,
   or non-passing `residual` outcome. A reviewed path reported dirty whose
   working-tree bytes match the reviewed `-Head` tree is the expected state of
   an uncommitted candidate and classifies as `intentionally persisted`. Each
   ignored `Projects/<Project>/` private project entry is a session clone whose
   changes the reviewed rows carry, and classifies as `intentionally persisted`.

The run writes only the named result file and emits one summary line on stdout.
`-Landing` requires a commit-valued `-Head` and excludes the other modes. Only
`status` `pass` is usable; any other status means the reviewed diff is
unavailable, which is a `BLOCKED` table, never a diff rebuilt inline. A
`blocked` status with an `inventory.review-round-*` code is the review-round
check (`Test-ReviewRoundCoverage` in
`.agents/scripts/SessionChangeInventory.psm1`) refusing the candidate because a
round is open or owed; main reruns the step script, whose next round covers it
(a `/sweep` run: [`/sweep`](../../sweep/SKILL.md) step 11). The code
`inventory.round-evaluation-failed` is not that refusal: the rounds could not
be evaluated at the candidate, no further round cures it, and both landing
scripts report it with the `terminal` `disposition`
([`scripts.md`](scripts.md#landing-and-recovery), which also owns the
`-MappedDeferralPlanPaths` refusal codes and dispositions). Treat
`truncated` true as unreviewed state rather than a clean inventory. A
`-Landing` run still reports the complete top-level `triggers` object like any
other run, and `planTouched` is the only trigger the `landing` object itself
adds; no part of the run ever runs or replaces the WorktreeCli `plan validate`
run required by `## Executable Plan check` below. The `landing` object also
carries `acceptanceSkeleton`: the rows this landing owes, each emitted
`BLOCKED` and named by its skill or check.

## Acceptance table

Return one row per approved criterion, invariant, visible changed behavior,
required check/review, and residual:

`criterion | decisive check | PASS | FAIL | BLOCKED | UNVERIFIED | evidence`

The `acceptanceSkeleton` rows and the review-round check decide which Review
and resolve correctness rows the diff owes; an exempt Plan still gets
`## Executable Plan check`.

On every diff — `/save-plan`-only or mixed (including post-review or
recovery-added follow-up Plans) — require `Invoke-StaticChecks.ps1` `PASS` and
run `## Executable Plan check` whenever emitted; mixed diffs also require the
passing review-round check plus the handoffs of the rounds' reviews.

Every `PASS` cites evidence read or run here, or a mandated handoff whose fields
prove the row. Narrative alone is `UNVERIFIED`. Duplicate checks name their
independent signal. The change's tier sets the exploration ceiling, per
[`../../verify-acceptance/references/worker.md`](../../verify-acceptance/references/worker.md)
`## Tier evidence ceiling`; at the landing gate Tier-1 compile evidence covers
every affected target and the Tier-2 scenario is the approved one. Only an
approved user delta may revise a retained criterion. A criterion deferred by an
approved user delta or eligible under
[`change-workflow.md`](../../../references/change-workflow.md) Review and
resolve correctness is recorded as `UNVERIFIED` with `deferred` and its tracked
Plan path as `evidence` (a missing or unverified Plan is `BLOCKED`), while every
retained criterion and check must still `PASS`. Passing
`-MappedDeferralPlanPaths` to `Get-SessionChangeInventory.ps1 -Landing` and both
landing scripts enforces tracked-Plan regular-file verification mechanically at
the landing gate; at the non-landing gate (`/verify-acceptance`), verify each
path via `git ls-tree <rev> -- <path>` (mode `100644` or `100755`) in the owning
repo using `<Head>` or `HEAD` for engine, and `<Project> head` or `HEAD` with
its repo-relative path for a private project.

Reconcile each review as:
`review | delegated/inline | findings | accepted-fixed | filed | dropped | refuted | unresolved | evidence`.
`filed` and `dropped` are the accepted findings a `-CloseRound` result of
`.agents/scripts/Get-ChangeWorkflowSteps.ps1` says to file or to leave unfixed,
a `filed` one naming its `/create-follow-up-plans` Plan path verified by the
tracked-Plan regular-file check above. Require zero unresolved accepted
findings and fix/recheck evidence.
External claims name a single checkable proposition, version/configuration,
official primary source, verdict, dependent finding, and evidence; unresolved
or undecided refutations are non-passing.

For builds, require the authoritative `broken-engine-build-result/v1`: intended
target/selection/arguments, status/exit/failure kind, complete retained log,
decisive diagnostics, and all requested targets. A game build additionally
requires the complete `/compile` handoff for that build and the envelope file
it cites, reporting success. Do not accept schema/result/exit mismatches.

Skill changes require a complete `/external-skill-creator` findings-only
validate-mode handoff with mechanical self-check, target validator exit/output,
semantic review, and no unresolved Critical or High finding.

Instruction-doc changes require a complete `/progressive-disclosure-review`
handoff with the baseline, the files checked, the findings, and no unresolved
finding.

When `/coherence-review` combined mode carries either `/external-skill-creator`
validate mode or `/progressive-disclosure-review`, its
`Apply the triggered cleanup` and `Decisive checks` rows carrying those same
required facts satisfy the typed-artifact requirement without a separate or
`Temp/` verbatim handoff file.

A missing typed artifact — `/external-skill-creator` validate mode,
`/progressive-disclosure-review`, or a build envelope — is a `BLOCKED` row,
never a `PASS`.

A `NEEDS_ACTION` typed handoff still scores its row when every finding it raised
is fixed in the reviewed diff, filed, dropped, or recorded refuted per the
review reconciliation above, and the review-round check passed. For
`/external-skill-creator` validate mode the mechanical evidence is then that
skill's documented validator runs on the reviewed tree, script runs rather than
a review.

## Executable Plan check

For the `Executable Plan check` row the landing receipt's `acceptanceSkeleton`
emits, run `pwsh -NoProfile -NonInteractive -File
.agents/scripts/Invoke-PlanSchedulerStateCheck.ps1 -RepositoryRoot '<adopted
checkout>' -LandingInventoryPath Temp/finalize-landing-inventory.json`,
requiring JSON `status: valid` and recording `notices` and `updatedPlans`. When
the landing updates `WorktreeCli`'s Plan metadata schema before promotion, pass
`-WorktreeCliExecutable Temp/AgentToolsCandidate/WorktreeCli.exe` to run the
verified candidate instead, and record the row `BLOCKED` if that candidate is
unavailable. A run that cannot execute the script or tool records the row
`BLOCKED` with the exact failure; no other evidence replaces it.

Run this check before filling the other rows. `plans.outdated-dependency` means
it removed or renamed the names `updatedPlans` lists, in the worktree and the
session clones: add those Plans to the landing set and repeat
[`worker.md`](worker.md#steps) steps 2 and 3. `plans.worktree-dirty` means it
changed nothing: return its message as a blocker.

That check also produces the `Plan files unblocked now:` handoff field: one row
per entry of the passing run's `unblockedPlans`, copied verbatim, or `none`
when empty, `none` when `landing.acceptanceSkeleton` omits
`Executable Plan check`, or
`unavailable (<row reason>)` when the emitted check fails or is `BLOCKED`.
