<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T15:15:24.874Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — Main dispatches a locator brief missing required task-brief fields

## Context

Three Claude Code sessions dispatched a native subagent with a brief that left
out required fields:

- 2026-12-23, `claude/237f78e2-c3b3-473f-b474-de05b6de36d3`: a `locator`
  dispatch comparing an incoming Plan edit had no `Governing paths`,
  `Fixed decisions`, or `Acceptance`. Cost: required fields skipped.
- 2026-12-23, `claude/ff6ee0c2-a8d8-4ead-bb2f-21346688850f`: a `locator`
  dispatch gathering evidence before Plan review had no `Governing paths` or
  `Fixed decisions`. Cost: required fields skipped.
- 2026-12-24, `claude/87f9dbf4-2ecc-40e9-9ba2-8d7739ca68a4`: a `locator`
  dispatch and a `/create-follow-up-plans` `implementer` dispatch had no
  `Governing paths`. Cost: required field skipped, no rework seen.

No entry records rework, a wrong result, or a blocked worker. The case for a
fix is that the slip recurs although the rule is already written, and each
recurrence costs a checkpoint finding and an incident entry. That supports a
small check in an existing hook and nothing larger.

Read from the source when this Plan was written:

- The prose is already clear. `.agents/references/subagent-reporting.md`
  `## Task brief` says every delegation supplies the form and uses `none` for
  empty fields, and `.agents/skills/next-plan/SKILL.md` step 4 cites it. More
  prose would repeat a rule that main already has.
- Nothing refuses such a native dispatch. `.claude/settings.json` registers
  `.agents/scripts/Invoke-PreToolUseHook.ps1` for
  `Bash|PowerShell` and `Write|Edit|NotebookEdit` only, and the script exits 0
  for any other tool name.
- The Codex route already refuses one: `.agents/scripts/Invoke-Codex.ps1` exits
  1 for a launch brief with no line starting `Role:` or none starting
  `Governing paths:`.
- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
  prints `brief-missing` rows for an `Agent` call's `prompt`, for those same two
  labels only, and only after the run. It reports the slip and cannot prevent
  it.
- `.agents/references/change-workflow.md` allows delegation only by a
  `subagent_type` from its role table, each defined in
  `.claude/agents/<subagent_type>.md`.

Not confirmed: that a `PreToolUse` matcher for `Agent` fires in the installed
Claude Code and passes `tool_input.prompt` and `tool_input.subagent_type`. No
hook in this repository matches `Agent` yet.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: claude
- Conversation session ID: 0818caab-fa71-433a-8df7-a4129bb3ea5b
- Worktree/branch UUID: 87f9dbf4-2ecc-40e9-9ba2-8d7739ca68a4
- Session branch: claude/87f9dbf4-2ecc-40e9-9ba2-8d7739ca68a4
- Worktree: .claude\worktrees\BrokenEngine\87f9dbf4-2ecc-40e9-9ba2-8d7739ca68a4
- Landing ref: claude/87f9dbf4-2ecc-40e9-9ba2-8d7739ca68a4

  The recording session is the observing session, and worktree reuse moves its
  branch past its landing, so never review the ref itself: resolve it to the
  commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and pass that commit. When the ref is gone or the command prints nothing, run
  it with `<ref>` omitted. Review the result only when the commit is
  attributable to the observing session above alone; never review an aggregate
  or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above; it also requires the conversation session ID above.

## Design

First confirm the open point in `## Context` with one real dispatch, and
root-cause any difference from the current tree. Only when a transcript is
genuinely needed, in a new session run `/next-plan-review <review ref>` in
bounded friction mode with the client and conversation session ID above.

The recommended fix, as the author's proposal:

1. Register `Invoke-PreToolUseHook.ps1` for the `Agent` tool in
   `.claude/settings.json`, and add a branch for that tool to the script. The
   script already runs before tool calls and already fails open on its own
   errors, so no new script is needed.
2. Refuse the call when `prompt` lacks a line starting with any label of the
   `## Task brief` form. The message names every missing label at once and
   points to `## Task brief`, so one corrected dispatch is enough.
   Checking every label is recommended over the two that `Invoke-Codex.ps1`
   checks, because two of the three entries also lacked other labels and the
   form requires `none` for an empty field.
3. Check only that each label is present. Whether its value is right stays with
   main and the reviewers.
4. Judge only a `subagent_type` from the role table, so a host agent that needs
   no brief is never refused.
5. A refused call stays in the transcript, so `Get-TranscriptProjection.ps1`
   would still print `brief-missing` rows for it. Keep a refused and corrected
   dispatch from becoming a new friction finding, preferably with one exclusion
   in the checkpoint worker's step 4 list.

Before enabling the refusal, read the dispatch instructions of the skills that
launch native subagents and confirm none tells main to send a brief without one
of the labels. If one does, surface it for re-planning.

If the hook cannot see the `Agent` call or its prompt, make no change and report
that; do not add prose instead. If the fix lies outside `## In scope`, surface
it for re-planning instead of expanding scope.

## Critical files

- `.agents/scripts/Invoke-PreToolUseHook.ps1`
- `.claude/settings.json`
- `.agents/skills/next-plan-checkpoint-review/references/worker.md`

## In scope

- Root-cause investigation as `## Design` states
- `Invoke-PreToolUseHook.ps1`: the header comment, one `$script:Messages` entry
  or equivalent message, one check function, and the Claude Code tool-name
  branch that calls it
- `.claude/settings.json`: the `PreToolUse` registration for `Agent`
- `next-plan-checkpoint-review/references/worker.md`: the step 4 exclusion for a
  `brief-missing` row of a refused dispatch

## Out of scope

- The landed change the session produced
- `.agents/skills/next-plan/`, and new prose in `subagent-reporting.md`
- `Invoke-Codex.ps1` and `Get-TranscriptProjection.ps1`
- Antigravity CLI and Codex native dispatches: every recorded case is Claude
  Code
- Judging the content of a field
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior: one hook script and its registration);
escalate if the fix reaches build/bootstrap coordination. The hook keeps failing
open: an error inside it never blocks a dispatch. Its results for the tools it
inspects today do not change. Never embed transcript paths or home paths.

## Acceptance criteria

- In a Claude Code session with the change active, a `locator` dispatch without
  `Governing paths:` and `Fixed decisions:` is refused before the subagent
  starts, and the message names both labels.
- The same dispatch with every label present, using `none` for empty fields,
  starts normally.
- Given hook input on stdin, an `Agent` call whose `subagent_type` is not in the
  role table exits 0, and so does one with a complete brief whose fields span
  several lines.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The setup that produced the symptom was an ordinary `/next-plan` run. The
supplied evidence records no command sequence beyond the dispatches named in
`## Context`.
