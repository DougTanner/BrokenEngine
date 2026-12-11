<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T17:00:05.832Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/prepare-change — card-update handoffs describe changed card content inline instead of citing the snapshot selector

## Context
Workflow-incident key: owner `.agents/skills/prepare-change`, symptom
"prepare-change card-update handoffs describe changed card content inline
instead of citing the snapshot selector". Four entries, each from a different
session:

- 2026-12-11, `claude/95cff309-b325-436b-8bce-e0ac49c106e8` — selector: two
  `/prepare-change` Plan-review write-in handoffs. Their `Evidence` rows
  described the new AC-6 check command and its expected result inline. Bounding
  mechanism: cite only the changed snapshot section, `## Execution card` AC-6,
  and leave unchanged sections out of `Evidence`.
- 2026-12-11, `claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6` — selector: the
  write of accepted Plan-review refinements into the snapshot. The handoff
  delivered the changes inline (size not measured). Bounding mechanism: give the
  new snapshot and its affected sections in `Changed files`, cite the
  `## Decision` rows, and keep only the rationale for the added sentence inline.
  The same session added two more: an Alternatives-redraft handoff (4634
  characters) repeated the 18-day dry-run match counts and disk total already
  in the snapshot's `## Investigation results` (bounding mechanism: keep the
  citation verdict inline and cite that section), and the `Evidence` rows of a
  Plan-review write-in handoff repeated report behavior, verification steps,
  and token budget already in the snapshot (bounding mechanism: return changed
  criterion and finding IDs with snapshot selectors).
- 2026-12-11, `claude/78733314-cf84-43b7-9c8b-675e16a43331` — selector: the
  `Evidence` field of a Plan-review write-in `planner` handoff in a
  `/next-plan` claimed-Plan run. Its `Evidence` rows restated the M2 edit and
  the AC-1/AC-2 check changes the dispatch brief already named. Bounding
  mechanism: cite the snapshot's `## Mechanism` and `## Execution card` with
  finding and criterion IDs only. The run checkpoint review accepted this as
  tooling friction.
- 2026-12-11, `claude/ddf5955a-927e-4945-a074-f29097927039` — selector: a
  Plan-review write-in `planner` handoff (size not measured). It repeated the
  user's pick and an acceptance check's method from the dispatch brief.
  Bounding mechanism: cite the updated snapshot's `## Source` and
  `## Execution card` under `Evidence`, and keep only the approval summary and
  new check results inline.

A second key shares this fix: owner `.agents/skills/prepare-change`, symptom
"card-update handoff Evidence annotates every snapshot section including
unchanged ones". Three entries, each from a different session:

- 2026-12-11, `claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6` — selector: the
  `Evidence` field of a Plan-review write-in card-update handoff (4674
  characters), one annotated row per snapshot section including unchanged
  sections. Bounding mechanism: cite only the changed sections with the applied
  finding IDs, and leave decisions to the `Approval summary` and
  `Verification` rows.
- 2026-12-11, `claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79` — selector: a
  Plan-review write-in card update that returned revised wording and per-case
  detail inline. Bounding mechanism: cite the snapshot's `## Mechanism` and
  `## Execution card`, and return only changed scope, dispatch fields, and the
  citation verdict.
- 2026-12-11, `claude/e906c07a-55e1-4312-8be9-736ee93549ea` — selector: a
  `/prepare-change` Plan-review write-in handoff in a `/next-plan` claimed-Plan
  run (size not measured). Bounding mechanism: cite the snapshot's `## Design`
  and `## Execution card` with the accepted finding IDs, and leave the check
  requirements in the snapshot. The run checkpoint review accepted this as
  tooling friction.

Current text the investigation starts from:
- `.agents/skills/prepare-change/SKILL.md` `## Inputs`: the Plan-review write-in
  bullet bounds what the brief carries inline. The `Required sections` bullet
  names the card-update fields and the `— changed`, `unchanged`, and
  tier-change `Residuals` rules.
- `.agents/skills/prepare-change/SKILL.md` `### Claimed-Plan preparation`: the
  new `Temp/` snapshot is cited under `Evidence` with one `##` selector per
  section. Nothing says what a card update's `Evidence` row may describe beyond
  that selector.
- `.agents/references/subagent-handoff.md` `## Handoffs`: the shared `Evidence`
  row form allows a one-line description of what each cited file holds.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: b5caed10-2497-44bf-a6da-784dd7a76315
- Worktree/branch UUID: 78733314-cf84-43b7-9c8b-675e16a43331
- Session branch: claude/78733314-cf84-43b7-9c8b-675e16a43331
- Worktree: .claude\worktrees\BrokenEngine\78733314-cf84-43b7-9c8b-675e16a43331
- Landing ref: claude/78733314-cf84-43b7-9c8b-675e16a43331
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

The author recommends that the investigation first settle whether the current
`/prepare-change` text already declares a selector-only `Evidence` form for
card updates. If it does, the recurrence is worker conduct and the realized
change is empty. If it does not, the form is a gap to close where
`/prepare-change` declares its card-update handoff.

## Critical files
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/prepare-change/references/worker.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/prepare-change/SKILL.md` `## Inputs` (Plan-review write-in
  and `Required sections` card-update bullets) and `## Handoff` (including
  `### Claimed-Plan preparation`), and
  `.agents/skills/prepare-change/references/worker.md` step 3

## Out of scope
- The landed change the session produced
- `.agents/references/subagent-handoff.md` and other skills' handoff sections
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  a `/prepare-change` card-update handoff (Plan-review write-in or approval
  update) cites changed snapshot content by `##` selector and finding or
  criterion ID rather than describing it inline
- A `/prepare-change` card-update handoff's `Evidence` cites only the changed
  snapshot sections and leaves unchanged sections unannotated
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
