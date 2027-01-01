# Claim, Listing, and Claim-Exit Results

Read this reference when a `/next-plan` script result needs interpreting: a
claim, a queue listing, a completion, a deferral, or a retained-work resume.
It describes the result fields the agent acts on, never script internals, and
the workflow that runs those scripts stays in [`/next-plan`](../SKILL.md).

## Session baseline and the sync object

`Get-NextPlanContext`, exported by the bundled `NextPlanWorkflowCommon.psm1`
module, resolves the authoritative primary, owner, and provisioned WorktreeCli
path, and its baseline is provisional until a claim runs. When a claim result
carries `sync`, set the session baseline to `sync.to`; otherwise keep the
current baseline. On `prepare` results only, `sync` also carries booleans
`planChanged` (whether the claimed Plan or its support folder changed in its
owning repository's fast-forward range) and `buildInputsChanged` (whether the
sync changed any engine build/data input or moved a private project clone).
The shared
[baseline rule](../../../references/subagent-reporting.md#session-baseline)
owns its later use and storage.

### Reuse, dirty-worktree, fast-forward, and integrity

A bare or exact request for the Plan this session already holds and the target
still has, when the engine and every private project clone are current at their
primary tips, returns `reused` (`nextAction: prepare`) skipping dirty-worktree
and fast-forward gates, so held-claim reuse is unaffected by a dirty worktree
while `claim.lineCount` and `claim.sections` read the working-copy Plan
(`Get-PlanSectionMetadata` fallback if absent). If either is off its primary
tip, it runs the ordinary flow below (stopping at its dirty-worktree or
divergence gate, or returning `reused` with `sync`). An exact request for
another Plan follows the mismatch result below; a partial pattern needs
tree-backed validation and unique-match resolution first. Early `reused` carries
no `sync` or `retained` and leaves the baseline unchanged. If the early lookup
is busy or unreadable, or the target tip no longer has the held Plan, the run
falls through to the ordinary flow, so a later `reused` can carry `sync`.

Any other claim run, bare or targeted, is refused with `stop-report-to-user`,
never `resume-with-flag`, when the session worktree or any private project
clone holds an uncommitted path under any Plans root (`Documents/Plans/` or
`Projects/<Project>/Documents/Plans/`; a clone path counts under its
`Projects/<Project>/` prefix); that result's `message` names those paths and
the user's options.

Two exceptions proceed and report those uncommitted paths as `retained`:

- A bare request or one for the held Plan, in the ordinary flow, when the early
  lookup reports the held claim, whatever its uncommitted paths. It targets the
  held Plan, so a claim no longer live at the primary tip ends in
  `none-available`, in `claim.plan-moved` when the fast-forward renamed the held
  Plan, in `plan-name-ambiguous` when it removed that Plan and several others
  contain the typed path, in `plan-name-not-found` when the last Plan containing
  that path disappears during the run, or in a fresh claim on that same Plan
  while it is still eligible and, for a bare request, overlaps no Plan another
  session holds — never on a different Plan. A refusal before Plan validation
  carries the held claim (with `state: existing` and `message` ending by saying
  that claim remains held) only when the target tip still has its Plan.
- An exact `-Plan` request whose every uncommitted path is under a Plans root
  and none is the requested Plan.

When a session or private project clone fast-forward during either exception
touches a retained path, the run carries the uncommitted edits through
`Repair-AgentWorktreeForkPoint`, which owns the recovery stash, unless the
claim script's `Test-CarryableOverlap` refuses the carry, which stops the run
at the dirty-worktree gate with a `claim.worktree-dirty` result whose `message`
names the touched paths.

Otherwise, `Invoke-NextPlanClaim.ps1` waits for any landing lock sharing
`$landingWaitBudgetMs` from script entry, stopping with
`claim.landing-in-progress` (`message` reports the polled `--repo` lock key,
wait cause, and live lease holder/expiry) or `claim.landing-lock-unverifiable`
(follow `message` and [`## nextAction`](#nextaction)); progress and exit
diagnostics go to `stderr` while `stdout` stays single JSON. It then
fast-forwards a behind session branch to the primary tip (reporting `sync`) and
each session private project clone to its upstream, its primary `HEAD`. A
session or clone holding any commit its target lacks cannot be fast-forwarded,
so the run stops with `claim.session-diverged` (follow its emitted `message` for
what moved); a fast-forward or carry that fails stops with
`claim.session-sync-failed`. Because selection therefore reads a tree at the
primary tip as of that invocation, `none-available` never comes from a stale
worktree; a Plan that lands on primary afterwards is picked up by the next
invocation. A `claim.session-diverged` result carries no `divergence` object:
its `message` lists every commit the session or clone holds and its target
lacks, and it may also carry the `retained` projection under `-ResumeRetained`
or for either exempt run above. For a primary branch rewritten under the
session, the session message names the repair script without `-Advance`, which
replays only the session branch
([modes](../../../references/session-fork-point-repair.md#behavior-and-result)),
so the clone message names no recovery route: a clone's commits are to be
landed.

A claim run that passes validation also carries an `integrity` object:
`totalCount` violations of the
[`Documents/Plans/AGENTS.md`](../../../../Documents/Plans/AGENTS.md)
`## Plan files` layout rules in the session tree and its private project clones,
the first few as `rule`/`path` items, and `truncated`. Any `validation`
diagnostic with code `invalid-metadata`, or any violation except
`support-orphan`, whose folder that section says how to handle, stops the run as
`claim.plans-integrity`, exit 2, with `status: blocked` and
`nextAction: stop-report-to-user`, before any Plan is claimed. Main reports
each listed item and diagnostic to the user in its next message.

## Final-refresh plan move

On `claim.plan-moved` at [the `/next-plan` steps](../SKILL.md#steps) step 6,
ask whether to claim `moved.to`. No ends the run per
[`## nextAction`](#nextaction) as no claim held. Yes reruns step 3's claim with
`-Plan '<moved.to>'`, applying
[Session baseline and the sync object](#session-baseline-and-the-sync-object)
and routing non-`prepare` results per step 3; once held, re-enter step 4 per
step 6's re-entry rule.

From step 8 on, `/implement-plan` pre-edit verification, the step script's
pre-round sync row, and `/finalize-changes` landing reconciliation handle
non-Plan drift and later primary advances.

## Reading the queue listing

`Get-NextPlanList.ps1` reports a bounded projection: per-state counts across all
rows, then — hiding other-CLI Plans — the first Plans in selection order
([`Documents/Plans/AGENTS.md`](../../../../Documents/Plans/AGENTS.md)
`## Git-backed scheduler`; `-Top` default) as `path`/`state` rows, with optional
`agentCli`, `priority` (when `RunList` in `Tools/WorktreeCli/PlanScheduler.cpp`
emits it), `priorityFrom` (the Plan whose number a prerequisite carries),
`blockedBy` on a blocked row, `diagnostic` on an excluded one, and, on any row
with a live claim, the `claim` that `Tools/WorktreeCli/AGENTS.md`
`## Executable and Commands` defines for `plan list`. It deliberately takes its
rows from the session worktree's own tree and never moves it, so a Plan landed
on primary after this session started gets a row only after the claim script
fast-forwards the session, though a `priorityFrom` can already name it. Its
eligible and claimed states are likewise an unguarded snapshot of this
computer's claims only, so a claim run without `-Plan` can skip Plans listed as
eligible. It gives no reason for one that another session or computer holds or
the remote changed, but its `message` names one that overlaps a Plan another
session holds: their `## Critical files` and `## In scope` name at least
`$overlapFileCutoff` of the same existing files. It compares only claims
WorktreeCli `plan list` shows, so none on a Plan the session's tree lacks, like
one only on a shared branch.

An exact `Documents/Plans/...` or `Projects/<Project>/Documents/Plans/...` path
that is absent, blocked, excluded, claimed by another session or computer, or
changed or deleted on the remote yields `none-available`, but an absent
`Documents/Plans/...` path first gets the partial match of
[`../SKILL.md`](../SKILL.md#inputs) `## Inputs` unless `-UserAuthorizedTakeover`
or `-AllowAgentCliMismatch` is passed. The message names the cause: blocked
results list at most 10 sorted prerequisite paths and an omitted count, excluded
results carry the matching row or Plan diagnostic (plus `agentCliLock` when
CLI-locked), and results claimed on this computer carry the `holder` object
(`session`, `worktree`). An exact or held Plan that the run's own fast-forward
renamed instead yields `claim.plan-moved`, exit 2, with `status: blocked` and
`nextAction: stop-report-to-user`, carrying the `moved` object (`from`, `to`)
and a `message` naming the new path, and proves no claim is held. A
`-UserAuthorizedTakeover` rerun of a claimed result
([claim-exceptions.md](claim-exceptions.md) `## Takeover`) claims the Plan
unless it is also CLI-locked (`## Agent CLI override` there) or another
computer's claim fails the **Takeover** rule in
[`Tools/WorktreeCli/AGENTS.md`](../../../../Tools/WorktreeCli/AGENTS.md)
`### Remote claim refs`. Its `holder` names any session it released; a release
WorktreeCli refuses stops with `claim.takeover-failed` and
`stop-report-to-user`, still carrying `holder`. Because the listing is a later
snapshot, an eligible or otherwise unclassifiable result instead directs a
retry. A run without `-Plan` skips this diagnosis unless it targeted its held
Plan and that claim ended. It then ends with that Plan's result when the Plan
was renamed, when uncommitted work remains, or when an agent CLI lock, the
remote, or an overlap keeps the Plan from being claimed again; otherwise it
selects another Plan. A partial pattern matching several validated executable
Plans yields `plan-name-ambiguous`; the matching Plan paths are in its
`candidates` array.

If an exact or resolved request differs from the Plan the session already holds,
or an `-Among` list omits that Plan, the claim result is `claim.plan-mismatch`
(exit 2, `status: blocked`, `nextAction: stop-report-to-user`). Its `conflict`
object carries `requestedPlan`, for `-Among` the whole list, and `heldPlan`; the
existing claim remains unchanged.

## Claim-exit result fields

`Complete-NextPlan.ps1` success deletes only the selected Plan and its support
folder in the worktree, leaving child Plans to the landing gate. The
[landing acceptance table](../../finalize-changes/references/landing-acceptance-table.md)
owns removing its name from them (`## Executable Plan check`) and which deleted
entries are exempt from review (`## Acceptance table`). While another live Plan
still names the held Plan's file name after its metadata line, the script
changes nothing and refuses with `completion.plan-cited`.

`Complete-NextPlan.ps1` writes every changed path the landing commit must
contain, one per line, to the `Temp/` file its result names as
`changes.path`, counted by `changes.totalCount`, and returns
`nextAction: finalize-changes` only on the `ok` result,
`checkpoint-followup-gate` on the `no-claim` result, and `prepare` on the
`completion.plan-cited` result; every other completion result returns
`stop-report-to-user`. Its `claim` is `null` until the held-claim read,
`absent` on `no-claim`, `claimed` with disposition `none` after that read, and
carries the prepared disposition once WorktreeCli has prepared the terminal
state.

`Defer-NextPlan.ps1` reports the uncommitted work it leaves in place as
`retained`: a bounded `paths` list with the full `count`. The claim script's
`-ResumeRetained` switch never stages, stashes, or reverts anything, leaves
every retained file byte-identical, and reports those paths as `retained` on the
pass result.

## `nextAction`

Every claim, deferral, and completion result carries a `nextAction` naming the
one thing to do next, drawn from these seven values:

- `prepare` — this session holds the claim; continue preparation. On
  `Invoke-NextPlanClaim.ps1` results only (not `Complete-NextPlan.ps1`'s
  `completion.plan-cited`), `claim` also carries `lineCount`, `sections`
  (`heading`, `startLine`, `endLine` for unfenced `##` headings), `tier`
  (working-copy metadata `tier`, or `null` when absent/unparsable), and
  `workflowMode` (`autonomous` | `interactive`). On `completion.plan-cited` the
  claim stays held: run [step 4](../SKILL.md#steps)'s difference preparation per
  [`prepare-change/SKILL.md`](../../prepare-change/SKILL.md) `## Inputs`
  (`mode: claimed-plan`), step 5, and step 8, skipping the checkpoint for every
  later outcome; step 4's citing-line rule puts each rewrite on the card and
  `Slices` as already-approved scope (no presentation needed), and step 7
  presents per
  [`### Implementation approval`](../SKILL.md#implementation-approval); skip
  steps 6 and 9, then rerun step 10 with the same arguments.
- `stop-report-to-user` — a result that explicitly reports no claim is held
  ends as `checkpoint-followup-gate` below. Otherwise the run stops here: run
  [the `/next-plan` steps](../SKILL.md#steps) step 9 checkpoint once, then
  report the result and let the user decide what happens next, retaining a held
  claim per the first paragraph after this list.
- `stop-no-checkpoint` — `none-available`: after an `-Among` claim, first
  repeat [the `/next-plan` steps](../SKILL.md#steps) steps 2 and 3, picking
  only rows whose `path` this run has not yet passed to `-Among`. With no such
  row left, and in every other case, report the result and stop; run neither
  step 9 nor a landing gate.
- `checkpoint-followup-gate` — claim deferred or absent; run
  [the `/next-plan` steps](../SKILL.md#steps) step 9 once, then use a
  followup-only landing gate (no Plan completion or rejection, no other held
  claim released) if tracked follow-up content was created, else report and
  stop. Covers user-directed or prior deferral (released or absent only on
  `Defer-NextPlan.ps1`'s result) and any `stop-report-to-user` result that
  explicitly reports no claim is held.
- `resume-with-flag` — a `-Plan` run holding no claim the early lookup reports
  found an unclean worktree whose dirty paths are all outside `Documents/Plans`;
  the rerun with `-ResumeRetained` is gated by
  [claim-exceptions.md](claim-exceptions.md) `## Retained resume`.
- `retry-later` — tell the user, and the same command can be run again later.
- `finalize-changes` — the Plan terminal state is prepared. When `message` says
  the Plan changed or Git could not tell, first apply
  `Documents/Plans/AGENTS.md` `## Plan files`, comparing the Plan and support
  folder at `HEAD` with the approved plan if its command fails; then land
  through `/finalize-changes`.

Whatever the latest `nextAction` is, the run stops on `claim.plan-mismatch`,
whose held claim only `conflict.heldPlan` identifies, and, with no separate
defer instruction, on a refused approval or on a blocker other than
`completion.plan-cited` while the latest authoritative result explicitly
reports a held claim: run the step 9 checkpoint once, retain the held claim and
all work, report (on `claim.plan-mismatch`, the requested and held Plans), and
stop; never complete, reject, or defer implicitly, and any checkpoint work
created stays with the retained session.

A result that comes before an authoritative claim disposition is available
follows its `nextAction`, then runs the step 9 checkpoint once, reports the
error and the unknown claim state, and stops, retaining all work with the
session; `claim: null` alone never proves claim absence, so add no recovery
probe and do not query claim status or mutate a claim.
