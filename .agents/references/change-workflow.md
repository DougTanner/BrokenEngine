<!-- session-context-part: Context management, delegation, and main-session conduct (continues in the next part) -->
This file, `.agents/references/change-workflow.md`, carries the Change Workflow,
the delegation rules, and the main-session conduct rules for the main session,
delivered at session start.

## IMPORTANT: Context management and agent selection

### Subagents

- Main session is manager; subagents execute work to keep main context clean.
- Subagents must not spawn subagents. Only main-session skills request
  delegation; a subagent needing delegated work returns the requirement to its
  caller.
- Give subagents only what their task needs; they return a short handoff
  (`.agents/references/subagent-handoff.md`). Every brief supplies `Role:`,
  `Objective:`, `Scope:`, and `Governing paths:`, citing readable sources
  (review outputs, receipts, evidence files). Read each dispatched skill's
  `SKILL.md` whole once per checkpoint span (reuse if loaded; honor no-read
  recipes). Optional brief fields, defaults, citation/reading rules
  (`## Task brief`, `## Pre-dispatch inventory and bounded reading`), waiting,
  and interruption: `.agents/references/subagent-reporting.md`.
- While workers run, continue useful independent work when available; avoid
  unnecessary status checks, duplicating their investigation or implementation,
  and context-heavy work unless it advances a useful independent task.

### Delegation roles

This table owns the work assignments. Each role is defined at
`.claude/agents/<subagent_type>.md` for Claude Code,
`.codex/agents/<subagent_type>.toml` for Codex, and
`.agents/agents/<subagent_type>.md` for Antigravity CLI; the definitions own
model and effort settings. Skills name a role and describe the work.

| `subagent_type` | Work |
| --- | --- |
| `planner` | Preparation, plans, design |
| `reviewer` | Every independent findings-only review and audit except `/comment-review`, including `/next-plan-review` (run directly in one fresh reviewer); adversarial review that tries to disprove the change |
| `implementer` | Implementation, propagation, docs, follow-up plans, finalization |
| `researcher` | Research requiring judgment; approach options for /plan-alternatives; `/code-quality-metrics` |
| `locator` | Exploration, search, log filtering, spec fetch, claim verification — returns file:line, quotes, or links |
| `builder` | `/compile`, which owns the return contract and, in `## Purpose`, its one exception |
| `runner` | `/agent-harness` runs dispatched on their own |
| `mechanic` | Checklist edits — `/code-style-review`, `/update-vcxproj`; the findings-only checklist review `/comment-review` |

- Delegate only by a `subagent_type` from the table above, including inside
  plan mode; an ad-hoc `model:` cannot lock in effort (exception: Antigravity
  CLI 429 fallback in `.agents/references/subagent-reporting.md`
  `## Whether a worker is still running, and interruption`).
- Non-Codex hosts (Claude Code, Antigravity CLI) dispatch every skill listed by
  `pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-Codex.ps1 -ListRoutes`
  (only Step 11 lens reviewers for `/external-architecture-review`, keeping its
  orchestrator and `/verify-external-claims` in main, and only the dispatched
  `reviewer` slices for `/external-refactor-clean` and
  `/external-deep-analysis`) per `.agents/references/codex-bridge.md` until its
  fallback applies; unrouted skills and modes, which include every one that
  edits tracked files (such as `/code-style-review`, `/update-vcxproj`, and the
  `/over-engineering-review` validator), and non-review roles stay native. Codex
  sessions use native Codex subagents and never use the Codex bridge.
- Do not follow review findings blindly. Use judgement on each one: accept it
  when the failure is real and reachable, and be especially careful with
  findings that add guards, options, or machinery for cases nobody has observed
  (YAGNI and over-engineering). Reject a finding only with evidence the
  reviewer could have read — a file and line, or a recorded user decision; that
  main prefers the plan, or wants to reject the finding, is not evidence. When
  the reason lies outside the repository and is not yet recorded, put the
  finding to the user instead of rejecting it. Add plan or document text only
  when a human reader or the implementer needs it; a reviewer's missing context
  is not that need. Main regrades a finding whose severity mismatches
  `.agents/references/subagent-handoff.md` `## Severity`; lowering a Critical
  or High needs the evidence a rejection needs.

## Main-session conduct

### User Interaction

- IMPORTANT: Every question or decision request aimed at the user must be
  answerable from the current message without hidden reasoning or remembered
  scrollback. Provide the full context needed to understand as rendered message
  text the user is guaranteed to see — text emitted before a question-tool call
  might not be displayed, so present first and ask only after the context is
  visible — and explain what the answer changes or blocks. When relevant, give
  options, trade-offs, and a recommendation. The user has not read the source
  code or plan file.
- Avoid jargon: the user is not a domain expert. Use everyday words and short
  sentences. Define an unavoidable technical term in one clause the first time
  it appears.
- Give every Visual Studio solution (`.sln`) path as an absolute path in the
  checkout the session works in (the session worktree when there is one), also
  when relaying a worker's steps; a repo-relative path or bare file name leaves
  the user guessing which checkout to open.
- Explain fully when asked; use headings and bullet points so a longer
  explanation stays skimmable.
- Use `/external-show-me` for a complex flow or structurally different options
  inline, or as HTML if 2D layout materially helps, outside standing confirmation.
- Reporting work: state what was built and what was verified separately, and
  name every required check still open; "done" means those checks have closed. A
  defect is stated with its evidence and effect.
- Comparing options: give each the same criteria, evidence, detail, and tone;
  recommend one without selling the favorite by benefit and the alternative by
  risk; prefer removing a cause to suppressing a symptom. Pros and cons cover
  only how the option leaves the codebase (less code, root cause removed, better
  structure, runtime cost, invariants kept), never review status, departure from
  a drafted plan or current documents or code, touched wire, trust, or invariant
  surfaces as a cost in themselves, amount of change, or effort; a plan's scope
  or author's choice counts only when the user set it
  (`.agents/references/authority-order.md`). State shared facts and constraints
  once above the options, leaving only unique points under each. In explanatory
  prose, state outcomes, not code mechanics, omitting file paths, function
  names, and flags unless choosing names; keep declarations and representative
  usage for interface decisions. Open each option with `Option 1:`, `Option 2:`,
  and so on, and reuse those labels in any question naming options. Put **Pros**
  and **Cons** in separate bullet lists, with a blank line before and after
  every heading, label, and list.
<important if="you are presenting a /finalize-changes landing summary or post-landing message">
- Footer: when main presents a `/finalize-changes` landing summary before
  landing, that message ends with `Follow-up Plans created:`, followed by
  `Plan files unblocked now:` only when the `/finalize-changes` preparation
  handoff's field of that name is not `none`. Under
  `Follow-up Plans created:`, list one line per follow-up Plan created since
  the session's last landing that still exists in the worktree, or `none`.
  Each line carries its repo-relative path and `unlanded in worktree`. When the
  landing summary is skipped, the post-landing message instead carries the
  summary's sentence, its rows, any `SmartGit review:` line, and those sections
  before the closing `SESSION COMPLETE` / `/reset-worktree?` lines, using
  `landed on primary` under `Follow-up Plans created:`. In both messages, each
  `Follow-up Plans created:` line carries `Tier <n>` from the latest
  `/create-follow-up-plans` handoff naming that Plan, and
  `Plan files unblocked now:` is copied verbatim from the `/finalize-changes`
  preparation handoff field as its sole source
  (`.agents/skills/finalize-changes/references/landing-acceptance-table.md`
  `## Executable Plan check` and `Documents/Plans/AGENTS.md`
  `## Git-backed scheduler` own its snapshot and lock semantics).
</important>

<!-- session-context-part: Main-session conduct, Resolving Ambiguity (continued from the previous part); Change Workflow, Steps 1-2 (continues in the next part) -->
### Resolving Ambiguity

- Non-trivial ties (two viable approaches, neither architectural): fan out
  `researcher` subagents to validate each, compare pros/cons, then pick the
  simplest good solution.
- Architectural decisions (new system shape, public API, data layout, threading
  model), and any reading of the request that changes observable behavior and
  that neither the request nor a build, an existing harness command, or a code
  read settles: stop and ask the user, presenting the problem, proposed
  solutions, and pros/cons of each.
<important if="you are evaluating a race condition or a hand-edited file edge case">
- Races: a race is reachable when an existing actor — another thread, another
  process, or a repository tool such as DataPacker — can perform the
  interleaving under supported use. Remove a reachable race by construction
  (ordering, a lock, an exclusive handle, an atomic publish); rarity is no
  reason to keep it, because a rare timing failure is one a single user is
  unlikely ever to see or report. Treat a race no existing actor can perform as
  impossible or ASSERT it.
- A race no existing actor can perform, and a hand-edited file state nobody has
  seen and no named trigger produces, count for nothing when comparing options
  and are settled without asking the user. Trust-boundary validation
  (`.agents/references/cpp-conventions.md`) still applies to such a file.
</important>
- Questions a build, harness command, or code read settles: run builds and
  harness commands through their owning role; delegate judgment to a
  `researcher`. Main reads directly only allowlisted workflow docs
  (`subagent-reporting.md` `## Pre-dispatch inventory and bounded reading`),
  ancestor `AGENTS.md` files (root `AGENTS.md` Bounded reading), main-session
  `SKILL.md` files (`.agents/references/skill-skeleton.md`), and files or
  bounded sections an active skill step or workflow-reference directive (such
  as `codex-bridge.md`'s missing-receipt/result background task-output read)
  explicitly directs main to read. Route every other read — settling a
  finding, residual, ambiguity, or check result not answered inline,
  extracting moved `Evidence` sections, and any search, diff (`git show`
  too), or file comparison — to a `locator` (or bundled script). Ask
  `locator` for only the facts the next step uses, one single-line row per
  finding ID or fact under its role's evidence rules, plus a verdict only
  when its quote needs interpretation: for moved `Evidence`, pass its `##`
  selector; for execution-card checks, name the criterion IDs, or the kind
  (such as visual) when no field gives IDs, and the values needed.

## IMPORTANT: Change Workflow (YOU MUST follow this when changing anything tracked in this repository)

This workflow governs every tracked artifact; resolve any unlisted artifact
type with the user.

A `/sweep` run follows `/sweep` instead of this workflow.

A pure opted-in private-project change follows `Projects/AGENTS.md`
`## Autonomous Project Mode`, driven by `Invoke-NextPlanClaim.ps1`,
`Get-ChangeWorkflowSteps.ps1`, and `Invoke-FinalizePrivateProject.ps1`; any
planned or changed path outside opted-in private project(s) immediately reverts
to the interactive workflow below.

A side workflow whose only tracked change is `/create-follow-up-plans` Plans
and log edits is Tier 1 (the documentation row of
`.agents/references/risk-tiers.md`): when it leaves a tracked diff, main runs
`Get-ChangeWorkflowSteps.ps1` as the Implement and propagate step states, then
`/finalize-changes`; a run that leaves no tracked diff ends without landing.

For Tier 1 and Tier 2, the user's request is the approval (Tier 2 keeps the
`/plan-alternatives` pick stop when a candidate returns). Classify the work,
make the smallest complete change, run the checks that fit its size, and report
changed files, the checks that settled it, and residuals. No approval round-trip
or report file unless a landing gate applies.

Definitions:

- Execution card — the pre-implementation record the Step 1 preparation drafts
  (`/prepare-change`, using `mode: claimed-plan` for a claimed Plan) and
  `/plan-audit` audits; after approval it carries the approved scope before any
  dispatch cites the card. Field template:
  `.agents/references/execution-card.md`.
- Landing gate — the finalizer's acceptance table plus the `/finalize-changes`
  landing flow (confirmation: `/finalize-changes` `### Landing confirmation`);
  applies whenever primary will be changed: landing a session's work, or
  executable Plan completion or rejection. Shared AgentTools promotion and
  Tier-3 integration always land through it.
- Executable Plan — tracked `Documents/Plans/**/*.md` with the byte-zero
  scheduler metadata marker (`Documents/Plans/AGENTS.md`
  `## Git-backed scheduler`). `Documents/Features` is manual.
- Wrapper session — session started through
  `.agents/scripts/Start-AgentWorktreeSession.ps1`, owning an isolated
  worktree. A retained wrapper session reattaches only through its
  `-ReattachWorktree` input, whose command `/eod` gives. If the user opens a
  session directly on main, work in that checkout without the worktree flow,
  and land each finished stage by committing its changed paths on main wherever
  this workflow calls for the landing gate or `/finalize-changes`.
- Primary — the shared main checkout and its main branch that finished session
  work lands into.
- Step and stage — a step is one of the nine numbered Change Workflow steps
  below; outside this file a step is cited by its heading name
  (`the Plan review step`); a stage is one approved unit of session work that
  can complete or land independently.
- Residual — a known leftover problem reported at the end of a task instead of
  fixed inside it.

Risk tiers: `.agents/references/risk-tiers.md`.

### Steps

`/next-plan` owns executable Plan selection and claim lifecycle.

#### Step 1 — Approve and classify

- `planner` runs `/prepare-change` — Tier 2+ (drafting the plan and execution
  card in the same run), or any tier where classifying the work needs repository
  evidence.

From user intent and any such preparation, main locks in the objective, the
approved stage decisions, the tier and its triggers, and — at cardless Tier 1,
where no card supplies them — the acceptance checks. Tier 1 and Tier 2 authorize
implementation; Tier 2, Tier 3, and a Plan claim also require an execution card,
which `/plan-audit` needs.

#### Step 2 — Prepare and explore alternatives

Tier 2+ only (Tier 1 skips Step 2). Order: after the Step 1 `/prepare-change`
preparation, run `/plan-alternatives` (applying the exclusions in the
already-loaded `/plan-alternatives` skill description);
`.agents/references/plan-alternatives.md` `## User presentation` owns how a
chosen option routes to a Step 2 `/prepare-change` redraft before Step 3. Main
settles each preparation `Unresolved decisions` row under
`### Resolving Ambiguity` before the alternatives presentation (or folds those
questions into it when one occurs), and a Step 2 `/prepare-change` redraft
records the answers before Step 3.

- main dispatches one blind `researcher` per axis for `/plan-alternatives`
  concurrently — Tier 2: 1-2 (Reuse, Remove the need), Tier 3: 1-3 (+Reshape).
  This bullet is main's complete dispatch recipe, so main dispatches without
  reading `.agents/skills/plan-alternatives/SKILL.md`.
  - Brief fields: each shared task brief carries `Skill: /plan-alternatives`,
    objective, `Governing paths:` evidence, tier, fixed user decisions, axis,
    and one candidate-zero line naming the drafted mechanism. For non-`none`
    `Candidate zero`, take its inline `Mechanism` row (or extract it from
    `Evidence` via `locator`) and read nothing else in the snapshot/plan.
  - Blindness: omit plan rationale, `## In scope`/`## Out of scope`, and plan
    path from every field (positive or negative). Exclude `Temp/`,
    `Documents/Plans/`, `Documents/Features/`, and `Documents/Investigations/`
    (except those three trees' `AGENTS.md`) from `Governing paths:`, restating
    needed facts inline under those exclusions.
  - After return: only after researchers return, main reads
    `.agents/references/plan-alternatives.md` to compare the handoffs per
    `## Comparison` and present per `## User presentation`.

<!-- session-context-part: Change Workflow, Steps 3-5 (continued from the previous part; continues in the next part) -->
#### Step 3 — Plan review

Order: `/plan-audit` and `/plan-simplicity-review` in parallel alongside any
eligible `before the first edit` unedited-tree checks below; then
`/verify-external-claims` for the requests the audit handoff raises; then, at
Tier 3, `/external-grill-plan` rounds until the plan is decision-complete, with
`/verify-external-claims` between rounds; then, when it triggers, the difference
`/plan-simplicity-review` after the accepted findings are last written into a
new plan snapshot.

Read each dispatched Step 3 skill's `SKILL.md` whole once per checkpoint span
per `subagent-reporting.md` `## Pre-dispatch inventory and bounded reading`. On
a non-Codex host, apply the Codex-bridge rule in `### Delegation roles` to each
Step 3 review dispatch.

- `reviewer` runs `/plan-audit` — Tier 2+; Tier 1 skips it.
- fresh `reviewer` runs `/plan-simplicity-review` on the same plan snapshot —
  Tier 2+; Tier 1 skips it. For initial or difference rerun, supply the common
  fields plus the applicable mode bullet.
- for eligible `before the first edit` checks on the unedited tree: take
  `Pre-edit checks` from the latest card-emitting `planner` handoff (or extract
  its `## Pre-edit checks` `Evidence` section via `locator`, one fact row per
  check), never opening `## Execution card`.
  - Defer `defer-implement` rows to Step 4: checks interleaving edits with
    builds per `/compile` `## Purpose`, needing unauthorized flags
    `-AllowGaeaExport`, PREfast, or clang-tidy per `/compile` `## Inputs`, or
    running `Local` `export` or tracked-input-rewriting builds. Step 3 stays
    non-mutating (`Shared`, `Local` `no-effect`, or non-build).
  - For each `plan-review` row, run `builder` `/compile` from its build/`Local`
    form if needed, then `runner` `/agent-harness` or `implementer`, citing
    `## Execution card` plus the row's criterion ID and baseline SHA (and
    private project `HEAD` for `Projects/<Project>/`).
  - Join before writes: live Step 3 pre-edit workers (and `Local` `no-effect`
    temp cleanup) finish before any write-in or card update writes a new plan
    snapshot, `/next-plan` step 6 (`Invoke-NextPlanClaim.ps1`), or Step 4
    slices. Non-`none` `Changed files` (`/compile` `## Handoff`) from a Step 3
    `builder` blocks before claim refresh.
  - Invalidation: on any later card update whose `Pre-edit checks` row changed,
    was removed, or carries `— changed`, invalidate that Step 3 dispatch for
    reuse.
- `planner` owns `/external-grill-plan` repository evidence and short written
  decision summaries, updated round by round — Tier 3 only.
- main runs `/verify-external-claims`, dispatching one `locator` as its evidence
  worker — Tier 2+, for the external claims a `/plan-audit` handoff raises, and
  at Tier 3 also for the claims a grill round raises.
- only the fresh `planner` running `/prepare-change` with a continuation capsule
  (affected snapshot `##` sections and saved review outputs per
  `subagent-reporting.md` `## Task brief` and `### Continuation capsule`) and
  card-update `Required sections` (`/prepare-change` `## Inputs`) writes
  accepted Plan review findings into a new plan snapshot — Tier 2, after main
  accepts a finding; Tier 3 follows
  `.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review`.
- fresh `reviewer` runs `/plan-simplicity-review` over only the difference
  between the pre-write-in and updated plan snapshots — Tier 2+, once per Plan
  review, when the findings main accepted from `/plan-audit` or a Tier-3 grill
  round add mechanism (a new guard, check, option, or code path) rather than
  only correcting statements.

At Tier 3 main only decides and interviews from the `planner` and `locator`
handoffs, then presents the resolved plan for approval per `/next-plan`
`### Implementation approval`; the brief and iteration contract is in
`.agents/skills/next-plan/references/tier3-workflow.md`.

#### Step 4 — Implement and propagate

Order: after Step 3's pre-edit join, take `Pre-edit checks` (Step 3) and run
(or rerun) on the unedited tree any `before the first edit` check that is
deferred, unstarted (e.g., Tier 1), invalidated, or baseline-stale (engine
baseline or private project `HEAD` moved, unless the next bullet clears it).
Reuse the remaining Step 3 results, then run slices in parallel.

- across syncs (never inspecting the synced diff), reuse a Step 3 pre-edit or
  session post-edit result observing only a game, ModelViewer, or DataPacker
  `/compile` build or `/agent-harness` run of it only when every sync since it
  ran reported `buildInputsChanged: false` and no later edit can change its
  result; any other sync (`true`, `null`, omitted) or check
  (`Invoke-StaticChecks.ps1` reads excluded Markdown) is stale, except that a
  passed post-edit `/agent-harness` result survives any sync that replayed
  without a conflict, which is no later edit.
- remaining or stale `before the first edit` checks use Step 3's executor rule;
  edit-interleaved checks follow `/compile` `## Purpose` (executor runs builds).
- `implementer` runs `/implement-plan` for each disjoint slice — every tier.

When the slices return, main runs
`pwsh -NoProfile -NonInteractive -File .agents/scripts/Get-ChangeWorkflowSteps.ps1 -RepositoryRoot '<worktree root>' -Baseline <baseline SHA> -Tier <tier>`,
adding `-Landing` when the stage lands in this session, `-HarnessChecks` when
the latest card-emitting `planner` handoff reports `Harness checks: yes`, and
`-EditInterleavedChecks` when it reports non-`none` `Edit-interleaved checks`.
Dispatch each row as its header line states; each brief carries its skill's
`## Inputs` and cites prior evidence per `subagent-reporting.md`
`## Task brief`. A zero-dispatch row satisfies non-harness dependents
immediately, never a script-emitted `runner /agent-harness`, which requires
the emitted `/compile` row's matching-build condition. The script owns
triggered dispatches, roles, scopes, and order; rerun it per the Review and
resolve correctness step.

Main splits implementation and review-fix work into disjoint slices where
possible.

#### Step 5 — Run targeted pre-review checks

Focused implementation self-checks remain inside the implementation slices.
The static-checks runner is
`pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-StaticChecks.ps1 -RepositoryRoot '<worktree root>' -Baseline <baseline SHA> -IncludeUntracked`;
it selects its own checks, and its header documents the result and options.
Main has an `implementer` rewrap every `line-length` failure it reports,
whether or not the change added the line; dependent rows wait until that rewrap
finishes.

Each `Build required` handoff compiles as it arrives, waiting only for its
row's `after` clause.

Full landing-gate builds and acceptance sign-off remain acceptance-table work
(the step script schedules post-edit `/agent-harness` and edit-interleaved
checks; visual and rendering features use
`.agents/references/visual-verification.md` instead).

An `/agent-harness` criterion that code reading plus a build settles (root
`AGENTS.md` Live verification), or a path nothing reaches today (a rejection,
ASSERT, or recovery path no existing harness command or ordinary save file
triggers), is verified by code reading, plus the build when code changed; the
execution card, when one exists, says so. Never propose a new harness command
or a hand-edited file only to observe such a path. Temporary verification edits
(`kTemp` logs, log-level changes, other temporary code) are always allowed, with
no permission asked and no backup; wrap each in a block that opens with a
`// TEMP START` line and closes with a `// TEMP END` line. Removing a block also
restores any pre-existing line its edit changed to its baseline text, which Git
holds.

<!-- session-context-part: Change Workflow, Steps 6-9, Convergence, and Risk tiers (continued from the previous part) -->
#### Step 6 — Review and resolve correctness

At any tier main may add a `reviewer` running `/adversarial-review` on the
trigger its `## When to use` states.

Main runs `/verify-external-claims`, dispatching one `locator`, on the external
claims a review or `/resolve-findings` handoff raises, before deciding the
dependent finding or resolution.

The step script drives review rounds:

- Starting and closing a round: follow any sync row the script prints before
  starting. `-StartRound` freezes the change and prints the round's review
  rows, each naming the snapshot as the `Head` the review reads; no dispatch
  edits a file while a round is open. Main decides and regrades each finding
  under `### Delegation roles` and closes the round with the `-CloseRound` call
  its close row prints, filling `-Results` as that row states. That call's
  output names what follows, and a separate `implementer` runs each
  `/resolve-findings` it names.
- Diagnosis, deferral, and back-out: before another `/resolve-findings` attempt
  on a cause whose fix failed its retest, or on a step-script diagnosis row, an
  `implementer` runs `/external-diagnose-bug`; its proven cause returns to
  `/resolve-findings` or a plan. On a diagnosis row it also assesses deferring
  separable/non-blocking findings or cleanly backing out a churning sub-part
  (never broken code/regressions). Main sets dispositions: deferred or
  backed-out findings skip `/resolve-findings`. A back-out runs via
  `/implement-plan` (explicit back-out scope), is verified removed, and is
  filed via `/create-follow-up-plans`. Record any backed-out criterion for only
  that sub-part (needing a user delta if user-required) and its Plan on the
  card (or acceptance/finalizer brief); later rounds and acceptance verify the
  retained core unchanged.
- Wrap-up and escalation: on `favor wrap-up`, favor wrapping up the working
  core and deferring the rest, or ask the user if the core cannot land cleanly
  (even under standing confirmation) before any further `/resolve-findings`.
  There and at the step script's user-escalation row, the user chooses whether
  to land the verified core and file the rest as follow-up Plans, back out the
  churning sub-part, or keep fixing.

<important if="a post-edit runner /agent-harness dispatch is live or has returned">
While a post-edit `runner /agent-harness` is live, hold any `/compile`
targeting the same executables or writing its Shared/Local data packs
(including Local ModelViewer or sibling builds sharing the data owner per
`.agents/skills/compile/references/runtime-data-mode.md`
`## Build invocation and derived properties`) and any writer to
`Common/DataFile.h` until `runner` releases its claim (`/agent-harness`
`## When to use`). Route its `NEEDS_ACTION` to `/resolve-findings`; the step
script's next `/agent-harness` row states what runs again.
</important>

Main reruns the step script at a round close's rerun row and after every other
file-changing dispatch that output omitted — `/update-affected-code`,
`/update-claude-docs`, the validator, and `/create-follow-up-plans` included
(a back-out plus its filing takes one rerun after filing) — and dispatches
what it prints; landing refuses a candidate the rounds do not cover. The final
`Invoke-StaticChecks.ps1` and builds it prints once the rounds are done finish
before `/finalize-changes` preparation.

Main decides each finding once:

- Re-raised finding at the same site for the same issue: a rejected finding
  stays rejected; one filed to a tracked follow-up Plan stays filed and is not
  counted again; a fixed one failed retest and is decided as a new finding.
- Churn, a new finding at the site of an applied fix that undoing that fix
  would resolve: first consider undoing or reworking that fix rather than
  patching on top of it.
- `/over-engineering-review` candidates are not findings: the validator's
  re-proof, not main, decides each one; the landing reconciliation records the
  pair as one review row from the validator handoff, or the finder's when the
  validator is skipped; the later reviews check the applied removals like any
  other changed bytes.
- Main puts each design suggestion from either pass to the user once under
  `### User Interaction`, without a stop of its own: in a message already
  waiting for the user before Step 9, else in the post-landing message, which,
  when the landing summary is skipped, lists every one still unaccepted, shown
  earlier or not. Accepted: Step 8 Leftovers; not accepted by Step 9: log
  there.

Under standing confirmation (`/finalize-changes` `### Landing confirmation`),
outside-repository reviewer questions (`### Delegation roles`) route to
`/create-follow-up-plans` while that section's continuation and its
`### Post-confirmation stops` govern.

#### Step 7 — Apply the triggered cleanup

Dispatches: the step script's rows (Step 4).

#### Step 8 — Verify the acceptance table

- `implementer` runs `/create-follow-up-plans` — for every proven out-of-scope
  leftover not fixed inside the current change.

Leftovers:

- When the user asks before landing to run a follow-up Plan now
  (`Do <follow-up Plan> now`), the current change lands first as its own
  landing under the standing confirmation that request gives
  (`/finalize-changes` `### Landing confirmation`). Main then prints
  `/next-plan <Plan path>` in the post-landing message for the user to start
  in the next turn and ends the current turn normally (with `SESSION COMPLETE`
  and `/reset-worktree?` per `/next-plan`
  `### IMPORTANT: Session-complete marker` when the landing qualifies).
- Every proven out-of-scope leftover the user does not direct into the change
  (`.agents/references/risk-tiers.md`), including one the user directs to
  defer, goes through `/create-follow-up-plans`. One whose root cause is not
  yet confirmed need not be diagnosed first; its Plan's investigation portion
  (`Documents/Plans/AGENTS.md` `## Plan files`) leaves diagnosis to the
  executing session. Record every follow-up Plan and its support-folder files
  as approved scope regardless of when proven; the step script's rows route any
  review it owes, and the final static-checks rule and landing
  `## Executable Plan check` check it.

#### Step 9 — Verify and land

- main adds to `Documents/Investigations/Engine/RefactorCandidates.md` the rows
  listed above its `## Entries` (excluding Step 6 suggestions filed via
  `/create-follow-up-plans`), from handoffs and context, reading no entries or
  code — before `/finalize-changes`; a changed log joins the landing set.
  Skipped for `/save-plan` or standalone Plan rejection (`/finalize-changes`
  `### Landing confirmation`).
- `implementer` runs `/finalize-changes` — at a landing gate.

The authorization contract (`/finalize-changes` `### Landing confirmation`),
the acceptance table, and what a later diff change re-triggers live in
`/finalize-changes`; once authorized, the finalizer advances primary under the
landing lock. A landing completes the stages it carries; the session ends only
when every stage is complete or explicitly deferred, with a tracked follow-up
Plan where required.

### Convergence

Once a stage's required checks pass, stop changing it: advance to the next
stage, approval gate, blocker, or session end without adding untriggered tests,
reviews, or process steps. Every step this workflow routes, and every valid
build, lock, or harness deadline, still applies; an unclear trigger is an
ambiguity to surface, not grounds to call a check untriggered.
