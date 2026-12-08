# Claim, Listing, and Claim-Exit Results

Read this reference when a `/next-plan` script result needs interpreting: a
claim, a queue listing, a completion, a deferral, or a retained-work resume.
It describes the result fields the agent acts on, never script internals, and
the workflow that runs those scripts stays in [`/next-plan`](../SKILL.md).

## Session baseline and the sync object

`Get-NextPlanContext`, exported by the bundled `NextPlanWorkflowCommon.psm1`
module, resolves the authoritative primary, owner, and provisioned WorktreeCli
path, and its baseline is provisional until a claim runs. After a claim result
carrying the `sync` object, set the session baseline to that result's
`sync.to`; after a claim result without `sync`, keep the current session
baseline. The shared
[baseline rule](../../../references/subagent-reporting.md#session-baseline)
owns its later use and storage.

### Reuse, dirty-worktree, fast-forward, and integrity

A bare or exact request for the Plan this session already holds, when the engine
and every private project clone are current at their primary tips, returns
`reused` (`nextAction: prepare`) skipping dirty-worktree and fast-forward gates,
so held-claim reuse is unaffected by a dirty worktree while `claim.lineCount`
and `claim.sections` read the working-copy Plan (`Get-PlanSectionMetadata`
fallback if absent). If either is off its primary tip, it runs the ordinary flow
below (stopping at its dirty-worktree or divergence gate, or returning `reused`
with `sync`). An exact request for another Plan follows the mismatch result
below; a partial pattern needs tree-backed validation and unique-match
resolution first. Early `reused` carries no `sync` or `retained` and leaves the
baseline unchanged. If the early lookup is busy or unreadable, the run falls
through to the ordinary flow, so a later `reused` can carry `sync`.

Any other claim run, bare or targeted, is refused with `stop-report-to-user`,
never `resume-with-flag`, when the session worktree or any private project
clone holds an uncommitted path under any Plans root (`Documents/Plans/` or
`Projects/<Project>/Documents/Plans/`; a clone path counts under its
`Projects/<Project>/` prefix); that result's `message` names those paths and
the user's options.

Two exceptions proceed and report those uncommitted paths as `retained`:

- That off-tip run when the early lookup reports the held claim, whatever its
  uncommitted paths. It targets the held Plan, so a claim no longer live at the
  primary tip ends in `none-available`, in `claim.plan-moved` when the
  fast-forward renamed the held Plan, or in a fresh claim on that same Plan
  while it is still eligible — never in a claim on a different Plan. A refusal
  of the held-claim run before Plan validation runs carries the held claim the
  early lookup found (with `state: existing` and `message` ending by saying
  that claim remains held) only while that claim remains live when the result
  is emitted.
- An exact `-Plan` request whose every uncommitted path is under a Plans root
  and none is the requested Plan.

When a session or private project clone fast-forward during either exception
touches a retained path, the run carries the uncommitted edits through
`Repair-AgentWorktreeForkPoint`, which owns the recovery stash, unless the
claim script's `Test-CarryableOverlap` refuses the carry, which stops the run
at the dirty-worktree gate with a `claim.worktree-dirty` result whose `message`
names the touched paths.

Otherwise, before syncing, validating, and claiming, the claim script passively
waits for any live landing lease to clear within `$landingWaitBudgetMs` in
`Invoke-NextPlanClaim.ps1`, stopping with `claim.landing-in-progress` or
`claim.landing-lock-unverifiable` (follow the emitted `message` and
[`## nextAction`](#nextaction)). It then fast-forwards a behind session branch
to the primary tip (reporting `sync`) and each session private project clone to
its upstream, its primary `HEAD`. A session or clone holding any commit its
target lacks cannot be fast-forwarded, so the run stops with
`claim.session-diverged` (follow its emitted `message` for what moved); a
fast-forward or carry that fails stops with `claim.session-sync-failed`. Because
selection therefore reads a tree at the primary tip as of that invocation,
`none-available` means the Plan is genuinely ineligible rather than merely
absent from a stale worktree; a Plan that lands on primary afterwards is picked
up by the next invocation. A `claim.session-diverged` result carries no
`divergence` object: its `message` lists every commit the session or clone holds
and its target lacks, and it may also carry the `retained` projection under
`-ResumeRetained` or for either exempt run above. The session message names the
repair-script recovery route for a session whose primary branch was rewritten
under it; that script replays only the session branch, so the clone message
calls its commits ordinary unlanded private project commits to land.

A claim run that passes validation also carries an `integrity` object:
`totalCount` violations of the
[`Documents/Plans/AGENTS.md`](../../../../Documents/Plans/AGENTS.md)
`## Plan files` layout rules in the session tree and its private project clones,
the first few as `rule`/`path` items, and `truncated`. Any violation, or any
`validation` diagnostic with code `invalid-metadata`, stops the run as
`claim.plans-integrity`, exit 2, with `status: blocked` and
`nextAction: stop-report-to-user`, before any Plan is claimed. Main reports
each listed item and diagnostic to the user in its next message.

## Final-refresh sync brief

On a `claim.plan-moved` result at [the `/next-plan` steps](../SKILL.md#steps)
step 6, main asks the user whether to claim `moved.to`; a yes reruns step 3's
claim with `-Plan '<moved.to>'`, from then on the claimed Plan path, and
continues step 6; a no ends the run per [`## nextAction`](#nextaction) for an
authoritative result that explicitly reports no claim is held.

Apply
[`## Session baseline and the sync object`](#session-baseline-and-the-sync-object)
(to its first `###`) and take step 6's sync ranges from its claim result's
`sync` object: the engine range `sync.from..sync.to` (when they differ) plus
each `sync.privateProjects.<Name>` range `<from>..<to>`. Only in the refresh
pass whose claim run returned `claim.plan-moved`, after the user-confirmed
`-Plan '<moved.to>'` rerun, merge `claim.plan-moved`'s `sync` with any `sync` on
the rerun — engine from `claim.plan-moved`'s `sync.from` to the rerun's
`sync.to`, and each `<Name>` present in either `sync.privateProjects` from its
earliest `from` to its latest `to`; a repeated refresh uses only its own `sync`.
When any range exists, never list or read it; dispatch one `researcher` on a
brief carrying the engine range (if non-empty) and every `<Name>: <from>..<to>`
range, the preparation snapshot's path and `##` selectors, and the preparation
handoff's one-line rows holding a repository citation (a path with its line
range or section, if any), dropping a row when, and only when, the cited
snapshot sections already cover the exact passage it relies on: each of its
citations, repeated there for the same statement. Set `Return` to
`.agents/skills/next-plan/references/claim-results.md`
`## Sync researcher steps` as the sole return contract.

When any row of that `researcher`'s handoff reports a touch, return to step 4,
rerun the affected Plan review checks in step 5, and repeat step 6's final
refresh before approval; reuse review evidence whose inputs did not change.

Until step 8 starts, main repeats step 6's final refresh for a primary advance
it learns of after it, and the two paragraphs above apply to that refresh's
sync range; once step 8 starts, the step script's sync row takes an advance
before each review round, and `/finalize-changes` reconciles one after the last
round at landing.

## Sync researcher steps

List changed paths with `git diff --name-only --no-renames <from> <to>` in the
engine worktree for the engine range (if given) and in each `Projects/<Name>`
clone for its `sync.privateProjects.<Name>` range (prefixing each result with
`Projects/<Name>/`), keeping those cited in the brief's snapshot or handoff
rows — including skill-relative (against the skill directory whose `SKILL.md`
or name surrounding text cites), directory, and `/<skill>`
(`.agents/skills/<name>/`). A touch is a kept path whose diff touches a
statement the preparation handoff or execution card relies on;
unrelated-section diffs and wording-intact moves within the same `##` section
(or file without `##` headings) count but are not touches.

Return the shared handoff
([`subagent-handoff.md`](../../../references/subagent-handoff.md)
`## Handoffs`): `BLOCKED` on diff failure or unreadable snapshot; otherwise,
keep only required values elsewhere, limit `Decisive checks` to one
changed-cited-path count row plus one per touch (path and affected statement; no
diffs or uncited paths) with `Evidence: none` within the cap, or on overflow
keep the count and touch-occurred summary inline with per-touch rows in the
overflow file in `Evidence`.

## Reading the queue listing

`Get-NextPlanList.ps1` reports a bounded projection: per-state counts across all
rows, then — hiding other-CLI Plans — the first Plans in selection order
(`-Top` default) as `path`/`state` rows, with optional `agentCli`, `blockedBy`
on a blocked row, `diagnostic` on an excluded one, and `claim` (`session`,
`worktree`, `expiresAt`) on any row with a live claim. It never emits the whole
tree, so a large Plan queue cannot flood the session. It deliberately reads the
session worktree's own tree and never moves it, so a Plan landed on primary
after this session started shows up only after the claim script fast-forwards
the session. Its eligible and claimed states are likewise an unguarded
point-in-time snapshot of the machine-local claim store, so a bare claim run
moments later can skip Plans the listing showed as eligible because concurrent
sessions claimed them in between. That is normal scheduler behavior rather than
a selection defect, and the claim result does not name the passed-over Plans.

An exact `Documents/Plans/...` or `Projects/<Project>/Documents/Plans/...` path
that is absent, blocked, excluded, or claimed by another session yields
`none-available`. Its message names that current cause: blocked results list at
most 10 sorted prerequisite paths and an omitted count, excluded results carry
the matching row or Plan diagnostic (plus `agentCliLock` when CLI-locked),
claimed results name the holder's session, worktree, and claim expiry and carry
them as the `holder` object (`session`, `worktree`, `expiresAt`), and absent
results say the path is absent from the session tree. An exact or held Plan
that the run's own fast-forward renamed instead yields `claim.plan-moved`, exit
2, with `status: blocked` and `nextAction: stop-report-to-user`, carrying the
`moved` object (`from`, `to`) and a `message` naming the new path; no Plan is
claimed. Reaching that result proves no claim is held. A
`-UserAuthorizedTakeover` rerun of a claimed result releases that holder's
claim and claims the Plan (unless also CLI-locked — see
[claim-exceptions.md](claim-exceptions.md) `## Agent CLI override`), returning
the ordinary claim result with `holder` naming the released session; a release
WorktreeCli refuses stops with `claim.takeover-failed` and
`stop-report-to-user`, still carrying `holder`. Because the listing is an
unguarded later snapshot, an eligible or otherwise unclassifiable result
instead directs a retry. A bare `none-available` result skips this diagnosis
unless the run targeted its held Plan, which it diagnoses the same way. A
partial pattern matching several validated executable Plans yields
`plan-name-ambiguous`, whose `message` names no match; the matching Plan paths
are in the result's `candidates` array.

If an exact or resolved request differs from the Plan the session already holds,
the claim result is `claim.plan-mismatch` (exit 2, `status: blocked`,
`nextAction: stop-report-to-user`). Its `conflict` object projects
WorktreeCli's normalized `requestedPlan` and `heldPlan`; the existing claim
remains unchanged.

## Claim-exit result fields

`Complete-NextPlan.ps1` success deletes only the selected Plan and its support
folder in the worktree, leaving child Plans' `dependsOn` entries as satisfied
stale edges; which deleted entries are exempt from review before the landing
gate is governed by the
[landing acceptance table](../../finalize-changes/references/landing-acceptance-table.md)
`## Acceptance table` (deleted binary support files still owe a review round).
While another live Plan still names the held Plan's file name after its
metadata line, the script changes nothing and refuses with
`completion.plan-cited`.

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
one thing to do next, drawn from these six values:

- `prepare` — this session holds the claim; continue preparation. On
  `Invoke-NextPlanClaim.ps1` results only (not `Complete-NextPlan.ps1`'s
  `completion.plan-cited`), `claim` also carries `lineCount`, `sections`
  (`heading`, `startLine`, `endLine` for unfenced `##` headings), and `tier`
  (the working-copy Plan's metadata `tier`, `null` when that file is absent or
  its marker unparsable). On
  `completion.plan-cited` the claim stays held: run
  [the `/next-plan` steps](../SKILL.md#steps) step 4's difference preparation
  per [`prepare-change/SKILL.md`](../../prepare-change/SKILL.md) `## Inputs`
  (`mode: claimed-plan`), step 5, and step 8, skipping the checkpoint for every
  later outcome of the run; step 4's citing-line rule puts each rewrite on the
  card and into `Slices` as scope that rule already approves, which needs no
  presentation, and step 7 presents per
  [`### Implementation approval`](../SKILL.md#implementation-approval); skip
  steps 6 and 9; then run step 10 again with the same arguments.
- `stop-report-to-user` — a result that explicitly reports no claim is held
  ends as `checkpoint-followup-gate` below. Otherwise the run stops here: run
  [the `/next-plan` steps](../SKILL.md#steps) step 9 checkpoint once, then
  report the result and let the user decide what happens next, retaining a held
  claim per the first paragraph after this list.
- `checkpoint-followup-gate` — the claim was released by a deferral, or no claim
  was held; run [the `/next-plan` steps](../SKILL.md#steps) step 9 checkpoint
  once; then, if the deferral or the checkpoint created tracked follow-up
  content, use a followup-only landing gate (one that runs no Plan completion or
  rejection and releases no other held claim), else report and stop. This
  ending also covers a run the user separately and explicitly directs to
  deferral, or one already deferred, whose claim counts as released or absent
  only on `Defer-NextPlan.ps1`'s result, and any authoritative result that
  explicitly reports that no claim is held, including `none-available`.
- `resume-with-flag` — a `-Plan` run holding no claim the early lookup reports
  found an unclean worktree whose dirty paths are all outside `Documents/Plans`;
  the rerun with `-ResumeRetained` is gated by
  [claim-exceptions.md](claim-exceptions.md) `## Retained resume`.
- `retry-later` — tell the user, and the same command can be run again later.
- `finalize-changes` — the Plan terminal state is prepared; land the change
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
