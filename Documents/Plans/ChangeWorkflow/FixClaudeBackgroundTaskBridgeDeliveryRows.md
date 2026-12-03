<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T00:43:22.470Z","dependsOn":[]} -->
# Fix: .agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1 — Claude background-task reads of completed Codex receipts produce no bridge-delivery rows

## Context

- 2026-11-30, `claude/c4fbcc4b-af9d-4230-b084-e7b900291fbb`:
  `Get-TranscriptProjection.ps1 -IncludeContextEnvelope` produced zero
  `bridge-delivery` rows for 12 completed receipts; the checkpoint reviewer
  matched receipts to launches and waits by hand.
- 2026-11-30, `claude/12455dd6-c0a9-4796-bbf4-1c937f9c7704`:
  `Get-TranscriptProjection.ps1 -IncludeContextEnvelope` on the checkpoint retry
  reported its span with `exclude=none` though a background-task read delivered
  the prior checkpoint's completed receipt; the retry reviewer inspected the
  prior handoff as run evidence.
- 2026-12-01, `claude/92eb189e-4947-46c0-890a-0ae05178d60d`:
  `Get-TranscriptProjection.ps1 -IncludeContextEnvelope` at the run checkpoint
  produced zero completed `bridge-delivery` rows for 32 completed receipts
  delivered through 12 Claude task-output reads; the reviewer matched receipts
  to reviewer invocations by opening individual records.

The script's header comment (the `bridge-delivery` row description) lists the
delivery channels it recognizes: a Claude `tool_result`, a Claude
`task-notification` `user` or `queued_command` `attachment` carrying
`<tool-use-id>`, and the `agy` `GENERIC` and `SYSTEM_MESSAGE` records. A Claude
tool call that reads a background task's output is not among them, and the
script contains no task-output handling.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 91c8234b-951b-407a-9078-e19371bb72b4
- Worktree/branch UUID: 92eb189e-4947-46c0-890a-0ae05178d60d
- Session branch: claude/92eb189e-4947-46c0-890a-0ae05178d60d
- Worktree: .claude\worktrees\BrokenEngine\92eb189e-4947-46c0-890a-0ae05178d60d
- Landing ref: claude/92eb189e-4947-46c0-890a-0ae05178d60d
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

## Critical files

- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
- `.agents/skills/next-plan-checkpoint-review/scripts/Test-GetTranscriptProjection.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  `bridge-delivery` header comment, `Find-BridgeOuterReceipt`,
  `Write-BridgeDeliveryProjection`, the Claude record handling that matches a
  delivery to its tracked bridge call, and test cases covering a Claude
  background-task output read of several completed receipts and a checkpoint
  retry whose prior receipt arrives through such a read, including that
  handoff's exclusion from `topResults`

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria

- The recorded symptoms no longer reproduce under the documented invocation:
  in a fixture where one Claude background-task read delivers several completed
  `broken-engine-codex-run/v2` receipts for tracked bridge calls, each receipt
  produces one `bridge-delivery` row attributed to its own bridge call; and on a
  checkpoint retry whose prior checkpoint's completed receipt arrives through a
  background-task read, the `checkpoint-span` row excludes that prior handoff
  instead of reporting `exclude=none`, and the checkpoint worker's normal
  exclude filter
  (`.agents/skills/next-plan-checkpoint-review/references/worker.md`
  `## Steps`) also removes that handoff from context-efficiency `topResults`;
  the retry fixture checks both, because the background read's result is
  measured under the read's own tool-use ID while `exclude-id` names the
  original bridge call's ID
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

Created by `/create-follow-up-plans` from the third
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` row of this key.
