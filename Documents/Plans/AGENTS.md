# Plans

Tracked tasks ready to be picked up by another session through `/next-plan`.
Ideas saved for another day in `../Features/` (see `../Features/AGENTS.md`) are
manually executed and are never scheduler inputs.

## Authorship

Every Plan is agent-written. Its statements about what the user chose, asked, or
decided are the authoring agent's record, never the user's own words. Never
present Plan wording or a Plan-recorded choice to the user as the user's own
decision. When a Plan decision binds is in
`.agents/references/authority-order.md`.

## Git-backed scheduler

An executable plan starts at byte zero with exactly one metadata line:

`<!-- broken-engine-plan/v3 {"createdUtc":"2026-07-22T18:24:31.042Z","dependsOn":["Documents/Plans/Area/Prerequisite.md"],"tier":2} -->`

`createdUtc` (immutable), `dependsOn` (unique ordinal-sorted
`Documents/Plans/**/*.md` or `Projects/<Project>/Documents/Plans/**/*.md`
paths), and `tier` (JSON integer `1`, `2`, or `3`: the Change Workflow risk
tier of the Plan's change, `.agents/references/risk-tiers.md`) are mandatory;
optional `priority` (JSON integer of `0` or more, `0` when absent, higher first)
marks work a person asked for, and optional `agentCli` (`claude`, `codex`, or
`agy`) locks new claims to that CLI. Whenever you edit an existing Plan's prose,
by any route, re-derive its tier against `.agents/references/risk-tiers.md` and,
when the result differs, rewrite the metadata `tier` in the same edit; the tier
rewrite changes no other marker byte. Every plan in this tree carries the marker
(a BOM breaks byte zero and fails validation); `AGENTS.md` is exempt at every
level and never carries metadata.

Write or change a `priority` only in these cases, through `New-PlanFile.ps1`'s
`-UserAuthorizedPriority` on a new Plan and an edit of line 1 on an existing
one:

- The user set the number: a `/steer` run writes it on a project Plan that
  carries one of its requests, or the user asks directly for a number on a Plan.
- The Plan takes over unfinished work of a Plan with a written number: copy
  that number, never a higher one, and keep the Plan's own when it is higher.

A prerequisite needs no number, because the scheduler passes the priority of a
waiting Plan on to it. Name a Plan that takes over unfinished work in the
`dependsOn` of every Plan still waiting for that work.

WorktreeCli is the only component that parses the scheduler and changes claims,
selecting the eligible plan with the highest priority, and among equals the
newest by `(createdUtc descending, normalized path)`, restricted to one `tier`,
or to a list of Plans, when a bare claim names them. A plan's priority is its
written number or, when higher, that of a valid plan at the target tip that
waits on it, directly or through other plans. Existing valid dependencies block
a child. A missing dependency, such as the name of a finished Plan, is a
satisfied stale edge notice: it blocks nothing while no Plan stands at that
path, though the child's other existing dependencies still block, and a new Plan
created at that path blocks the child until it is finished. A plan is excluded
without blocking other plans when its metadata is invalid, its dependencies form
a cycle, or it is absent or invalid at the target tip, which
`Tools/WorktreeCli/AGENTS.md` `## Executable and Commands` defines. A session
whose target is a shared branch also excludes every private project Plan and
every inherited main Plan, one present at the merge base of the target tip and
the remote-tracking ref of local `main`; a shared Plan that depends on a main
Plan stays blocked until main without that Plan is merged into the shared
branch.

WorktreeCli derives the active CLI from the worktree's `<cli>/<uuid>` session
branch: a plan whose `agentCli` in the session tree or at the target tip differs
is marked `excluded` by `plan list` on session branches and refused for new
claims (on non-session branches, `plan list` stays unfiltered while
`plan claim-next` refuses tagged plans unless explicitly overridden on a
targeted claim — syntax in `Tools/WorktreeCli/AGENTS.md`). `agentCli` filtering
of valid metadata never invalidates a plan, never alters dependency blocking,
cycle detection, or claim healing, and never blocks refreshing an already-held
claim.

For any whole-tree scheduler check, run `pwsh -NoProfile -NonInteractive -File
.agents/scripts/Invoke-PlanSchedulerStateCheck.ps1` (landing arguments live in
`.agents/skills/finalize-changes/references/landing-acceptance-table.md`
`## Executable Plan check`). To validate one Plan, run
`Tools/WorktreeCli/Platforms/VisualStudio2026/Output/WorktreeCli.exe plan
validate --lint-only --plan <normalized Plan path> --repo '<absolute Git common
directory>' --worktree '<session worktree root>'`. The named Plan is valid when
it appears in `plans`, which holds only that Plan; a present-but-invalid Plan
still exits 0 with an empty `plans` array, an absent or untracked one exits 2
with `plan-not-found`, and `status`, `code`, and `diagnostics` describe the
whole tree.

`/next-plan` validates then uses `plan claim-next`, narrowing the selection as
`.agents/skills/next-plan/SKILL.md` `## Inputs` states. A claim is a local
record, one per session, plus, in a repository with a Git remote, a hidden ref
on that remote that shows the claim to other computers
(`Tools/WorktreeCli/AGENTS.md` `### Remote claim refs`). The local record lasts
a fixed lifetime (`kiClaimLifetimeTicks`, in 100 ns ticks); one whose owning
session or worktree no longer exists is orphaned, and self-healing releases an
expired or orphaned record automatically. Deferral is `plan unclaim`, which
makes the plan immediately eligible again, on other computers once its ref is
deleted.

Completion uses `plan complete`; explicit rejection uses
`plan reject --user-authorized-rejection`. Preparation deletes only the target
in the Git worktree, and the landing gate then removes its name from every other
Plan's `dependsOn`, or puts in the new path when Git shows the Plan moved with
its `createdUtc` unchanged
(`.agents/skills/finalize-changes/references/landing-acceptance-table.md`
`## Executable Plan check`). When another session's landing leaves a Plan naming
a finished one after that check, the name stays until a later landing changes
the Plan holding it. After landing succeeds, the local claim record is deleted;
after a landing on primary, the remote ref stays until primary is pushed, so no
other computer starts the finished Plan again unasked. The **Lifetime** item of
`Tools/WorktreeCli/AGENTS.md` `### Remote claim refs` states the remote ref
cleanup for each target branch.

## Plan files

Plans live in area subdirectories, never directly at `Plans/`. The area is
decided by the files the plan's critical-files and `## In scope` sections name,
not by what motivated it:

- `Engine/` — the runtime and asset pipeline: `Engine/`, `Common/`,
  `DataPacker/`, shaders, and the `AGENTS.md` files that document them.
- `Game/` — the game built on the engine, under `Projects/`: gameplay
  collections, spawning and transfer, fleets, player input, game save and
  settings, and game-side agent commands.
- `Tools/` — the C++ tools under `Tools/`: WorktreeCli, AgentHarness,
  ToolCommon.
- `ChangeWorkflow/` — how agents work rather than what the product does: the
  root `AGENTS.md`, `.agents/`, `.claude/`, `.codex/`, skills and their scripts,
  the wrapper and scheduler scripts, and this file.

A plan spanning areas goes to the area owning most of its named files; a tie
stays in `Engine/`.

A Plan whose critical files or `## In scope` name any `Projects/<Project>/`
private repo file lives at
`Projects/<Project>/Documents/Plans/<Area>/<Name>.md` in that session clone —
for multiple private projects, in the one owning most named private files (ties
alphabetical). It follows every rule here, runs in one session with engine
Plans, and lands with its private commit(s). A private Plan may depend on an
engine or any private Plan; an engine Plan never names a private Plan. Generic
engine Plan requests filed from autonomous project sessions
(`Projects/AGENTS.md` `## Autonomous Project Mode`) land and execute under the
normal human-involved Change Workflow.

Every Plan sits exactly at `Documents/Plans/<Area>/<Name>.md`, or the private
project path above, and may own a support folder named after its file without
`.md` (`Documents/Plans/<Area>/<Name>/`), holding the files the Plan needs,
every one committed with the Plan. A ledger support file holds only rows the
Plan acts on, never excluded false positives. Each file keeps its real format
and extension, except that a Markdown file is saved as `.txt`: the scheduler
reads every `.md` under this tree as a plan document, so no `.md` file lives in
a support folder. Every support folder has its Plan beside it, and an area holds
only Plans, their support folders, and `AGENTS.md`. Delete a support folder only
with
`pwsh -NoProfile -NonInteractive -File .agents/scripts/Remove-PlanSupportFolder.ps1 -Plan '<Plan path>'`,
never with a deletion command of your own; `/next-plan`'s claim exit runs it for
every Plan it completes or rejects, and a Plan removed by hand takes its folder
through it too. Before that script deletes a support folder whose Plan is
already gone, which a claim reports
(`.agents/skills/next-plan/references/claim-results.md`), read its files and
file any work in them that is not done as a new Plan.

When primary deletes a Plan file the session has edited, restore the file to
its session baseline content so the landing takes primary's deletion; never
carry the edit forward or recreate the Plan.

When primary changes a Plan this session completes or rejects, keep the
deletion, support folder included, and file any work the change added that this
session did not do as a new Plan.

An executable plan provides metadata, `# Title`, context, design, critical
files, a required `## In scope` section naming the specific functions, members,
or regions to change, required `## Out of scope` boundaries, risk
triggers/invariants, and observable acceptance criteria when a diff is not
decisive (routing visual and rendering features to
`.agents/references/visual-verification.md` rather than automated harness
visual checks). Put directional prerequisites in `dependsOn` metadata
(`.agents/references/new-plan-file.md` `## Invocation`), not prose; shared files
alone are no prerequisite, however many.

A Plan permits at most two bounded open parts:

- An **investigation portion** for a proven, reproducible problem whose root
  cause is not yet confirmed: `## Context` records the observed symptom and its
  evidence; `## In scope` names the root-cause investigation and the region that
  bounds the fix; `## Design` has the executing session first confirm the root
  cause by the route it names (`/external-diagnose-bug` for a defect), then make
  the smallest fix inside that region, surfacing a fix outside it for
  re-planning instead of widening scope; and an acceptance criterion states that
  the recorded symptom no longer reproduces.
- A **`## Unresolved decisions` section**, allowed in any executable Plan
  carrying open gaps or pre-staged architectural or user choices. Standalone
  standing-landing and `/save-plan` companion Plans keep `dependsOn` empty so
  they remain immediately eligible for bare `/next-plan` selection; other Plans
  carrying this section may declare prerequisite `dependsOn` edges. `## Context`
  follows the durable-evidence rule in
  `.agents/skills/create-follow-up-plans/references/worker.md` `## Rules`.
  `## Unresolved decisions` states options, trade-offs, and a recommendation.
  `## In scope` bounds what is authorized pending the user's answer: an empty
  realized change when no edit is predetermined before the user answers (using
  `.agents/skills/next-plan/SKILL.md` `## Rules`'s empty-realized-change path),
  or — for a `/save-plan` companion Plan — recording the resolved answer into
  the target saved file and updating or clearing any open sections there before
  completion so the decision survives companion deletion (`plan complete`).

Work that splits into stages (the term as
`.agents/references/change-workflow.md` `## IMPORTANT: Change Workflow` defines
it), each ending at a cut after which the tree builds and that stage's
acceptance criteria can pass, is written as one Plan per stage, whether or not
the stages edit the same files.

The two scope sections are the control the finished change is measured against
(`.agents/references/scope-authorization.md`), so write each boundary precisely
enough to enforce.

Whether a document belongs here follows the deciding test in `../AGENTS.md`
`## Planning Trees`. Work blocked on another change expresses that as a
`dependsOn` edge; work blocked on a decision outside the two open parts above is
not a Plan yet.
