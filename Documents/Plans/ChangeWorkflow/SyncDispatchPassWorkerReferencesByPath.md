<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T20:59:16.599Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — Main reads worker ref before sync dispatch

## Context

The `WorkflowIncidents` key (owner `.agents/skills/next-plan`, symptom `Main
reads delegated worker reference before sync dispatch`) reached three entries
across three distinct session branches:

- `2026-12-15`, `agy/23856179-283d-46db-bbba-2715c5cb510e`: `read_file` on
  `.agents/references/session-fork-point-repair.md`; main read the repair
  reference instead of letting the repair `implementer` consume it and return
  `baseline` and conflict disposition.
- `2026-12-15`, `agy/9f75e510-43ed-41e7-afd9-294762704e17`: `read_file` on
  `.agents/skills/compile/references/runtime-data-mode.md` (18,971 chars) and
  `.agents/references/session-fork-point-repair.md`; runtime data mode
  inspection belongs to `builder` and fork-point repair procedure belongs to
  `implementer`.
- `2026-12-16`, `agy/5b3c6cb6-aa5b-4eba-bc6d-1689819e475d`: `read_file` on
  `.agents/references/session-fork-point-repair.md` before
  `Repair-SessionForkPoint.ps1` `implementer` dispatches; bounding is to pass
  the reference path to `implementer` and consume the returned `baseline` and
  conflict disposition.

Current tree observations at baseline
`df8ba678bdfd58323b6c39bb4061e8b0f7ccaf97`:

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1:616-619` emits the
  `Repair-SessionForkPoint.ps1` sync row citing
  `.agents/references/session-fork-point-repair.md` without stating that main
  passes that path to `implementer` without reading it in main.
- `.agents/references/subagent-reporting.md:108-110` (`## Session baseline`)
  links to `.agents/references/session-fork-point-repair.md`, and `:145-146`
  (`## Pre-dispatch inventory and bounded reading`) forbids opening
  `references/worker.md` or worker-only references in main, while
  `Get-TranscriptProjection.ps1:134` (under
  `.agents/skills/next-plan-checkpoint-review/scripts/`) excludes
  `session-fork-point-repair.md` from `$script:MainOwnedReferenceDocs`.
- `.agents/references/session-fork-point-repair.md:9-11` identifies the
  `-Advance` sync row as run by an `implementer` but does not state that the
  document is worker-only and not read by main before dispatch.
- `.agents/skills/next-plan/SKILL.md` does not state that worker-only
  references cited by sync rows are passed by path to the delegated worker
  instead of opened in main.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: bc659c63-95f1-4520-a04b-e4e84f688791
- Worktree/branch UUID: 5b3c6cb6-aa5b-4eba-bc6d-1689819e475d
- Session branch: agy/5b3c6cb6-aa5b-4eba-bc6d-1689819e475d
- Worktree: .agy\worktrees\BrokenEngine\5b3c6cb6-aa5b-4eba-bc6d-1689819e475d
- Landing ref: agy/5b3c6cb6-aa5b-4eba-bc6d-1689819e475d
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
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Author's recommendation (subject to root-cause confirmation): prefer tightening
the sync-row emission in `.agents/scripts/Get-ChangeWorkflowSteps.ps1:616-619`
so the printed row explicitly tells main to pass
`.agents/references/session-fork-point-repair.md` by path to the `implementer`
without opening it in main, and tighten the minimal owning sentence in
`.agents/references/subagent-reporting.md` (`## Session baseline` or
`## Pre-dispatch inventory and bounded reading`) or
`.agents/references/session-fork-point-repair.md` rather than duplicating prose
across multiple files, following root `AGENTS.md` `Instruction changes`.

Exposure: workflow instruction prose and step-script sync-row text only. No
C++, GLSL, determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire,
affinity, threading, allocation, shader, build, or live-verification exposure.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/subagent-reporting.md`
- `.agents/references/session-fork-point-repair.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix, confined to:
  - `.agents/skills/next-plan/SKILL.md` (delegated reference handling around
    sync dispatches);
  - `.agents/references/subagent-reporting.md` (`## Session baseline` and
    `## Pre-dispatch inventory and bounded reading`);
  - `.agents/references/session-fork-point-repair.md` (opening worker-only
    caller/dispatcher note);
  - `.agents/scripts/Get-ChangeWorkflowSteps.ps1` (the
    `Repair-SessionForkPoint.ps1` sync row at `:616-619`).

## Out of scope

- The landed changes the observing sessions produced.
- Unrelated skills, scripts, or `AGENTS.md` files (including
  `$script:MainOwnedReferenceDocs` in `Get-TranscriptProjection.ps1` unless
  root-causing surfaces a re-plan).
- Adding any transcript path, transcript text, or absolute home path to the
  repository.

## Risk tier and invariants

- Expected Tier 2 (`.agents/references/risk-tiers.md`: scoped tool behavior and
  instruction edits under root `AGENTS.md` `Instruction changes` that alter
  agent behavior rather than only rewording unchanged behavior); escalate if
  the fix reaches build/bootstrap coordination or another Tier-3 surface.
- Invariants: main still passes
  `.agents/references/session-fork-point-repair.md` to the sync `implementer`
  and updates its recorded baseline from the returned `baseline`;
  `Repair-SessionForkPoint.ps1` behavior, schema, and conflict rules stay
  unchanged; no transcript path, transcript text, or home path enters the repo.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  when `Get-ChangeWorkflowSteps.ps1` emits the `Repair-SessionForkPoint.ps1`
  sync row, main passes `.agents/references/session-fork-point-repair.md` to
  the `implementer` by path without opening that file in main.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

- Consolidates the three-entry `WorkflowIncidents` key
  (`.agents/skills/next-plan` | `Main reads delegated worker reference before
  sync dispatch`) after deleting its three entry JSON files.
- `Find-DuplicatePlanCandidates.ps1` at baseline
  `df8ba678bdfd58323b6c39bb4061e8b0f7ccaf97` found zero duplicate live Plans.
