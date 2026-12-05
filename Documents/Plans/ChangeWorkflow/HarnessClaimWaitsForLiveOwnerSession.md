<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T00:17:24.475Z","dependsOn":[],"tier":3} -->
# Fix: agent-harness lock takeover — a live owner session between harness runs is judged stale and taken over

## Context
- 2026-12-05, claude/ff3384b3-d498-41ac-8a79-7d1ff7d3be1b, selector
  `Invoke-HarnessClaim.ps1` for this session's pre-edit `/agent-harness`
  checks: the claim ended with exit 2 `claim.foreign-owner` against a holder
  whose session label was `multiwave-beach-harness` (another Claude worktree)
  and whose `heartbeatAt` was 2026-12-05T23:09:37Z. The runner judged the claim
  stale — heartbeat older than five minutes, the recorded claimant and heartbeat
  PIDs dead, no listener on the agent ports — and ran `lock token` plus
  `lock steal` per `.agents/skills/agent-harness/references/worker.md` steps 11
  through 15 at 23:47:08Z. The owning Claude session was still alive and busy
  (building or editing between harness runs), and it re-claimed the lock at
  2026-12-06T00:04Z under session label `beach-waves-harness`. Workaround: none;
  the takeover had already displaced the live owner.
- During the same period the user also ran the client and server themselves
  (Normal launches, no `--agent-port`), and asked whether that confused the
  judgment and whether the harness handles a user-launched game cleanly. The
  user then observed that while they were running a client of their own, an
  agent session launched a harness server.

User direction recorded by the authoring agent: when another session is using
the client/server, the claim should just wait, and the script should decide
that by itself — a claim waits for, and never takes over, a lock whose owning
session is still alive, without the agent judging staleness by hand. The user
also decided that client and server are linked: any running user-launched
(non-harness) client or server of the project stops agents from claiming or
launching either role, and the agent waits rather than failing or launching
the other role, enforced by script rather than prose.

Observed facts in the current tree:
- `Invoke-HarnessClaim.ps1` (`$StaleHeartbeatSeconds`, the wait loop after
  `$stopwatch`) waits on a foreign holder only until that holder's
  `heartbeatAt` reaches the staleness age, then ends with `claim.foreign-owner`
  so the worker may take over. Staleness is heartbeat age alone.
- `worker.md` step 11 classifies a claim stale only by heartbeat age; steps 12
  through 15 then sweep listeners on the fixed agent ports and `lock steal`.
  Nothing tests whether the owning agent session is alive. Step 10 asks the
  owner to heartbeat or release across non-harness phases longer than five
  minutes, so a live owner that builds or edits without doing either looks
  abandoned.
- `Tools/AgentHarness/HarnessLockCommands.cpp` `StampHarnessHeartbeat` writes
  `heartbeatPid` as `::GetCurrentProcessId()`, and
  `Tools/ToolCommon/CoordinationStore.cpp` writes `claimantPid` the same way:
  both are the short-lived `AgentHarness.exe` process, dead as soon as the
  `lock` command returns, so a dead claimant or heartbeat PID is no evidence
  that the owner is gone. `Tools/AgentHarness/AGENTS.md` states the executable
  never evaluates these fields and `lock steal` checks only `--expect` against
  the stored owner.
- User-launched game handling:
  - Server: the claim makes no claim while a project server started without
    `--agent-port` runs (`Get-NonAgentGameServers`, which matches only
    `$launch.ServerBaseName` processes, called from the claim wait loop), and
    `Invoke-HarnessLaunch.ps1` blocks a server launch with
    `launch.server-running` while any server runs.
  - Client: no script checks for a running client. The claim's non-agent check
    covers servers only, so a user's client never delays a claim, and
    `Invoke-HarnessLaunch.ps1` checks running processes for the server role
    only, so a server launch proceeds beside a user's client — the path the
    user observed. The client gate is prose in `references/launch.md`
    `## Launch` (enumerate clients and viewers, wait until none run). The
    native single-instance mutex permits one client per game name
    (`Engine/Source/AGENTS.md` `## Crash Reporting`), so a user's Normal client
    makes a harness client launch fail.
  - Every harness launch passes `--agent-port` (`Invoke-HarnessLaunch.ps1`,
    `Invoke-ModelViewerCapture.ps1`), so a command line without it identifies
    a user-launched process for the client as it already does for the server.
  - `worker.md` step 1 applies "`launch.md`'s single-client isolation gate",
    a description of the client/viewer instructions under `launch.md`
    `## Launch`, without a section reference.
  - `Invoke-HarnessRelease.ps1` quits only the agent ports and stops only the
    caller-supplied PIDs, so release never touches a user's processes.
  - The claim wait loop checks for a non-agent server before each lock
    attempt, and `claim.foreign-owner` follows only a lock attempt, so that
    result establishes only that no non-agent server was detected on its last
    poll; whether the user's launches otherwise influenced the runner's
    staleness judgment is not established.
- No harness setup reproduced the state; the supplied evidence records none.
  It reproduces whenever a holder session still holds the lock and stays alive
  more than five minutes without a harness command or `lock heartbeat` while
  another session claims it.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 49476d93-68e7-41ec-b37c-3facbcc6e56a
- Worktree/branch UUID: ff3384b3-d498-41ac-8a79-7d1ff7d3be1b
- Session branch: claude/ff3384b3-d498-41ac-8a79-7d1ff7d3be1b
- Worktree: .claude\worktrees\BrokenEngine\ff3384b3-d498-41ac-8a79-7d1ff7d3be1b
- Landing ref: claude/ff3384b3-d498-41ac-8a79-7d1ff7d3be1b, which survives
  exactly as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review has two cases. When
  the `Observed in an earlier session` line is present, it is that line's
  landed commit hash, with no lookup. When that line is absent, the recording
  session is the observing session, and worktree reuse moves its branch past
  its landing, so the invoker never reviews the ref itself: it resolves the ref
  to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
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

Target behavior: `Invoke-HarnessClaim.ps1` keeps waiting (re-invoked on
`claim.wait-timeout`) while the holder's owning session is alive, and reports a
holder as takeover-eligible only when the script itself has decided the owner
is gone; the worker never judges staleness by hand. Every caller-side
staleness judgment — `worker.md` step 11 and the `claim.foreign-owner` bullets
in `worker.md` step 7 and `launch.md` `## Normal launch` — instead routes on
that script result, and `Tools/AgentHarness/AGENTS.md`'s lock bullet names the
claim script, not the calling agent, as the judge. Waiting has no attempt
limit: on `claim.wait-timeout`, or any other result that means a live owner or
a user-launched game still runs, the caller re-invokes the claim, and no claim
cap, wait-timeout instruction, or early exit in `worker.md` or `launch.md`
ends the attempt.

Liveness signal, to confirm while root-causing: the claim script records a
process that lives as long as the owning agent session (for example the
session's agent CLI process, found by walking the claim script's parent chain)
in the claim it makes, and judges a foreign holder abandoned only when that
recorded process is gone, keeping the heartbeat age as a second condition.
Rationale: it is decided entirely in the skill scripts, and it stays correct
for an owner that builds or edits for a long time. Judging by the holder's
worktree still being registered, or never taking over and leaving an abandoned
lock for the user to clear, would never report an ended owner as
takeover-eligible and so fails `## Acceptance criteria`; a fix needing either
is surfaced for re-planning. Recording the process may need a field in the
lock record. The recommendation is to carry it in the existing `--session`
label or a script-side record so `AgentHarness.exe` and `Tools/ToolCommon`
stay unchanged. Every caller that compares a holder's session label — the
`worker.md` `#### Release-only recovery` `normal-launch` equality among them —
then compares only the label part the caller supplied, so a live Normal-launch
holder stays foreign to recovery. Changing the lock metadata in `AgentHarness.exe` is the
fallback, which raises the tier as `## Risk tier and invariants` states.

For user-launched games, the user's decision fixes the behavior: client and
server are linked, so any running project client or server started without
`--agent-port` makes the claim wait — it makes no claim, and releases one it
just made, exactly as it does today for such a server — whichever role the
caller intends to launch; the agent never launches the other role beside it.
The recommendation is to widen `Get-NonAgentGameServers` (and its comments) to
also match the project's client process names, so the existing claim wait loop
covers both roles with no new mechanism, and to have `Invoke-HarnessLaunch.ps1`
recheck, before launching either role, that no project client or server
without `--agent-port` runs, blocking with a new result code of its own, kept
apart from `launch.server-running` (which also reports a running harness server
the claim does not wait for), that the caller answers by releasing and
re-claiming (which waits). The `launch.md` `## Normal launch` pair start and
its pre-claim check, which today check only for a Normal server and end the
attempt, get the same client-and-server check and wait instead. ModelViewer is
a standalone application, not a project client or server (`Projects/AGENTS.md`),
so the new client-and-server checks do not cover a running ModelViewer; the
existing ModelViewer wait in `launch.md` `## Launch`, and every other existing
viewer handling, stays unchanged. `launch.md` `## Launch` then keeps only the
client prose the script checks leave to judgment, and `worker.md` step 1's
isolation-gate reference gains a direct `launch.md` `## Launch` section
reference.

## Critical files
- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
- `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1`
- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/references/launch.md`
- `Tools/AgentHarness/AGENTS.md`
- `Tools/AgentHarness/HarnessLockCommands.cpp` (only under the fallback above)

## In scope
- Root-cause investigation as `## Design` states, including whether the
  user's own client/server launches influenced the takeover judgment
- The smallest resulting fix, confined to:
  - `Invoke-HarnessClaim.ps1`: the header comment, `$StaleHeartbeatSeconds`
    and its comment, the claim wait loop, and the `claim.foreign-owner` /
    `claim.wait-timeout` results, so a claim waits while the holder's owning
    session is alive and reports takeover eligibility itself
  - `Invoke-HarnessClaim.ps1` `Get-NonAgentGameServers`, its header and wait
    loop comments, and its wait-result messages, widened so a running project
    client or server without `--agent-port` makes the claim wait
  - `Invoke-HarnessLaunch.ps1`: the running-process check before launch,
    extended so either role is blocked, under its own result code, while a
    project client or server without `--agent-port` runs
  - Every caller-side route in `.agents/skills/agent-harness/references/`
    `worker.md` and `launch.md`, and in the agent-harness scripts, that ends a
    claim or launch attempt, takes or steals the lock, or classifies a holder
    while a live owner session or a user-launched project client or server
    runs: each waits (re-claims) instead, or steals only on the claim script's
    takeover result, and no longer judges staleness by hand. Known sites, not
    an exhaustive list:
    - `worker.md` step 1's isolation-gate reference, step 5's claim cap,
      step 7's exit-`2` routing including its `claim.foreign-owner` and
      `claim.wait-timeout` bullets and wait-timeout cap text, step 10 if its
      heartbeat duty changes, and `### Ownership and takeover` steps 11
      through 15, including step 15's direct `lock steal`, which is reached
      only on a fresh claim-script takeover result
    - `worker.md`'s launch-result routing (the `launch.server-running` bullet),
      extended with the new linked-role result routed to release and re-claim
    - `worker.md` `#### Release-only recovery` and steps 43 through 46: each
      session-label comparison, so recovery still treats a live Normal-launch
      holder as foreign
    - `launch.md` `## Launch`: the blocked-launch handling prose and the
      client part of the client/viewer gate prose, reduced to what the script
      check leaves to judgment; its ModelViewer wait stays unchanged
    - `launch.md` `## Normal launch`: the pre-claim Normal-server early exit,
      the claim-result bullets including the host-timeout bullet's cap, the
      pair start's conflict check (extended from Normal servers to project
      clients and servers without `--agent-port`, releasing and re-claiming
      instead of reporting failure)
  - `Tools/AgentHarness/AGENTS.md` lock bullet: the claim script, not the
    calling agent, judges takeover eligibility
  - `HarnessLockCommands.cpp` lock metadata, only under the `## Design`
    fallback

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo
- `Tools/ToolCommon` coordination code shared with WorktreeCli
- `Invoke-HarnessRelease.ps1`, which already leaves user processes alone
- Existing ModelViewer handling, including the ModelViewer wait in `launch.md`
  `## Launch`
- Crash-report attribution in `Invoke-AgentHarnessProcessCheck.ps1`
- Engine single-instance policy (`Engine/Source/AGENTS.md` `## Crash Reporting`)
- The kill-on-close Job Object desktop-launch fallback

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: agent-harness skill scripts and
references). Escalate to Tier 3 if the fix changes `AgentHarness.exe` lock
metadata, because AgentTools candidate production and promotion is
build/bootstrap coordination that can block other sessions. Never stop or
disturb a live owner's process, a user-launched process, or an unrelated
process; a takeover from an owner the claim script judged gone still quits,
and stops only by exact PID, only the validated agent-port listeners from
that owner's worktree (`worker.md` steps 13 and 14). Never embed transcript
paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  with a holder session alive and idle longer than the staleness age without
  a heartbeat, `Invoke-HarnessClaim.ps1` keeps waiting (`claim.wait-timeout`)
  instead of returning `claim.foreign-owner`, and once that session has ended
  it reports the holder as takeover-eligible
- `worker.md` and `launch.md` answer every `claim.wait-timeout` by
  re-invoking the claim with no claim cap ending the attempt, and no longer
  direct the caller to judge a holder's staleness from `heartbeatAt`
- With a user-launched sandbox client running (no `--agent-port`),
  `Invoke-HarnessClaim.ps1` makes no claim and keeps waiting
  (`claim.wait-timeout`), including under `-ServerOnly`, so no harness server
  or client is launched beside it; the same holds with a user-launched server
- With a user-launched client or server started after a claim succeeded,
  `Invoke-HarnessLaunch.ps1` blocks a launch of either role before starting a
  process, and the `launch.md` `## Normal launch` pair start starts neither
  role
- `worker.md` step 1's isolation-gate reference cites `launch.md` `## Launch`
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes
- The heartbeat and claimant PIDs in the lock record are the transient
  `AgentHarness.exe` process, so they cannot serve as the liveness signal.
- A user-launched game that crashes during a harness run writes its crash
  report to the same default app-data and Desktop locations
  `Invoke-AgentHarnessProcessCheck.ps1` baselines, so it could be counted as
  harness crash evidence; that is a separate risk left out of this Plan.
