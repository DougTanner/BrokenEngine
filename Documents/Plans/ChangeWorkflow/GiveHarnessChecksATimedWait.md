<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T17:48:41.534Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/agent-harness — a check that needs a timed wait has no permitted way to wait

## Context

Three sessions recorded this symptom:

- 2026-12-23, `claude/f557aeb3-484b-4192-8843-d82f6c696923`: a criterion asked
  for a three-second wait before its last read. The PreToolUse hook refused
  `Start-Sleep` and poll loops, so the runner returned `BLOCKED` although every
  observation was as expected. A second worker was dispatched to prove the
  elapsed time from tick counts and exit records.
- 2026-12-23, `claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99`: a check had to hold
  a slider value while frames rendered. `screenshot` takes no settle-frame
  count, so the first run blocked the criterion and the second issued 120
  `screenshot` calls per hold. Repeating `screenshot` only until
  `publishedFrames` had advanced by 120 cut the holds to 7 and 10 calls; the
  skill does not describe that method.
- 2026-12-28, `claude/1416e599-a4dd-47a5-b788-cb021fd338a3`: a step asked for a
  one-second settle between a UI click and a screenshot. The hook refused
  `Start-Sleep`, the runner let 70.8 seconds elapse instead, and main added an
  elapsed-time rule to two later harness briefs.

What the current tree shows:

- `.agents/scripts/Invoke-PreToolUseHook.ps1` refuses every sleep command word
  (`$script:SleepCommands`, `Test-SleepCommand`). Its `SleepPolling` message
  points to reactive wakeup, background-task notifications, or host wait tools,
  none of which is a short fixed wait inside a runner's turn. The hook reads
  only the command text, so a sleep inside a script the command runs is allowed.
- `.agents/skills/agent-harness/SKILL.md` `## Inputs` lists `wait` as an action
  a brief's step may name, without saying how a runner performs one.
- `.agents/skills/agent-harness/references/worker.md`, in the paragraph on
  pinned baseline captures, tells the driver to sleep one fixed wall-clock
  duration before `screenshot` and says no harness command waits for rendered
  frames. It names no way to do that sleep.
- The bans on invented sleep windows elsewhere in `worker.md` cover the harness
  claim, the ping readiness wait, and a relaunch. They do not cover a wait a
  check itself asks for, and they stay correct.
- The `Wait-*.ps1` scripts in `.agents/skills/agent-harness/scripts/` each wait
  for a condition (ping, launch receipt, island scene). None is a fixed wait.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:

- Client: claude
- Conversation session ID: a7446ac7-ad8c-4ab8-8e03-ece285280184
- Worktree/branch UUID: 1416e599-a4dd-47a5-b788-cb021fd338a3
- Session branch: claude/1416e599-a4dd-47a5-b788-cb021fd338a3
- Worktree: .claude\worktrees\BrokenEngine\1416e599-a4dd-47a5-b788-cb021fd338a3
- Review target: `Documents/Plans/ChangeWorkflow/GiveHarnessChecksATimedWait.md`;
  `/next-plan-review` resolves it to the commit that added this Plan. A periodic
  Plan-history squash or a landing that deletes a similar file can make that
  lookup return an unrelated commit, so review the resolved commit only when its
  diff is limited to the session recorded above; never review an aggregate or
  multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Claude review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review target>` in bounded friction mode, with the review
target the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below. If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

The author's recommendation, open to a better finding:

- Add one small script beside the other `Wait-*.ps1` scripts that waits a
  required, bounded number of milliseconds and reports the elapsed time. The
  hook already allows it, and the reported time is the evidence a timed
  criterion needs. Keep its limit well under the host's foreground call limit.
- State in `worker.md` once how a runner performs a `wait` step: on a simulation
  tick, use `pause_at_tick`; on rendered frames, repeat `screenshot` until
  `presentation_continuity_probe` reports that `publishedFrames` has advanced
  far enough; on wall-clock time, use the script. Have the pinned-capture
  paragraph use the script for its sleep.
- Keep the hook's ban on sleep commands, which still stops hand-written poll
  loops. Change its message only if the runner would not otherwise find the
  permitted wait.

## Critical files

- `.agents/skills/agent-harness/SKILL.md`
- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/scripts/` (one new wait script)
- `.agents/scripts/Invoke-PreToolUseHook.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `SKILL.md` `## Inputs`, the sentence listing the actions a step may name
  - `worker.md`, the instructions for running a brief's steps and the
    pinned-capture paragraph that orders the fixed sleep
  - one new fixed-wait script in the skill's `scripts/` directory
  - the `SleepPolling` message text in `Invoke-PreToolUseHook.ps1`

## Out of scope

- The landed change the session produced
- Which commands the hook refuses
- The harness claim, ping, receipt, and relaunch waits and their bans on
  invented sleep windows
- New AgentHarness commands or `screenshot` parameters, and any C++
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2: scoped tool behavior plus instruction edits that change what an
agent does. Escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths.

## Acceptance criteria

- A runner following only the skill's text performs a one-second wall-clock wait
  between two harness commands: the hook does not refuse the documented command,
  and the run records an elapsed time of at least one second and under five.
  The incident entries record no exact harness commands for the original setups;
  any two harness commands serve.
- The skill states how to wait on a tick, on rendered frames, and on wall-clock
  time, and the pinned-capture paragraph names the mechanism for its sleep.
- `Start-Sleep` typed directly in a shell call is still refused.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

- Commands under `.agents/skills/agent-harness/references/command-reference.md`
  `pause_at_tick` and `presentation_continuity_probe` own the tick and
  published-frame details; cite them rather than restating them.
