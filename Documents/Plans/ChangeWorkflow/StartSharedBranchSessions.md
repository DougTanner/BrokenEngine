<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T18:09:21.683Z","dependsOn":[],"tier":3} -->
# Start Sessions on Shared Branches

## Context

Several sessions should be able to share one pushed `shared/<name>` branch
instead of landing on main. WorktreeCli already claims Plans for such a session,
but no script can start one on purpose, reset it, sync it, or claim for it. This
Plan adds that. It is the second of five; the approved design is
`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/Design.txt`. Read
`## Decisions`, `## Target branch`, `## Starting a session`,
`## Plans and claims`, `## Invariants`, and `## Lesson from the reviews` there.

What stands in the way today:

- `Get-AgentWorktreeSessionContext`
  (`.agents/scripts/AgentWorktreeSession.psm1`) reads the target's tip from
  `refs/heads/<branch>`, and uses the same ref for `--fork-point`. A shared
  branch has no local branch.
- `.agents/scripts/Repair-SessionForkPoint.ps1` and `Test-TipsAdvancedSinceSync`
  in `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` name
  `refs/heads/` themselves.
- `.agents/scripts/Start-AgentWorktreeSession.ps1` can only target the branch
  open in the primary checkout.
- Nothing fetches the shared branch before its tip is read.

Three messages of the claim script are wrong or incomplete for a shared session:

- `Read-UnclaimCode` says that "this computer's next claim in that repository
  tries to remove a leftover marker". Only a main session's claim does that. The
  same text serves the release for a takeover and the release of a claim made
  just before the tips moved, so correcting it once covers all three sites.
- The branch for `landing-in-progress` after `plan claim-next`, and the two
  checks of the wait budget at the top of the retry loop, describe only the
  landing lock. For a shared session the cause is usually a moved branch, and
  WorktreeCli says so in `message`. The script drops that text.
- The same `message` can end with "the remote claim ref was not deleted" and the
  reason. The script retries and loses it, although that marker keeps the Plan
  held for other computers.

The list script drops such text too. When `plan list` fails,
`.agents/skills/next-plan/scripts/Get-NextPlanList.ps1` (line 24) reports only
"WorktreeCli plan list failed:" and the code. WorktreeCli's `RunList`
(`Tools/WorktreeCli/PlanScheduler.cpp`) also returns a `message`: for a shared
target whose pushed main is unknown it holds the remedy, and for a private
project with no initial commit it names the project and the cause.

`.agents/skills/next-plan/scripts/Defer-NextPlan.ps1` needs no change: it
already reports `remoteFailure`, and its early exit without a claim skips
nothing, because `plan unclaim` without a claim uses no network in any session.

## Unresolved decisions

**May a trial push run against the real remote?** The user approved the design
but not this push, because it publishes a branch. It needs an explicit yes from
the user; approving this Plan is not that yes. It must be answered, and after a
yes the trial must have run, before this Plan's first edit.

The one unproven part of the design is whether GitHub accepts these pushes under
this repository's branch rules. The trial publishes only commits that are
already public.

- Setup: fetch `main` and `refs/heads/shared/*` from `origin`. Do not start when
  `shared/push-trial` exists. `NEW` is `refs/remotes/origin/main` and `OLD` its
  parent.
- Steps, each push with `--no-recurse-submodules`, stopping at the first result
  that differs:
  1. create `shared/push-trial` at `OLD` with an empty lease: created;
  2. push `NEW` to it: accepted, and `refs/remotes/origin/shared/push-trial`
     equals `NEW`;
  3. push `OLD` to it: refused;
  4. repeat the create: refused;
  5. delete it with `--force-with-lease=refs/heads/shared/push-trial:<NEW>`:
     deleted.
- On any other result, leave the branch as it is, report it, and return this
  Plan and the later ones for a new draft.

Options:

1. **Yes (recommended).** A surprise shows up before any script is written.
2. **No.** The first real shared branch is then the test, and a refusal there
   means reworking the scripts.

Record the user's answer, and after a yes the results, in `Design.txt`
`## Decisions`, where the last Plan reads them.

**May a shared claim replace this computer's own leftover marker?** `Design.txt`
`## Decisions` lists this rule as decided by the manager and not confirmed by
the user. WorktreeCli already follows it: in `ClaimRemotePlan`
(`Tools/WorktreeCli/PlanRemoteClaims.cpp`), a `plan claim-next` with a shared
target pushes over this computer's marker of the Plan it is claiming when no
local claim holds that Plan. This Plan is the next to rely on it, because the
claim script's new text about a leftover marker states it. The answer is needed
before this Plan's first edit.

Options:

1. **Yes, keep it (recommended).** A shared session that was killed, or a claim
   whose marker could not be deleted, does not block the next shared claim of
   that Plan on this computer. The marker is this computer's own, and no local
   claim uses it.
2. **No, only a main session removes it.** A shared session then never touches a
   marker other than that of a claim it holds. Until a main session on this
   computer claims or releases a Plan, shared sessions here cannot claim that
   Plan again. This needs a change in `Tools/WorktreeCli/`, which is out of
   scope here, so make no edit and return this Plan for a new draft.

After a yes, move the rule in `Design.txt` `## Decisions` to the list of what
the user chose.

## Design

First check, before the trial push and any edit: with the provisioned
WorktreeCli, the cases `selection` and `maintenance` of `SharedClaimCases.ps1`,
beside `Design.txt`, print only `MET` results, and the `list` line of
`selection` shows exit code 0 after `=>`. Otherwise the scheduler's correction
is not promoted yet; stop and report it. Then settle `## Unresolved decisions`.

- Put the shared-target test, the lookup of pushed main, the fetch, and
  resolving or creating a named branch into `AgentWorktreeSession.psm1`. The
  lookup follows the rule in `Design.txt` `## Target branch`, never the branch
  the primary checkout has open.
- `Get-AgentWorktreeSessionContext` gains `-Fetch` and returns
  `PrimaryReference`; the tip and the `--fork-point` lookup use that reference.
  Reset, `Get-NextPlanContext`, the list script, and the sync's `-Advance` run
  pass `-Fetch`.
- `Start-AgentWorktreeSession.ps1` gains `-TargetBranch` and
  `-CreateTargetBranch`, both refused with `-ReattachWorktree`.
- The claim script reads the tip through the context's reference. Its text about
  a leftover marker says that the next claim of a main session on this computer
  removes it, or a shared session's claim of the same Plan replaces it. The
  three wait-budget messages carry WorktreeCli's last `message` when it named a
  moved branch, and a marker that was not deleted reaches the final result
  through `$remoteReleaseFailures` even when a retry succeeds.
- The list script adds WorktreeCli's `message`, when there is one, to its own
  message about a failed `plan list`, for every target.
- `Provision-WorktreeThirdParty.ps1` names bringing main in as the way out of a
  pin mismatch on a shared target.
- `Test-AgentThirdPartyInputPath` in `.agents/scripts/AgentScriptCommon.psm1`
  holds the three roots (`ThirdParty/`, `Common/DebugDefines.h`,
  `Common/ErrorUtils.h`), the case rule, and the Markdown exclusion that
  `Get-ContextRecommendedTargets` in
  `.agents/skills/compile/scripts/Resolve-CompileContext.ps1` holds now; that
  function calls it. The landing script needs the same test.

The change is Tier 3 (`.agents/references/risk-tiers.md`): it changes session
start, reset, and claiming, which can block every other session, and spans
independently owned subsystems.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`
- `.agents/scripts/Start-AgentWorktreeSession.ps1`
- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/scripts/Provision-WorktreeThirdParty.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`
- `.agents/skills/next-plan/scripts/NextPlanWorkflowCommon.psm1`
- `.agents/skills/next-plan/scripts/Get-NextPlanList.ps1`
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/references/session-fork-point-repair.md`
- `Documents/Plans/ChangeWorkflow/DocumentSharedBranches/Design.txt`

## In scope

No edit before the user answers both questions, and none after a no to the
second. Otherwise:

- The trial push, only after the user's explicit yes, and the record of both
  answers in `Design.txt` `## Decisions`.
- `AgentWorktreeSession.psm1`: the functions named above;
  `Get-AgentWorktreeSessionContext`: `-Fetch`, `PrimaryReference`, the read of
  `$primaryTip`, and the `--fork-point` lookup.
- `Start-AgentWorktreeSession.ps1`: the two parameters, their refusals, the
  start commit and target in `$identity`, and the banner.
- `Repair-SessionForkPoint.ps1`: the context call and the `--fork-point` lookup.
- `Reset-AgentWorktree.ps1`: the context call.
- `Get-NextPlanContext`: `-Fetch` and `TargetReference`; `Get-NextPlanList.ps1`:
  its context call and its message for a failed `plan list`.
- `Invoke-NextPlanClaim.ps1`: `Test-TipsAdvancedSinceSync`, the two context
  calls, and the messages named above.
- `Provision-WorktreeThirdParty.ps1`: the pin-mismatch message.
- `Test-AgentThirdPartyInputPath` and its caller in
  `Get-ContextRecommendedTargets`.
- `session-fork-point-repair.md` `## Behavior and result`: that the replay
  target may be a shared tip. At most +30 tokens in the `instruction-size`
  check.

## Out of scope

- Landing on a shared branch, bringing main in, and review routing.
- `README.md` and every instruction that tells an agent or the user to use a
  shared branch; the last of the five Plans adds them.
- Every script that lands on main: the existing files under
  `.agents/skills/finalize-changes/scripts/` and
  `.agents/scripts/FinalizeWorkflowCommon.psm1`.
- `Tools/WorktreeCli/`, and what the compile context decides.
- Moving an existing session to another target.
- A local shared branch, a second checkout, and matching branches in private
  project repositories.
- New unit tests.

## Acceptance criteria

The fixture is `Design.txt` `## Check fixture`. Only the trial push touches the
real remote, and no check uses `/agent-harness`.

- The first check in `## Design` passes.
- The user's observed answers to both questions were on record before the first
  other edit. After a yes to the trial push, the five results are the expected
  ones and the trial branch is gone. After a yes to the marker rule,
  `Design.txt` no longer lists it as unconfirmed.
- Start, reset, reattach. `primaryA` holds one unpushed main commit, a stand-in
  for `Initialize-AgentWorktreeSession.ps1` only records the config, and the
  client arguments are `--version`:
  - an unknown name without `-CreateTargetBranch` is refused and nothing is
    pushed;
  - with it, the branch is created at pushed main without the unpushed commit;
  - creating the same name again at once, while it still equals pushed main, is
    refused because the name has a tracking ref;
  - a second session starts on it, and no local `shared/` branch exists;
  - after `primaryB` advances the branch, reset reaches the new tip, and a
    reattach keeps the target;
  - a start without a target records `main`;
  - every new worktree sits under the fixture's `home/`.
- The first three results are the same while `primaryA` has a branch open that
  tracks a remote branch older than main.
- Claim script. In a shared session behind the remote's shared tip, the script
  brings the session to that tip and claims SharedOne. When a server hook
  refuses deletes under `refs/plan-claims/` and the tips move between claim and
  check, the final message names the marker that stayed and what removes it.
  When the branch keeps moving until the wait budget ends, the message names the
  moved branch.
- In a main session, the start, reset, list, claim, and sync scripts give the
  same results as before the change, apart from the corrected marker text and
  the list script's fuller failure message, and make no extra fetch.
- By code read, the list script's failure message holds WorktreeCli's `message`
  when there is one and is unchanged when there is none.
- By code read, `Test-AgentThirdPartyInputPath` has the same three roots, case
  rule, and Markdown exclusion as the code it replaces, and every other behavior
  change sits behind the shared-target test, apart from those two message texts.
- `Invoke-StaticChecks.ps1` reports no failure.

## Notes

- Origin: the approved second part of shared branches, session scripts.
- Invariants this Plan can break: INV-1, INV-2, INV-3, and INV-5 in
  `Design.txt`.
- Without `-TargetBranch`, the launcher still records whatever branch the
  primary checkout has open, also a `shared/` one. The design leaves that as it
  is. Such a session then works like one started with the option, because the
  context reads the remote-tracking ref.
- Until the last of the five Plans lands, the option exists but no instruction
  mentions it. Do not start real shared work before then.
- Exposure: no game code, determinism, network protocol, or save data.

## Coordination

`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/` belongs to the last of
the five Plans, `DocumentSharedBranches.md`, and stays until that one is done.
