<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-28T22:16:12.078Z","dependsOn":[]} -->
# Split and speed up the review-round scenario cases, one session at a time

## Context

The static-checks runner's `review-round-scenarios` row cannot reliably finish
inside its deadline. The row starts every case file under
`.agents/scripts/ReviewRoundScenarios/` except `ScenarioCommon.ps1` at once
(`Invoke-ReviewRoundScenarioCheck`,
`.agents/scripts/Invoke-StaticChecks.ps1:941-1012`) and stops any case still
running `ReviewRoundScenarioDeadlineSeconds` after the runner started: the
clock is `$script:RunClock`, started at `Invoke-StaticChecks.ps1:56`, and the
wait is cut at `:975`. A stopped case is reported as `exitCode: timeout` and
blocks the row. The deadline cannot be raised: the comment at
`Invoke-StaticChecks.ps1:63-64` sets it against the host's 600-second
foreground command limit, leaving the rest for stopping cases, removing the
scratch directory, and writing the result.

Observed behavior: the session that wrote this Plan changed review-round
scripts, and five runner runs ended with the row blocked by
`exitCode: timeout` on `ReviewRows.ps1` and `RoundSequence.ps1`, with no
`FAIL` line. It then ran the case files directly, each as the row runs it
(see `## Notes`), at the tree this Plan starts from, while it sampled the
host's total count of `pwsh` processes (every one, the case files' own and
their children included):

| Run | Mean `pwsh` processes on the host | `ReviewRows.ps1` | `RoundSequence.ps1` |
|---|---|---|---|
| All five case files at once, as the row runs them | 33.5 | 351.1 s | 421.2 s |
| The two slow files from two trees at once | 31.5 (CPU mean 15.8 %) | 604.6 s | 749.1 s |
| The two slow files from three trees at once | 37.9 | 802.4 s | 932.6 s |
| All five at once, a later run | 20.6 | 476.0 s | 539.3 s |

In the first run the other case files took 175.6 s (`LandingCheck.ps1`),
145.4 s (`SessionSync.ps1`), and 30.1 s (`SweepRound.ps1`); in the last,
247.2 s, 214.0 s, and 39.2 s. Every run passed every assertion
(`ReviewRows.ps1` 60, `RoundSequence.ps1` 58). Across runs the two slow files
stay about 1.9 and 2.2 times `LandingCheck.ps1`. One, two, and four copies of
`LandingCheck.ps1` run at once took 138 s, 166 s, and 195 s each: case files
running at once slow each other, but four finish four times the work in 1.4
times the time, so smaller files finish sooner.

Where the time goes, from one run of the five files at once with every Git
process traced (`GIT_TRACE2_EVENT`) and each step-script run timed (host mean
23.2 `pwsh`, CPU mean 11.5 %; tracing slowed `ReviewRows.ps1` to 551 s and
`RoundSequence.ps1` to 629 s; figures are for these two files in that order):

- Nearly all wall time is spent waiting on child processes (520 s and 619 s),
  mostly the 157 and 72 step-script runs.
- Starting those PowerShell children is a small part: the process launch
  itself 10 s and 2 s, the scripts' initialization and module imports a
  further 53 s and 15 s.
- The work inside them is Git calls: the files start 5,140 and 6,976 Git
  processes against 179 and 89 PowerShell processes. Change inventories take
  187 s and 256 s (187 and 190 inventories of about 15 Git calls each);
  review-round chain reads 102 s and 163 s (217 and 96 reads; one
  `git cat-file commit` per chain commit, 649 and 2,150 in all); the operation
  marker check 40 s and 19 s (85 and 38 calls of seven Git calls each).
- Git's own traced run time is 146 s and 207 s of the time spent in Git
  calls; the rest of each call's cost is creating the process and the
  PowerShell code around it, which the trace does not separate further.
  Fitted over an untraced run at the row's concurrency, a Git call costs about
  46 ms of wall time and a PowerShell start about 0.42 s.

Root cause: the two slow files make more Git calls than fit in the deadline
on a loaded host, and the cost of each call rises with the number of
processes the host is starting at once — from the other case files of the
same run and from another session's run on the same host, as the two- and
three-tree rows show. Three readers make the avoidable share of those calls:

- `Read-ReviewRoundChain`
  (`.agents/scripts/SessionChangeInventory.psm1:838-897`) starts one
  `git cat-file commit` per chain commit (`:848`); this came with 623e25f30
  with no recorded reason.
- `Test-AgentWorktreeNoGitOperation`
  (`.agents/scripts/AgentWorktreeSession.psm1:87-96`) starts one
  `git rev-parse --git-path` per marker, seven per call; its callers include
  `New-ReviewRoundTree` (`.agents/scripts/ReviewRounds.psm1:59`) on every
  snapshot build. The loop dates from e571f6f11, with no recorded reason.
- `Get-SessionChangeInventory` resets the module's blob-hash table
  (`$script:BlobHashes`, `SessionChangeInventory.psm1:64`) on every call
  (`:1303`), so a step-script run that takes several inventories re-reads the
  same blobs (`Get-InventoryBlobSha256`, `:152-185`, one `git cat-file blob`
  each). The table is keyed by blob object id, whose bytes never change. The
  reset came with ac80c001e with no recorded reason.

The structure of the two slow files:

- `ReviewRows.ps1` — its header (`ReviewRows.ps1:1-2`) says each headed case
  creates its own scratch repositories. Its `#` headings sit at lines 37, 214,
  282, 302, 367, 425, and 548. Its fixture definitions are at the top
  (`Get-Chain` `:6`, `Set-Result` `:14`, `Get-Phase` `:19`,
  `New-CommentProbe` `:21`, `Test-CommentProbe` `:29`, the `$cpp` and
  `$cppEdited` texts `:34-35`) except `Invoke-RemovalCase`, defined at `:305`
  under the "Removed paths in a round scope" heading and called at `:324` and
  later, so a cut between those lines would separate a case from its fixture.
- `RoundSequence.ps1` — its header (`RoundSequence.ps1:1-4`) says the round
  snapshots, loop rules, landing gate, and Coretide snapshots parts each
  continue in the repository the previous one left, while the second
  repository (`:263`) and split save (`:344`) parts start their own. The first
  repository is built at `:9-23`; the loop helpers are at `:99-124`;
  `New-CoretideClone` is at `:295`. Counted in Git calls with the three
  readers above already reduced, the parts cost: round snapshots 333, loop
  rules (a) 860, (b) 569, (c) 630, (d) 290, (e) about 360, landing gate 726,
  second repository 105, Coretide snapshots 534, split save 27. The chained
  parts alone are 4,302 calls, 2.3 times `LandingCheck.ps1`'s 1,852, so the
  chain must be cut; rebuilding a finished review loop for a cut part costs
  about five step-script runs.

The three reader changes, prototyped on a copy of the tree, cut the Git
processes from 5,140 to 4,112 (`ReviewRows.ps1`), 6,976 to 4,434
(`RoundSequence.ps1`), and 2,063 to 1,852 (`LandingCheck.ps1`);
`RoundSequence.ps1`'s chain reads fell from 163 s to 33 s and
`ReviewRows.ps1`'s marker checks from 40 s to 8 s. Every case file printed its
earlier `PASS:` lines (one `RoundSequence.ps1` line embeds a commit id, so it
differs run to run).

## Design

The user directed both the split and the Git-call reductions ("split and
optimize"), and a Windows-global lock specific to this suite so agents in
different sessions never run it at the same time, like the landing and
client/server locks (this Plan's author records these as the user's
choices). No assertion is dropped to save time. The rest of this section is
the author's recommendation, with rationale.

### Git-call reductions

1. `Read-ReviewRoundChain`: read the walk's commits through one
   `git cat-file --batch` process opened for that walk instead of one
   `git cat-file commit` per commit. Each request is `<sha>^{commit}`, the
   peeling `git cat-file commit` applies; a reply whose type is not `commit`
   (`missing` included) returns the existing unreadable result, as a non-zero
   exit does today; the reply's content bytes, decoded as UTF-8, are the text
   the parser reads today. Close the process in a `finally` on every return.
   The tip read (`:839`), the symbolic-ref check (`:843`), the parse and every
   unreadable rule, and the Coretide `cat-file -e` checks (`:891-893`) stay as
   they are.
2. `Test-AgentWorktreeNoGitOperation`: one
   `git rev-parse --path-format=absolute` carrying one `--git-path <marker>`
   per marker, in the existing list order, replaces the seven
   `Get-AgentWorktreeGitValue` calls. A reply that is not exactly one
   non-blank line per marker throws one untagged exception naming the
   worktree, as a failed lookup does today; the first active marker in list
   order throws the existing tagged exception with its existing message. The
   marker list, the message, and the `Data['Refused']` tag stay as they are.
3. `Get-SessionChangeInventory`: remove the per-call reset at `:1303`, so the
   module-level table keeps each blob's SHA-256 for the process.
   `Save-InventoryState` and `Restore-InventoryState` (`:757-769`) still save
   and restore the same table, and the reset inside
   `Get-ReviewRoundCoverageFailure` (`:1048`) stays.

Rationale: each removes repeated Git processes without changing what the
reader returns, and together they are the largest avoidable share the trace
found.

### Split

Every resulting file follows the case-file contract in
`ScenarioCommon.ps1:1-4`; each headed case or part moves whole and in order
with its assertions and messages unchanged; each file's header names what its
cases cover and which parts continue in one repository.

4. `ReviewRows.ps1` splits at its `#` headings into three files:
   - `ReviewRows.ps1` keeps "Close routing and chain reads" and "Owed retests
     later routing must not displace" (`:37-280`);
   - new `ReviewRowsRemovals.ps1` takes "Comment-text-only predicate",
     "Removed paths in a round scope", and "Phase interleaving"
     (`:282-423`);
   - new `ReviewRowsRetests.ps1` takes "Carried retest scopes rebuilt from
     diffs" and "Acceptance rounds and check passes" (`:425-633`).

   Each file carries the fixtures its cases call: `Get-Chain` stays in
   `ReviewRows.ps1`, its only user; `New-CommentProbe`, `Test-CommentProbe`,
   and `Invoke-RemovalCase` move into `ReviewRowsRemovals.ps1`, their only
   user; `Set-Result` (all three files) and `Get-Phase` (the last two) move
   into `ScenarioCommon.ps1`. The `$cpp` and `$cppEdited` texts are defined at
   the top of each of the last two files rather than in `ScenarioCommon.ps1`,
   because `LandingCheck.ps1:174` and `SessionSync.ps1:134` assign their own
   `$cpp` after dot-sourcing it.
5. `RoundSequence.ps1` splits into three files:
   - `RoundSequence.ps1` keeps the round snapshots part (`:8-94`) and loop
     rules (a) and (b) (`:96-164`), in one repository as now;
   - new `RoundSequenceChecks.ps1` runs loop rules (c), (d), and (e)
     (`:166-205`) in a new first repository whose working tree holds the bytes
     the round snapshots part, (a), and (b) leave (`a.cpp` with (a)'s comment
     edit, joined `#define` lines, and `+ 0`; `b.cpp` at its baseline bytes;
     `doc.md` with all three paragraphs edited; `new.md`), after
     `Complete-Loop` has run that repository's loop to done with `-Landing`,
     so (c) starts, as now, after a finished loop over reviewed edits to every
     file (c) to (e) edit;
   - new `RoundSequenceLanding.ps1` runs the landing gate (`:207-261`), the
     second repository (`:263-291`), the Coretide snapshots (`:293-342`), and
     the split save (`:344-367`), in that order; the landing gate starts in a
     new first repository holding the round snapshots part's edits after
     `Complete-Loop` has run its loop to done with `-Landing`, the state its
     heading names; `New-CoretideClone` stays local, as both its users are
     here.

   `ScenarioCommon.ps1` gains the first-repository build (`:9-23`, as one
   function returning the repository and its baseline commit) and the loop
   helpers (`:99-124`), each used by two or three of these files and reading
   the calling file's `$repo` and `$common` as they do today.

Rationale: weighed as Git calls plus 9 per PowerShell start (0.42 s against
46 ms), the six files come to about 0.75 (`ReviewRows.ps1`), 0.86
(`ReviewRowsRemovals.ps1`), 0.72 (`ReviewRowsRetests.ps1`), 0.86
(`RoundSequence.ps1`), 0.73 (`RoundSequenceChecks.ps1`), and 0.77
(`RoundSequenceLanding.ps1`) of `LandingCheck.ps1`, which becomes the slowest
file. With nine files at once, at a load where `RoundSequence.ps1` took
365 s, each new file is expected at about 120-160 s and `LandingCheck.ps1` at
about 180-200 s; at the load of the 20.6-`pwsh` run above (539 s), about 1.5
times that.

If a cut part's assertions do not pass on its rebuilt state, or a resulting
file's Git calls and PowerShell starts, weighed as above, stay above
`LandingCheck.ps1`'s, stop and surface it for re-planning instead of changing
an assertion, a script under test beyond items 1-3, or the deadline.

### Suite lock

6. `Invoke-ReviewRoundScenarioCheck`, after its trigger test and before it
   creates the scratch directory, takes a named Windows mutex in the
   `Global\` namespace, named as `Invoke-AgentBootstrapLock` names its own
   (`.agents/scripts/AgentScriptCommon.psm1:292-311`):
   `Get-AgentWorktreeCliRepositoryIdentity` (`:278-290`) of the worktree's
   Git common directory (read as `.agents/scripts/Bootstrap-AgentTools.ps1:19`
   reads it), its `MutexName` plus `_ReviewRoundScenarios`, so every worktree
   of the repository shares one lock. It acquires the mutex as that function
   does, treating `AbandonedMutexException` as acquired, and releases it in a
   `finally` covering every return after the acquire, the failed scratch
   directory creation at `Invoke-StaticChecks.ps1:956-960` included, after the
   scratch directory is removed.
7. The row waits zero time for the lock (`WaitOne(0)`). When another run
   holds it, the row starts no case, creates no scratch directory, and
   returns status `blocked` with `passCount` 0 and one failure entry holding
   the lock name and a message that another session is running the
   review-round scenario cases and the runner should be rerun after it
   finishes; the runner then exits 2, as for any blocked row.
8. The runner's header paragraph on the row (`Invoke-StaticChecks.ps1:26-29`)
   gains that the row runs under the suite lock and reports `blocked` without
   waiting when another run holds it.

Rationale for the mechanism: the landing lock (WorktreeCli `lock`) and the
client/server harness lock (AgentHarness `lock --key`) are lease records
under `%LOCALAPPDATA%\BrokenEngineLocks` that stay held after a crashed
holder until expiry or a heartbeat-based steal, and the landing lock's
surface is closed to new lock domains (`Tools/WorktreeCli/AGENTS.md`
`## Executable and Commands`). The repository's PowerShell machine-wide lock
is the named `Global\` mutex, used by `Invoke-AgentBootstrapLock` and by
`Invoke-LedgerTransition`
(`.agents/scripts/WorktreeCliSessionExclusion.psm1:102-115`). Windows
abandons a mutex whose holder exits and hands it to the next taker, so a
stopped runner never leaves the suite locked, and no tool change is needed.

Rationale for not waiting: the deadline counts from runner start, and the
time between it and the host limit is already reserved for stopping cases and
cleanup, so any wait for the lock comes out of the cases' time or pushes the
run past the host limit, while a holder's run can last the whole deadline.
The existing locks end a bounded wait the same way, in a `blocked` result
the caller re-invokes (`claim.wait-timeout` in
`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`,
`landing-lock.retryable-wait` in `.agents/scripts/FinalizeWorkflowCommon.psm1`);
here the bound is zero.

### Plan citations

9. Two live Plans name `RoundSequence.ps1` as holding setup that item 5 moves
   to `RoundSequenceLanding.ps1`: the `## Notes` line of
   `Documents/Plans/ChangeWorkflow/AcceptLandedCoretideSideInSplitSavePlanLanding.md`
   (the split-save setup) and of
   `Documents/Plans/ChangeWorkflow/BindLandingCheckCoretideSideToSuppliedCandidate.md`
   (the two-repository setup). Rewrite each to name
   `RoundSequenceLanding.ps1` in the same change, for whichever of them is
   still live; if one has since added cases to `RoundSequence.ps1`, those
   cases move with the part they extend.

Suggested slices: items 1-3; items 4-5; items 6-9.

Change Workflow tier: Tier 2. Trigger: one tool's scoped behavior
(`.agents/references/risk-tiers.md` `### Risk tiers`): items 1-3 change how
the Change Workflow scripts read Git, not what they compute, carry, or trust;
the suite lock is a check inside the static-checks runner at its existing
row boundary. The lock coordinates sessions but is not build or bootstrap
coordination, so the Tier-3 trigger for coordination that can block other
sessions does not apply; it never makes another session wait, only report
`blocked`. No C++, shader, build, `.pack`, determinism or CRC, replay, wire,
or live-verification exposure.

## Critical files

- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/AgentWorktreeSession.psm1`
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1`
- `.agents/scripts/ReviewRoundScenarios/ReviewRows.ps1`
- `.agents/scripts/ReviewRoundScenarios/RoundSequence.ps1`
- new in that directory: `ReviewRowsRemovals.ps1`, `ReviewRowsRetests.ps1`,
  `RoundSequenceChecks.ps1`, `RoundSequenceLanding.ps1`
- `.agents/scripts/AgentScriptCommon.psm1` (read only: the mutex naming and
  acquisition the lock mirrors)

## In scope

- `Read-ReviewRoundChain` in `SessionChangeInventory.psm1`: reading the walk's
  commits through one `git cat-file --batch` process.
- `Test-AgentWorktreeNoGitOperation` in `AgentWorktreeSession.psm1`: looking
  up all seven marker paths in one Git call.
- `Get-SessionChangeInventory` in `SessionChangeInventory.psm1`: removing the
  per-call reset of `$script:BlobHashes`.
- Splitting `ReviewRows.ps1` and `RoundSequence.ps1` into the six files items
  4 and 5 name, including the rebuilt starting states of
  `RoundSequenceChecks.ps1` and `RoundSequenceLanding.ps1` and every resulting
  file's header comment; moving into `ScenarioCommon.ps1` only the helpers
  items 4 and 5 name.
- `Invoke-ReviewRoundScenarioCheck` in `Invoke-StaticChecks.ps1`: the suite
  lock and its blocked result, and the header paragraph on the row.
- The `## Notes` line of each of the two Plans item 9 names, while it is live.

## Out of scope

- `ReviewRoundScenarioDeadlineSeconds`, the row's trigger paths, case
  discovery, parallel start, and result fields other than the lock's failure
  entry; every other row of the runner.
- Waiting for the suite lock, and taking it when a case file is run directly
  rather than through the runner.
- Every other function of `SessionChangeInventory.psm1`, including a memo of
  the inventory's other repeated Git reads (a diff between two commits, `show`
  of a commit or a commit path, `show -s`). Measured, it would remove about a
  further 470, 1,350, and 270 Git calls from `ReviewRows.ps1`,
  `RoundSequence.ps1`, and `LandingCheck.ps1`, but it threads a cache through
  five call sites of the reader the landing gate trusts, and even with it the
  chained `RoundSequence.ps1` parts stay above `LandingCheck.ps1`, so it
  removes no cut.
- `Test-AgentWorktreeNoGitOperation`'s marker list, messages, and tag, and
  its callers; `New-ReviewRoundTree` and the rest of `ReviewRounds.psm1`;
  `Get-ChangeWorkflowSteps.ps1` and every other script the cases run.
- `LandingCheck.ps1`, `SessionSync.ps1`, and `SweepRound.ps1`.
- Adding, removing, or rewording an assertion or its message.

## Acceptance criteria

Before the first edit, record the three Git counts below. After the change,
make one traced run of the changed tree: every case file at once, as
`## Notes` describes, each with its own Git trace and record of PowerShell
starts, keeping each file's exit code, wall time (for diagnosis only), and
`PASS:` and `FAIL:` lines.

- Chain walk (item 1): in a scratch repository with edited `a.cpp` and
  `doc.md` whose review loop the step script ran to done with `-Landing` at
  Tier 2 (two closed rounds),
  `Get-ReviewRoundState -RepositoryRoot <repo> -ChainOnly` starts 6 Git
  processes before the edit, 4 of them `cat-file commit`, and 3 after, one
  `cat-file --batch` and no `cat-file commit`, still reading
  `Readable` true with 2 rounds.
- Marker check (item 2): `Test-AgentWorktreeNoGitOperation <repo>` on the
  same repository starts 7 Git processes before and 1 after, returning
  without a throw. The tagged refusal stays proven by `SessionSync.ps1`'s
  existing stopped-replay assertion; the untagged failed lookup is settled by
  a code read that a reply of any other line count throws without
  `Data['Refused']`.
- Blob hashes (item 3): with one more tracked-file edit in that repository,
  a second `Get-SessionChangeInventory` call in the same process starts no
  `cat-file blob` (2 before), both calls passing with the same entry count.
- Assertions kept: the lines of the six resulting files that hold an
  `Assert` call, each trimmed, sorted as one list, are identical to those of
  `ReviewRows.ps1` and `RoundSequence.ps1` read with `git show` at the commit
  the executing session starts from. In the traced run every case file exits
  0, no `FAIL:` line prints, and the six resulting files print 118 `PASS:`
  lines, the 60 and 58 `## Context` records; a case added to either baseline
  file after this Plan was written changes the total by the number of times
  its added assertions execute.
- Split cost, independent of host load: in the traced run, each of the six
  resulting files' Git starts plus its PowerShell starts, a PowerShell start
  weighed as `## Design`'s split rationale weighs it against a Git start,
  total no more than `LandingCheck.ps1`'s. This assumes, unproven by the
  evidence behind this Plan, that a case file's counts are the same on every
  run and that one weighed unit costs the same wall time in every file.
- Deadline: the static-checks runner, with the row triggered by this change,
  passes the `review-round-scenarios` row once with no case stopped at
  `ReviewRoundScenarioDeadlineSeconds`. A run whose row the suite lock blocks,
  or that stops a case while other work loads the host, may be rerun. Record
  the passing run's wall time, measured around the runner command, as the
  bound on the slowest case's time: the row starts every case at once and
  waits for all of them (`Invoke-StaticChecks.ps1:963`), and its result
  carries no per-case time.
- Suite lock: while a second `pwsh` process holds the mutex item 6 names, a
  runner run reports the row `blocked` without waiting or starting a case,
  with the lock's failure entry, and exits 2, leaving no
  `Temp/review-round-scenarios-*` directory. A code read settles what no
  ordinary run reaches: the acquire treats `AbandonedMutexException` as
  acquired, as `Invoke-AgentBootstrapLock` does
  (`AgentScriptCommon.psm1:301`), and the release sits in a `finally`
  covering every return after the acquire; it also confirms the zero wait.

## Notes

- Running the case files as the row does: from the worktree root, start each
  case file as
  `pwsh -NoProfile -NonInteractive -File <case file> -ScratchRoot <its own new empty directory under Temp/>`
  with `GIT_OPTIONAL_LOCKS=0`, all at once; record each process's wall time
  and exit code, and keep its `PASS:` and `FAIL:` stdout lines. For the
  traced run, also set each case file's `GIT_TRACE2_EVENT` to its own
  absolute file path, which every Git process under it inherits.
- Counting Git processes: for a single call, set `GIT_TRACE2_EVENT` to an
  absolute file path in a child `pwsh` that imports the module under test and
  make the call. In a trace, count the `"event":"start"` lines whose `sid` has
  no `/` (a `/` marks a process Git itself started); each line's `argv` names
  the command. `Read-ReviewRoundChain` is not exported; reach it through the
  exported `Get-ReviewRoundState -ChainOnly`.
- Counting PowerShell starts: count the `pwsh` processes started under each
  case file's process, from a record of process creation that names each
  process's image and parent process id and misses no process however short
  it lives (a sampled process list misses them).
- The figures in `## Context` come from the session that wrote this Plan,
  measured at the tree this Plan starts from on one Windows host; no
  acceptance criterion compares against its timings.
