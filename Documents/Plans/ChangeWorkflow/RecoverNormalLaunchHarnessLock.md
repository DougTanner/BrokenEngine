<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-30T15:40:14.206Z","dependsOn":[],"tier":2} -->
# Free a harness lock left by a killed normal launch claim

## Context

A launch for the user claims the harness lock under the label `normal-launch`
(`.agents/skills/agent-harness/references/launch.md` `## Normal launch`). When
that claim, or the run that made it, is killed before the lock is released, the
lock stays held and nothing in the session that left it frees it. This was found
by a plan review reading the code; no run has recorded it happening.

The cause is confirmed in the code. The label is left out in four places:

- `Stop-AgentHarnessOrphanClaimProcesses` in
  `.agents/scripts/AgentScriptCommon.psm1` (line 1195) skips claim scripts with
  that label.
- `Resolve-AgentHarnessRecoveryHolder` in the same file (lines 1263-1265)
  returns `early-exit` for a holder with that label, before it looks at the
  holder's recorded agent CLI process.
- `.agents/skills/agent-harness/references/worker.md`
  `#### Release-only recovery` (lines 730-731) states the same rule.
- The wait loop of `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
  (line 384) does not offer such a stale lock of its own session for takeover.
  It ends with `claim.own-session-stranded`.

What follows from that:

- Other sessions wait for as long as the agent CLI that left the lock lives,
  because the claim script takes a stale lock over only after that process
  ended.
- The session that left the lock is refused by it. Once the heartbeat is
  `$StaleHeartbeatSeconds` old, the claim ends with
  `claim.own-session-stranded`, which `.agents/skills/agent-harness/SKILL.md`
  (lines 199-204) makes a question to the user.

The kill can hit at these moments: between a passed claim and the release in
`Invoke-NormalLaunch.ps1`, and, while a game, server, or ModelViewer is open,
in the short hold on each poll of the claim's wait loop, which claims, tests the
single-instance names, and releases (lines 340-365).

A retry of the killed claim does not help either. The claim script accepts a
lock already held under its own `-Owner` token as a claim that succeeds, and
worker step 5 has every re-invocation pass the same token. The command in
`launch.md` `## Normal launch` (line 312) passes no `-Owner`, so each retry
makes a new token and its own earlier lock refuses it.

### Why the label is left out

The code gives no reason, but Git history does. The exclusion was deliberate:

- Commit 240b94733 (2026-10-17) added release-only recovery. A normal launch
  then never released its lock, so the lock stood for the user's running game.
  Its text calls it "the never-released lock of a Normal launch from this
  worktree".
- Commit dd04e2c85 (2026-10-30) made a normal launch release the lock once both
  programs have started. It kept the exclusion, reworded to a holder "whose
  release did not run", and gave no new reason.
- Commit 3f664bc4a (2026-12-07) dropped that wording and kept the rule.
- The Plan `RecoverOwnSessionStrandedHarnessClaim.md`, deleted in commit
  6f12e8753 (2026-12-08), records an earlier automatic recovery that was backed
  out. A normal launch holder, described as the user's games, was one of the
  cases that recovery got wrong.

So the first reason no longer holds: a normal launch lock now marks a launch in
progress or one that was cut off, not a game the user is playing.

## Unresolved decisions

The exclusion was chosen on purpose, so ask the user before any edit whether to
lift it. `## Design` describes Option 1.

- **Option 1 (recommended): let recovery free it, and let a retry find its own
  lock.** Release-only recovery treats a `normal-launch` lock like any other
  when its record names an agent CLI process that is this session's own or has
  ended. The normal launch command passes `-Owner`. The takeover rules of the
  claim script do not change, so `claim.own-session-stranded` still asks the
  user when neither route applies.
- **Option 2: Option 1, and also lift the label test in the claim script.** A
  stale `normal-launch` lock of the same session and worktree then ends with
  `claim.foreign-owner` and is taken over without a question. It covers a kill
  that no recovery run follows. Its cost is a wider takeover rule: a slow normal
  launch of the same session, such as one whose commands the user runs by hand,
  can lose its lock after `$StaleHeartbeatSeconds`.
- **Option 3: keep the exclusion.** Only write its reason beside the rule in
  `worker.md`. Other sessions keep waiting in this case until the agent CLI that
  left the lock ends or the user approves a takeover.

If the user picks Option 2 or 3, adjust `## Design`, both scope sections, and
the acceptance criteria to it before implementing.

## Design

These are the author's recommendations for Option 1.

1. `Resolve-AgentHarnessRecoveryHolder`: return `early-exit` for the
   `normal-launch` label only when the record names no agent CLI process. Any
   other `normal-launch` holder goes on to the existing process test, which
   already leaves another live agent CLI's lock alone. A record without a
   process can be a claim the user runs by hand, which `launch.md` allows, and
   recovery cannot tell whether that one is still in use.
2. `Stop-AgentHarnessOrphanClaimProcesses`: skip a `normal-launch` claim script
   only when no agent CLI is found above it, for the same reason. The existing
   test already leaves scripts under another live agent CLI running. Correct the
   comment above the function.
3. `worker.md` `#### Release-only recovery`: rewrite the sentence that holds the
   rule to match, instead of adding one.
4. `launch.md` `## Normal launch`: add `-Owner '<owner token>'` to the claim
   command, with the token created and reused as worker step 5 says. Point to
   that step instead of repeating it.

Recovery does not close the user's game. Worker steps 12-14 stop only programs
whose command line carries `--agent-port`, and `Invoke-NormalLaunch.ps1` starts
both programs without it. A program that the cut-off launch had already started
stays open, and the next claim waits for it as for any open game.

## Critical files

- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/references/launch.md`

## In scope

Nothing is edited until the user picks an option. With Option 1:

- `AgentScriptCommon.psm1`: the `normal-launch` test in
  `Stop-AgentHarnessOrphanClaimProcesses` and the comment above that function,
  and the `normal-launch` test in `Resolve-AgentHarnessRecoveryHolder`.
- `worker.md` `#### Release-only recovery`: the opening paragraph.
- `launch.md` `## Normal launch`: the claim command, and the words directly
  around it that say where the token comes from.

## Out of scope

- `Invoke-HarnessClaim.ps1`, its takeover rules, `-TakeoverOwner`, and every
  result code. Only Option 2 reaches its label test.
- `Invoke-NormalLaunch.ps1`, `Invoke-HarnessRelease.ps1`, `AgentHarness.exe`,
  and the lock record.
- Worker steps 11-15, and when `SKILL.md` `## When to use` sends a release-only
  recovery.
- Letting any session free a lock whose recorded agent CLI is another live one.
- Closing a program that was started without `--agent-port`.

## Risk triggers and invariants

Tier 2: one subsystem's tool behavior, plus instruction files that change agent
behavior (`.agents/references/risk-tiers.md`).

- Recovery never frees a lock, or stops a claim script, of another live agent
  CLI or another worktree.
- Recovery never frees a `normal-launch` lock whose record names no process.
- Recovery never stops a program that has no `--agent-port`.
- Every other label is judged as before.

## Acceptance criteria

Criteria 1 and 2 need no game and no lock. Import
`./.agents/scripts/AgentScriptCommon.psm1` and
`./.agents/scripts/AgentWorktreeSession.psm1`, get `$ownAgentCli` as worker step
44 does, and call `Resolve-AgentHarnessRecoveryHolder` with
`-LockStatusExitCode 0` and a hand-written JSON record that holds `owner`,
`worktree`, and `session`.

1. **The left lock is freed.** With this worktree and the session
   `normal-launch|<own agent CLI pid>|<its start time>`, the call returns
   `recover` with the record's owner. It does the same when the session names a
   process that has ended. The unedited function returns `early-exit` for both.
2. **Other holders are left alone.** The call returns `early-exit` for a plain
   `normal-launch` session with no process, for a `normal-launch` session that
   names another live agent CLI, and for a record of another worktree. A holder
   with any other label returns the same result as before the edit.
3. **A retry finds its own lock.** A read of `launch.md` `## Normal launch`
   shows the claim command passing `-Owner`, and the lost-claim route reusing
   that token.
4. **The rule reads the same everywhere.** A read of
   `Stop-AgentHarnessOrphanClaimProcesses`, its comment, and `worker.md`
   `#### Release-only recovery` shows the condition of criterion 2 in each.

## Notes

- The line numbers are from the time of writing. The named functions and
  sections decide.
- A `normal-launch` claim script that outlived the shell or the agent CLI above
  it looks the same as one the user runs by hand, so recovery leaves it running.
  If it then gets the lock, its record names the agent CLI found when the script
  started. A later recovery run can free that lock, and other sessions can take
  it over once that agent CLI has ended and the heartbeat is stale.
