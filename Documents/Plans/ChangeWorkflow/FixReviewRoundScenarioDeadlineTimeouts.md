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
- 2026-12-01, during a `/next-plan` run with about 43 `pwsh` and `git`
  processes from other sessions running: four runner runs reported the row
  `blocked` (exit 2) with case files at `exitCode` `timeout` at varying
  `lastStep` values and no `FAIL` line, while `RoundSequenceLanding.ps1` run on
  its own passed 43/43 in about 202 seconds. One run (12 case files,
  `passCount` 262) timed out `LandingCheck.ps1`
  (`## ADV025 engine baseline advanced, Coretide-only landing agrees with the
  step script`), `RoundSequenceLanding.ps1` (`## a landing candidate whose
  message carries the last round snapshot's Coretide lines`), and
  `SessionSync.ps1` (`## a clone commit its upstream lacks stops the sync for
  the user`); another (12 case files, `passCount` 287) timed out
  `RoundSequenceLanding.ps1` (`## split save`) and `SessionSync.ps1`
  (`## a failed restore after a plain replay records the replay tip`);
  `lastStderr` was null for each.

Earlier Plans (`SplitSlowReviewRoundScenarioCaseFiles.md` in `61d384bfc` and
`InvestigateEpisodicReviewRoundScenarioSlowdown.md` in `a1bdff326`) split the
slowest case files, cut Git process starts, and added a per-repository suite
mutex in `Invoke-ReviewRoundScenarioCheck`
(`.agents/scripts/Invoke-StaticChecks.ps1`). The symptom still reproduced on
2026-12-01. Root cause, confirmed by reading the current script:

- `.agents/scripts/Invoke-StaticChecks.ps1:72` starts `$script:RunClock` when
  the runner starts, and `:79-81` set
  `$script:ReviewRoundScenarioDeadlineSeconds` to fit the host's foreground
  command limit.
- `Invoke-ReviewRoundScenarioCheck` waits for the suite mutex (name built at
  `:967-968`) with the budget left on `$script:RunClock` (`:973-974`, comment
  `:972`), then waits for each case with the budget still left on that same
  clock (`:1000-1001`). Every second spent waiting for the mutex is taken from
  the cases; a case still running at the deadline is killed and reported with
  `exitCode` `timeout` (`:1002-1003`, `:1014-1023`). Header comment `:26-35`
  documents this shared deadline.
- The case files the runner discovers (`:962-963`) each dot-source
  `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1`, which takes no
  lock, so a standalone case run loads the host alongside another session's
  locked suite run. The runner starts cases with
  `Start-Process ... -Environment @{ GIT_OPTIONAL_LOCKS = '0' }` (`:994-996`)
  and sets nothing that tells a case it runs under the runner.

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
- When a transcript review is needed, run it before /cleanup-worktrees removes
  the worktree recorded above: Codex discovery requires a registered worktree,
  and Claude or agy review requires the conversation session ID above.

## Design

The root cause is confirmed in `## Context`; no transcript review is needed.
The user directed two decisions, recorded here by the authoring agent: a
standalone case run takes the same suite lock as the runner, and the case
budget is measured from lock acquisition with the static-checks runner run in
the background (the user's Option 3), falling back to the user's Option 1 if
any supported host cannot run a command in the background and wait for it.
These decisions supersede this Plan's earlier requirement that the row finish
inside the host foreground command limit.

1. Verify host support first. For each supported agent host (Claude Code,
   Codex, Antigravity CLI; root `AGENTS.md` `## Environment`), confirm from the
   host's documentation or a direct trial that both main and a delegated
   worker can start a command in the background and wait for its exit and
   output inside the same turn (`.agents/references/subagent-handoff.md`
   `## Handoffs` forbids a worker ending its turn to await its own background
   child). Evidence known when this Plan was written: Claude Code's shell tool
   has `run_in_background` (cited in
   `.agents/skills/compile/references/runtime-data-mode.md`) and the host
   offered a wait-on-condition tool (`Monitor`) to subagents;
   `.agents/references/codex-bridge.md` step 3 documents
   Antigravity CLI `run_command` with `WaitMsBeforeAsync` and an asynchronous
   wakeup and no 600-second cap; nothing in the repository yet documents a
   Codex background command. Record each host's verdict and its source in the
   change's handoff. Then take step 2 on either result, followed by step 3
   when all three pass or step 4 when any fails.
2. Mark runner-started cases and lock standalone runs (both branches).
   - The runner adds an environment variable to each case it starts (the
     author recommends `BROKEN_ENGINE_SCENARIO_SUITE_LOCKED=1`, added to the
     existing `-Environment` table at `:995`).
   - `ScenarioCommon.ps1` acquires the suite mutex only when that variable is
     absent, and holds it until the case process exits; the operating system
     then abandons it, which every waiter already treats as acquired (the
     runner's `catch [Threading.AbandonedMutexException]` at `:974`; the
     standalone wait catches it the same way). A wait that ends without the
     lock throws a message naming lock contention and telling the caller to
     rerun.
   - The mutex name is built in one place. The author recommends one
     `AgentScriptCommon.psm1` function that takes the Git common directory and
     returns the suite lock name (and, if both callers need it, waits with the
     lock-wait limit), used by the runner and `ScenarioCommon.ps1`, which
     imports that module from `$script:Wt`. Rationale: two callers now build
     the same name, the current duplication the DRY directive allows a helper
     for.
3. Option 3 (every host passed step 1).
   - Runner: give the mutex wait its own limit, a new script-scope value in
     `Invoke-StaticChecks.ps1` (the author recommends 1800 seconds, room for
     about three queued suite runs at the case deadline), and start a fresh
     stopwatch when the lock is acquired; measure every case wait at `:1000`
     from that stopwatch against `ReviewRoundScenarioDeadlineSeconds`. Remove
     `$script:RunClock` (`:72`), which nothing else reads. Keep the existing
     lock-timeout failure entry and `blocked` status unchanged.
   - Rewrite the comments that tie the deadline to the foreground limit
     (`:26-35`, `:79-80`, `:972`) to state the separate lock-wait limit and
     the case budget measured from acquisition.
   - Instructions: rewrite the runner invocation sentence of
     `.agents/references/change-workflow.md` `#### Step 5 — Run targeted
     pre-review checks` (`:338-340`), the owning invocation, to state that the
     runner runs as a background command whose exit the caller awaits in the
     same turn, naming the host mechanism generically ("the host's
     background-execution parameter"), as
     `.agents/skills/compile/references/runtime-data-mode.md` does. At each
     other site that runs the runner with its own command —
     `.agents/skills/sweep/SKILL.md` step 9 and step 11's
     `Invoke-Sweep.ps1 -ReviewRound`, which runs the runner nested
     (`.agents/skills/sweep/scripts/Invoke-Sweep.ps1:175`), and
     `.agents/skills/update-claude-docs/references/worker.md` — keep the local
     command and add a citation of Step 5 for the background-and-wait rule
     instead of restating it. Sites that cite Step 5 without their own command
     follow it unchanged.
4. Option 1 fallback (any host failed step 1). Keep the foreground runner,
   `$script:RunClock`, and `ReviewRoundScenarioDeadlineSeconds` with its
   current value. Add one script-scope value for the time a whole suite needs,
   set by the executing session from an uncontended full-row run plus a margin
   it records. Wait for the mutex only while the time left before the deadline
   is at least that value; when the wait ends without the lock, start no case
   and report the existing lock-contention failure entry with `blocked`, never
   a case `timeout`. Rewrite `:26-35` and `:972` to match. No instruction site
   changes.
5. Update `.agents/scripts/Test-InvokeStaticChecks.ps1` only as far as the
   change breaks it, and add one stub-case assertion that a runner-started case
   sees the marker variable (the stub prints `FAIL:` without it). Bump the
   result `schemaVersion` only if the result document's shape changes.

## Critical files

- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/scripts/Test-InvokeStaticChecks.ps1`
- `.agents/references/change-workflow.md`
- `.agents/skills/sweep/SKILL.md`
- `.agents/skills/update-claude-docs/references/worker.md`

## In scope

- The host-support verification of Design step 1 and its recorded verdicts.
- `Invoke-StaticChecks.ps1`: header comment `:26-35`, `$script:RunClock`
  (`:72`), the deadline value and its comment (`:79-81`), a new lock-wait or
  suite-time value, and `Invoke-ReviewRoundScenarioCheck`'s lock and case-wait
  code (`:965-1048`), including the case `-Environment` table.
- `ScenarioCommon.ps1`: the shared setup at the top of the file (before
  `New-ScratchRepo`), only to add the marked/unmarked lock acquisition.
- One `AgentScriptCommon.psm1` function for the suite lock name (and wait),
  if the executing session follows that recommendation.
- `Test-InvokeStaticChecks.ps1`: the marker stub case and any fix the change
  forces.
- Option 3 only: the Step 5 invocation sentence and the Step 5 citations at
  the other sites Design step 3 lists.

## Out of scope

- The landed change the session produced.
- Case file bodies other than their `ScenarioCommon.ps1` dot-source line,
  scenario speed, and splitting case files.
- The other static-check rows, the result document's other fields, and the
  runner's exit codes.
- `Invoke-Sweep.ps1` behavior (the sweep's static-check failure
  classification belongs to another Plan); only `/sweep` `SKILL.md` text
  changes, under Option 3.
- Sites that cite Step 5 without their own command, and Plans' acceptance
  criteria that cite it.
- The AgentTools bootstrap mutex and WorktreeCli locks.
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 3 — trigger: coordination that can block other sessions. The suite mutex
gates every session's `review-round-scenarios` row, so a marker or lock
mistake (a runner-started case waiting on its own parent) blocks every
session's static checks and therefore landing; the change also spans
independently owned skills (Change Workflow, `/sweep`, `/update-claude-docs`).
Exposure: Change Workflow scripts and instructions only, through a
cross-worktree named mutex that every session's static-checks run and
standalone scenario run share; no determinism/CRC, serialization, `.pack`,
replay, wire, affinity, shader, or build exposure. Never embed transcript
paths or home paths.

## Acceptance criteria

- The change's handoff records a support verdict with its source for each of
  Claude Code, Codex, and Antigravity CLI, and the change implements Option 3
  only when all three pass, otherwise Option 1.
- Using a shared 40-character fixture `-Baseline` SHA whose diff to the working
  tree includes a path matched by `Test-ReviewRoundScenarioTriggerPath`
  (`.agents/scripts/Invoke-StaticChecks.ps1`, for example
  `git rev-parse "$(git log -n 1 --format=%H -- .agents/scripts/ReviewRoundScenarios/)~1"`),
  the same contended `Invoke-StaticChecks.ps1 -IncludeUntracked` scenario
  (waiting behind another concurrent `review-round-scenarios` suite run)
  reports `review-round-scenarios` with `triggered=true` on both runs: before
  the fix it reproduces a case `timeout` (`status=blocked`); after the fix it
  reports no case `timeout` entry.
- A full runner run on an uncontended host reports `review-round-scenarios`
  `pass` (runner-started cases do not wait on their parent's lock).
- A standalone case run (for example
  `pwsh -NoProfile -NonInteractive -File .agents/scripts/ReviewRoundScenarios/ReviewRowsRemovals.ps1 -ScratchRoot '<empty Temp/ directory>'`)
  started while a runner's row holds the lock prints its first heading only
  after that row finishes; a runner started while a standalone case run holds
  the lock starts no case until that run exits.
- Option 3: a separate process acquires the suite mutex before the runner
  starts and releases it only after the runner has been observed waiting on
  the mutex for longer than `ReviewRoundScenarioDeadlineSeconds` but shorter
  than the lock-wait limit, both measured from the observed start of the
  runner's lock wait, so the old shared deadline would expire during the wait;
  the runner exits only after that release and reports
  `review-round-scenarios` `pass` with every case run and no `timeout` entry
  on an otherwise quiet host, showing the lock wait left the full case budget.
  With the mutex held past the lock-wait limit, the row
  reports `blocked` with the lock entry and no case started. The Step 5
  invocation states the background-and-wait rule, and every other site Design
  step 3 lists cites it.
- Option 1: with the mutex acquired by a separate process before the runner
  starts and held until less than the suite time remains before
  `ReviewRoundScenarioDeadlineSeconds`, the row reports `blocked` with the
  lock entry, no case started, and no `timeout` entry; the runner still
  reports within the host foreground command limit documented in the
  `review-round-scenarios` header comment.
- `pwsh -NoProfile -NonInteractive -File .agents/scripts/Test-InvokeStaticChecks.ps1`
  prints `PASS: Test-InvokeStaticChecks.ps1`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it (in the
  background under Option 3), reports every row the change triggers passing,
  including `review-round-scenarios`.

## Notes

Line numbers are at commit `f41bcd14e72e7ed485071896d9ce7b218d5f98f7`. No
`/agent-harness` setup applies; the supplied evidence records the observing
runs only as static-checks runner invocations with `-IncludeUntracked` under
other sessions' load. A Plan that classifies the sweep's static-check failures
edits `Invoke-Sweep.ps1` near its runner call, and a Plan that adds a
`SessionSync.ps1` case touches a case file; both overlaps are minor, so
whichever lands second applies its edit where the text then lives.
