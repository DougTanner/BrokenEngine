<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T18:49:37.799Z","dependsOn":[],"tier":2} -->
# Fix: Get-TranscriptProjection.ps1 — false `brief-missing` row on a Codex launch that shares its brief

## Context

2026-12-23, session branch `claude/efa1885e-24e9-4996-b8e2-30d1e32873e8`,
transcript record 1047: the projection printed `brief-missing command Role:`
for a valid Codex launch, and the checkpoint reviewer checked the joined brief
by hand to rule out a dispatch mistake.

That record is one PowerShell call that does two things: it saves a
here-string to the `-PromptFile` path, then runs `Invoke-Codex.ps1` with
`-PromptFile` and `-SharedPromptFile`. The here-string holds `Skill:`,
`Objective:`, `Scope:`, and `Governing paths:`; `Role:` is in the shared file.
`.agents/references/codex-bridge.md` `## Inputs` defines this split: the two
files together are the launch's task brief.

Confirmed root cause, in
`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`:

- The brief check (`$briefMissing`, lines 1076-1113) judges the text of each
  tool-call field alone. It never opens or joins prompt files. Two or more
  `$script:BriefLabels` lines make a `command` field count as a brief, so the
  here-string is judged as if it were the whole brief.
- The check exempts only file-write tools (`$isFileWriteTool`, line 1071). The
  header comment gives the reason: `Invoke-Codex.ps1` refuses a launch brief
  that fails either requirement. That reason holds equally for a shell command
  that itself launches Codex, but such a command is not exempt.
- `Parse-BridgeArguments` (lines 559-621) has no `-SharedPromptFile` case, so
  nothing in the script knows the launch has a second brief file.

`.agents/scripts/Invoke-Codex.ps1` lines 1524-1537 check the joined bytes and
exit 1 when `Role:` or `Governing paths:` is absent, so a launch that started
cannot lack either line.

Reproduced with a synthetic transcript of three `assistant` records, each one
PowerShell `tool_use`:

| Record's `command` | Rows today |
|---|---|
| here-string without `Role:` saved to a file, then the launch | `bridge-launch` and `brief-missing command Role:` |
| the same here-string saved to a file, no launch | `brief-missing command Role:` |
| the launch alone | `bridge-launch` only |

Session provenance (machine-local; not reproducible after cleanup):

- Client: claude
- Conversation session ID: 7f673faa-8729-4d6e-8cea-727ad34c6da0
- Worktree/branch UUID: efa1885e-24e9-4996-b8e2-30d1e32873e8
- Session branch: claude/efa1885e-24e9-4996-b8e2-30d1e32873e8
- Worktree: .claude\worktrees\BrokenEngine\efa1885e-24e9-4996-b8e2-30d1e32873e8
- Landing ref: claude/efa1885e-24e9-4996-b8e2-30d1e32873e8

The root cause is confirmed above, so the fix needs no transcript review.

## Design

Recommended: print no `brief-missing` row for a field of a tool call that
`Parse-BridgeCommand` recognized as a launch (`Kind` of `launch`). The function
that holds the check already parses the command before the check runs, so record
that result in a flag initialized to `$false` for every call, and test it beside
`$isFileWriteTool`. The launcher already enforces the requirement, so no real
omission is hidden.

Not recommended: teaching the script to read or join the `-SharedPromptFile`
file. The projection reads only the transcript, and a `Temp/` file can change
or disappear after the launch.

Update the `brief-missing` paragraph of the header comment (lines 42-50) to name
the launch exemption with the file-write one.

## Critical files

- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- The `$briefMissing` check and the launch branch that feeds it, in the function
  that prints the rows of one tool call.
- The `brief-missing` paragraph of the header comment.

## Out of scope

- `Invoke-Codex.ps1` and the `-SharedPromptFile` brief split.
- `match` rows, which keep requiring `Role:` and `Governing paths:` in one
  field.
- A shell command that writes a partial brief without launching Codex. Its row
  stays; the reviewer opens the record to dismiss it, as the header comment
  says.
- Native `Agent` and `invoke_subagent` prompts, which stay fully checked.
- Any transcript path or transcript text in the repository.

## Acceptance criteria

Run the script on a synthetic transcript under `Temp/`:

- A PowerShell call that saves a here-string without `Role:` and then launches
  with `-PromptFile` and `-SharedPromptFile` prints its `bridge-launch` row and
  no `brief-missing` row.
- The same here-string saved without a launch still prints
  `brief-missing command Role:`.
- An `Agent` call whose `prompt` lacks `Role:` still prints
  `brief-missing prompt Role:`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  Step 5 — Run targeted pre-review checks documents it, reports every row the
  change triggers passing.

## Notes

Tier 2: the fix changes what one tool prints, which is scoped tool behavior in
`.agents/references/risk-tiers.md` `### Risk tiers`. It touches no build,
landing, or claim coordination. It is not Tier 1, because the output changes.
