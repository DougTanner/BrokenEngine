<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-28T20:25:48.032Z","dependsOn":[]} -->
# Fix: `.agents/skills/progressive-disclosure-review` — main copies per-file `instruction-size` counts into the brief

## Context
- 2026-11-27, `claude/05c17d41-211a-4fa9-9442-cbd6a9f42321`: the
  progressive-disclosure review briefs for rounds 1-2 and the combined
  `/coherence-review` round-6 brief carried the per-file `instruction-size`
  counts inline instead of citing the static-check receipt row; proposed
  bounding: pass the planned net size and cite the receipt's `instruction-size`
  row so the reviewer reads the measured counts.
- 2026-11-28, `claude/7df2571a-c5d7-47f3-b164-7198cbe13509`: the
  `/progressive-disclosure-review` briefs of two runs (round 1; rounds 1 and 3)
  had the `instruction-size` row pasted inline; proposed bounding: pass a
  static-check receipt path and row selector with the verdict and net token
  count inline.
- 2026-11-28, `claude/f4c2a322-2cae-41de-894b-34e80e6cdbe1`: the combined
  `/coherence-review` round 1 and round 2 briefs forwarded five per-file counts
  twice; proposed bounding: pass the stated net size and the frozen review
  `Head` and let the reviewer obtain the row itself.

Observed text in the current tree:
- `.agents/skills/progressive-disclosure-review/SKILL.md` `## Inputs` lists
  `Baseline`, `Scope`, and `Stated net size`, then says "With `Stated net size`,
  use the `instruction-size` row from the Change Workflow `Run targeted
  pre-review checks` command (`-Head` for a committed head)" without saying who
  runs that command, while the region inventory just above it is a command the
  reviewer runs itself.
- `.agents/skills/progressive-disclosure-review/references/worker.md` step 4
  says "use its row, supplied as in step 1 for bridge runs", which a reader can
  take to mean main supplies the row contents.
- `.agents/skills/coherence-review/SKILL.md` `## Inputs` has combined mode carry
  every input each carried check's `## Inputs` requires, so the same wording
  reaches the combined `/coherence-review` brief.
- `.agents/scripts/Invoke-StaticChecks.ps1` produces the report-only
  `instruction-size` row (`netTokens` plus per-file `files`) and accepts
  `-Head`; its `review-round-scenarios` row writes under `Temp/` and reports
  `blocked` under a read-only sandbox, and can run up to
  `ReviewRoundScenarioDeadlineSeconds`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 34c239bc-a212-4e1f-ac2c-79e5501dff8c
- Worktree/branch UUID: f4c2a322-2cae-41de-894b-34e80e6cdbe1
- Session branch: claude/f4c2a322-2cae-41de-894b-34e80e6cdbe1
- Worktree: .claude\worktrees\BrokenEngine\f4c2a322-2cae-41de-894b-34e80e6cdbe1
- Landing ref: claude/f4c2a322-2cae-41de-894b-34e80e6cdbe1, which survives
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

Pre-staged choice: the three rows proposed two bounding mechanisms — main cites
a receipt path and row selector, or the reviewer obtains the row itself from
the stated net size and the frozen review `Head`. The author recommends the
second, the most recent observation's proposal, because it needs no receipt
plumbing; the fix session confirms it fits a read-only reviewer, given the
`review-round-scenarios` behavior `## Context` records.

## Critical files
- `.agents/skills/progressive-disclosure-review/SKILL.md`
- `.agents/skills/progressive-disclosure-review/references/worker.md`
- `.agents/skills/coherence-review/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `progressive-disclosure-review/SKILL.md` `## Inputs`,
  `progressive-disclosure-review/references/worker.md` step 4, and, only if the
  combined-mode inheritance needs it, `coherence-review/SKILL.md` `## Inputs`

## Out of scope
- The landed change the session produced
- Any change to `.agents/scripts/Invoke-StaticChecks.ps1` or its
  `instruction-size` row
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: a skill's `## Inputs` contract);
escalate if the fix reaches build/bootstrap coordination. Never embed
transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  a `/progressive-disclosure-review` brief, and a combined `/coherence-review`
  brief carrying it, states the net size without per-file `instruction-size`
  counts
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes
Routed by `/create-follow-up-plans` from the third
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` row of this key;
the rows were deleted when this Plan was written.
