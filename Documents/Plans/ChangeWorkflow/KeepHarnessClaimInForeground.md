<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T16:02:22.817Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/agent-harness — the claim wait outlasts the host foreground limit

## Context

The incident key is owner `.agents/skills/agent-harness`, symptom "Harness claim
wait outlasts the host foreground limit, so the runner ends its turn while the
claim is still live". Three sessions recorded it:

- 2026-12-23, `claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac`:
  `Invoke-HarnessClaim.ps1`; the host moved both foreground claims to the
  background after 180 s, and the first returned `claim.wait-timeout` after
  484.8 s. Two interim `BLOCKED` handoffs came back before the check could
  start.
- 2026-12-23, `claude/1a1a423d-5816-4c5b-ba06-e9bac80e35be`: a claim with
  timeout 600000 moved to the background at 180 s. `worker.md` requires waiting
  in-turn but names no way to do it. The PreToolUse hook refused the PowerShell
  wait and let an equivalent Bash until/sleep loop through. Cost: one blocked
  call, one unusable Monitor lookup, one workaround.
- 2026-12-24, `claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe`: the same move after
  180 s despite a 600000 ms timeout; the hook refused a bounded `Start-Sleep`
  loop. Cost: one empty output read and one rejected command.

What the tree and the host showed when this Plan was written:

- The host still does it. On 2026-12-31 a Claude Code subagent ran a 200-second
  script in the foreground with timeout 600000. The host moved it to the
  background after 180 s, and the script then ran to its end with exit 0.
- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
  `$WaitBudgetSeconds` lets one wait run far past that point. Its comment says
  the wait stays under Claude Code's 600000 ms tool cap, which is not the limit
  that applies here.
- `.agents/skills/agent-harness/references/worker.md` step 5 tells the runner to
  give the call at least 600000 ms "so the wait is not preempted", and says the
  host moves a call to the background when it reaches its host timeout. Both are
  untrue on this host.
- The same step's bullet on lost-claim recovery says to wait in-turn for a moved
  call, each wait call bounded, but names no way to wait.
- `.agents/scripts/Invoke-PreToolUseHook.ps1` refuses sleep commands typed in a
  shell call. It allows a sleep inside a script file the call runs; a 25-second
  one passed on 2026-12-31. `worker.md` already uses that for a check's own
  `wait` step (commit `b9246c716`), but not for the claim.
- `references/launch.md` sends `Invoke-NormalLaunch.ps1`, which runs the same
  claim script, to step 5's timeout and background-wait rules.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:

- Client: claude
- Conversation session ID: a316668a-b732-4233-a511-35dc5c32ebb9
- Worktree/branch UUID: f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe
- Session branch: claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe
- Worktree: .claude\worktrees\BrokenEngine\f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe
  (already removed)
- Observed in an earlier session: the fields above are the observing session's;
  its landed commit is 8855d700c949678bb4a60a07c011ec96a8ad8162.
- Review target: pass that landed commit hash to `/next-plan-review`.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review target>` in bounded friction mode, with the review
target the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below. If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

The author's recommendation, open to a better finding:

- Lower `$WaitBudgetSeconds` so an ordinary claim call, with its provisioning
  and `--verify-data` runs, ends before the host moves it. The runner then gets
  `claim.wait-timeout` in the foreground, which step 7 already answers by
  running the claim again with no limit. This lets the script prevent the move
  instead of asking the runner to handle it.
- The current budget outlasts `$StaleHeartbeatSeconds` so that one call can
  report a dead holder. A shorter budget gives that up, but staleness is measured
  from the holder's recorded `heartbeatAt`, so a later call still reports it.
  Correct the comment that states the old reason.
- Provisioning can still make one call run long, so keep the rule for a moved
  call and name its wait there: a small script file under `Temp/` that sleeps
  for a bounded time below the host's limit, then a read of the task's output,
  repeated until the task has exited.
- Correct step 5's two untrue statements by rewriting them, not by adding text
  beside them.

The other choice is to leave the budget alone and only name the wait. It is a
smaller edit, but every contended claim would still move to the background.

## Critical files

- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/references/launch.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `Invoke-HarnessClaim.ps1`: the `$WaitBudgetSeconds` value and the comments
    that explain it
  - `worker.md` step 5: the bullets on running the claim in the foreground and
    on lost-claim recovery
  - `launch.md`: the paragraph that applies step 5's rules to
    `Invoke-NormalLaunch.ps1`, only if the step 5 edit makes it untrue

## Out of scope

- The landed change the session produced
- Which commands the PreToolUse hook refuses
- When a holder counts as stale, who may take a lock over, and the claim's
  result codes
- Long foreground calls of other skills, such as `/compile` and the Codex bridge
- `Documents/Investigations/ChangeWorkflow/ClaudeCodeWorkaroundAudit.md`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2: scoped tool behavior plus instruction edits that change what an
agent does (`.agents/references/risk-tiers.md`). Escalate if the fix changes who
may hold or take the lock, or reaches build/bootstrap coordination. Never embed
transcript paths or home paths.

- A claim never takes a lock from a live holder.
- A call that ends with `claim.wait-timeout` holds no lock.
- A runner never ends its turn while its claim still runs.

## Acceptance criteria

- With the harness lock held by another live owner, a Claude Code subagent's
  documented claim call returns `claim.wait-timeout` in the foreground, and the
  same call run again after the holder releases returns `ok`. The incident
  entries record no exact setup; any live holder of the lock serves, and no game
  launch is needed.
- Step 5 names a wait for a moved call that the PreToolUse hook allows, shown by
  running it once on a script that outlasts the host's limit.
- Step 5 and the script's comments no longer say that a 600000 ms timeout keeps
  the call in the foreground.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.
