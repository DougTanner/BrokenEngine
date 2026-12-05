<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T13:23:47.677Z","dependsOn":[]} -->
# Fix: .agents/references/codex-bridge.md — main reads full bridge stdout for passing review handoffs instead of selecting the receipt, `Status`, `Findings`, and `Residuals` lines

## Context

- 2026-11-28, `claude/96fc49bb-8822-409c-925b-79307fb67929`, selector:
  whole-output reads of four passing bridge runs; observed: unmeasured
  characters of complete handoffs entered main; bounding noted: search the
  output for the receipt, `Status`, `Findings`, and `Residuals` lines and keep
  the out-file path for review details.
- 2026-12-01, `claude/92eb189e-4947-46c0-890a-0ae05178d60d`, selector: full
  Claude task output of the round-6 `Invoke-Codex.ps1 -Wait` batch; observed:
  10,891 characters entered main; bounding noted: return each receipt, finding
  rows, and actionable residuals with out-file selectors for the full handoffs.
- 2026-12-04, `claude/cc811853-0469-4bd2-8f38-acf67c8ae2d2`, selector: one
  PowerShell batch of `Invoke-Codex.ps1 -Wait` calls (the launcher takes one
  run identifier per call) over four passing `/external-skill-creator`
  validate runs; observed: 10,984 characters of complete handoffs entered
  main; bounding noted: return each receipt, `Status`, `Findings`, and
  actionable `Residuals` with the output-file path for the full handoff.

Observed mechanism (current tree, not yet confirmed as the root cause):
`.agents/references/codex-bridge.md` step 3 states that a `completed` receipt
includes the findings on stdout, and `.agents/scripts/Invoke-Codex.ps1`
(`.NOTES` one-call contract, and the `completed` branch of the wait that
writes `--- findings ---` and then the out-file's bytes verbatim to stdout)
delivers every completed run's whole handoff into the calling shell. Nothing
in the bridge's steps lets main take only the receipt and the decisive
handoff fields of a passing run while leaving the rest in the out file.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 747bad70-dd6c-4669-9b93-ec07f70df1eb
- Worktree/branch UUID: cc811853-0469-4bd2-8f38-acf67c8ae2d2
- Session branch: claude/cc811853-0469-4bd2-8f38-acf67c8ae2d2
- Worktree: .claude\worktrees\BrokenEngine\cc811853-0469-4bd2-8f38-acf67c8ae2d2
- Landing ref: claude/cc811853-0469-4bd2-8f38-acf67c8ae2d2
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

The author recommends deciding first whether the fix belongs in the bridge's
instructions (how main consumes a `completed` result) or in the launcher's
`completed` output (what reaches stdout), since the observed mechanism spans
both; the full handoff must stay reachable through the receipt's `outFile`.

## Critical files

- `.agents/references/codex-bridge.md`
- `.agents/scripts/Invoke-Codex.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above:
  `codex-bridge.md` `## Steps` step 3 (and step 4's resume) and `## Rules`,
  and the `Invoke-Codex.ps1` `.NOTES` one-call contract and the `completed`
  receipt branch of the wait

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo
- Receipt schema, retry, stall, malformed, or failed-run handling in
  `Invoke-Codex.ps1`

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths. The
receipt line and the full handoff in the receipt's `outFile` stay available to
main and to every consumer of a `completed` run.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation: a
  `completed` passing bridge run delivers main only its receipt, the existing
  `--- findings ---` separator line, `Status`, `Findings`, actionable
  `Residuals`, and every decision field its routed skill's handoff defines
  (such as `/next-plan-checkpoint-review`'s `Run checkpoint` and
  `Context-efficiency verdict` lines), with the out-file path for the full
  handoff; a verdict line replaces `Findings` and `Residuals` only when the
  run has no finding and no actionable residual
- A passing `/next-plan-checkpoint-review` bridge run delivers main compact
  output that keeps the `--- findings ---` separator line, and
  `Get-TranscriptProjection.ps1` projects that compact completion as
  `findings=yes` and, on a checkpoint retry, still excludes the prior
  checkpoint's completed handoff; a `NEEDS_ACTION` checkpoint bridge run
  whose `Context-efficiency verdict` is `skipped (<code>)` delivers that
  verdict line to main
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
