<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T19:54:14.414Z","dependsOn":[]} -->
# Fix: .agents/scripts/Invoke-StaticChecks.ps1 — `review-round-scenarios` cases pass the fixed deadline while other sessions run the same cases

## Context

- 2026-11-28, `claude/e94bd375-82f1-4fa1-869f-8bf4f066dd59`:
  `Invoke-StaticChecks.ps1 -IncludeUntracked` after the last review round
  reported `blocked` on repeated runs with `ReviewRows.ps1` and
  `RoundSequence.ps1` at `timeout` while two other sessions ran those cases;
  required repeated reruns and waiting for a quiet machine before landing
  preparation.
- 2026-11-28, `claude/7df2571a-c5d7-47f3-b164-7198cbe13509`:
  `Invoke-StaticChecks.ps1 -IncludeUntracked` before the first review round
  reported `blocked` on five runs with `ReviewRows.ps1` or `RoundSequence.ps1`
  at `timeout` and no `FAIL`, both also over the deadline at the baseline under
  host load; required five runs, a timing diagnosis, and a user-directed switch
  to code inspection.
- 2026-12-01, `claude/92eb189e-4947-46c0-890a-0ae05178d60d`:
  `Invoke-StaticChecks.ps1 -IncludeUntracked` in the `/create-follow-up-plans`
  worker while the `/resolve-findings` worker ran the same suite exited 2 with
  `blocked` and 9 case files at `timeout` with no `FAIL`; the worker verdict was
  unusable and main reran static checks before round 3.
- 2026-12-01, `agy/143d1c03-8e30-4d90-824d-214a883f10d2`:
  `Invoke-StaticChecks.ps1 -IncludeUntracked` before Round 2 reported
  `static-checks.blocked` with 9 of 10 `review-round-scenarios` cases timed out
  after 152 assertions passed; rerunning the same command before Round 2 passed
  all 10 cases and 265 assertions.

Earlier Plans (`SplitSlowReviewRoundScenarioCaseFiles.md` in `61d384bfc` and
`InvestigateEpisodicReviewRoundScenarioSlowdown.md` in `a1bdff326`) split the
slowest case files, cut Git process starts, and added a per-repository suite
mutex in `Invoke-ReviewRoundScenarioCheck`
(`.agents/scripts/Invoke-StaticChecks.ps1`). The symptom still reproduced on
2026-12-01. In the current script, the suite lock wait (`$lock.WaitOne`) and
the per-case `WaitForExit` loop share `$script:RunClock` against
`$script:ReviewRoundScenarioDeadlineSeconds`, so a run that waits on another
session's lock enters case execution with reduced remaining budget.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: 631a1b68-923f-4ced-bc30-c0208a8aaeca
- Worktree/branch UUID: 143d1c03-8e30-4d90-824d-214a883f10d2
- Session branch: agy/143d1c03-8e30-4d90-824d-214a883f10d2
- Worktree: .agy/worktrees/BrokenEngine/143d1c03-8e30-4d90-824d-214a883f10d2
- Landing ref: agy/143d1c03-8e30-4d90-824d-214a883f10d2
  The review ref the invoker passes to /next-plan-review has two cases. When
  the `Observed in an earlier session` line is present, it is that line's
  landed commit hash, with no lookup. When that line is absent, the recording
  session is the observing session, and worktree reuse moves its branch past
  its landing, so the invoker never reviews the ref itself: it resolves the ref
  to the commit that added this Plan using the ordered fallback below, stopping
  at the first commit that passes the attribution check: (1)
  `git log --no-renames --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`;
  (2) when `<ref>` exists and step 1 prints nothing or fails attribution,
  `git log --follow --diff-filter=AC -n 1 --format=%H <ref> -- <this plan path>`;
  (3) when `<ref>` is gone or steps 1-2 print nothing or fail attribution,
  `git log --no-renames --diff-filter=A -n 1 --format=%H -- <this plan path>`;
  (4) when step 3 prints nothing or fails attribution (for example, `<ref>`
  predates or is gone after a move),
  `git log --follow --diff-filter=AC -n 1 --format=%H -- <this plan path>`. A
  periodic Plan-history squash can make any of these commands return an
  unrelated aggregate commit, `--follow` can follow a template copy, and a
  landing that also deletes a similar file can make it return another session's
  commit, so review the result only when the commit is attributable to the
  observing session recorded above alone (its diff limited to that session's
  files); never review an aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Codex discovery requires a registered worktree, and Claude or agy review
  requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/scripts/Invoke-StaticChecks.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/scripts/Invoke-StaticChecks.ps1` (`Invoke-ReviewRoundScenarioCheck`
  and its deadline/lock-wait handling and header documentation)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria

- Using a shared 40-character fixture `-Baseline` SHA whose diff to the working
  tree includes a path matched by `Test-ReviewRoundScenarioTriggerPath`
  (`.agents/scripts/Invoke-StaticChecks.ps1`, for example
  `git rev-parse "$(git log -n 1 --format=%H -- .agents/scripts/ReviewRoundScenarios/)~1"`),
  the same contended `Invoke-StaticChecks.ps1 -IncludeUntracked` scenario
  (waiting behind another concurrent `review-round-scenarios` suite run) reports
  `review-round-scenarios` with `triggered=true` on both runs: before the fix it
  reproduces a case `timeout` (`status=blocked`), and after the fix it acquires
  the suite lock and completes all `review-round-scenarios` cases
  (`status=pass`, zero timeouts) within the host foreground command limit
  documented in `.agents/scripts/Invoke-StaticChecks.ps1`'s
  `review-round-scenarios` header comment
- The runner still enforces and reports within the host foreground command limit
  documented in `.agents/scripts/Invoke-StaticChecks.ps1`'s
  `review-round-scenarios` header comment
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
