<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:54:38.209Z","dependsOn":[],"tier":2} -->
# Fix: Get-TranscriptProjection.ps1 — Codex launches missed or invented around multi-line text

## Context

`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
prints a `bridge-launch` row for each shell command that launches Codex. When
the same command also saves a multi-line text, the row can be missing, or
appear for a launch that never ran.

Confirmed root cause: `Split-ShellCommands` (line 419) knows only plain quotes.
It has no case for a PowerShell here-string (`@'...'@`, `@"..."@`) or a Bash
heredoc (`<<'EOF'`), so it reads the lines inside one as shell code:

- A lone apostrophe in the text (a double quote in a `@"` here-string) opens a
  quoted string that runs past the end of the text and swallows the launch.
- A heredoc line that spells out a launch is read as a real launch.

`Parse-BridgeCommand` (line 617) gets its commands only from that function, and
the caller (line 997) relies on its answer. A missed launch also loses its
`bridge-stub` and `bridge-delivery` rows, and a missed
`next-plan-checkpoint-review` launch is left out of the `checkpoint-span`
calculation. An invented launch adds a false row and can move that span.

Reproduced with a synthetic Claude transcript, one `tool_use` per record. "The
launch" is
`pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-Codex.ps1 -Skill repo-code-review -Worktree 'C:/w' -PromptFile 'Temp/p.md' -OutFile 'Temp/o.md'`,
on its own line after the text is saved to `Temp/p.md`:

| Tool | `command` | `bridge-launch` today | Correct |
|---|---|---|---|
| PowerShell | `@'` text `The change.`, then the launch | yes | yes |
| PowerShell | `@'` text `The change's diff.`, then the launch | no | yes |
| PowerShell | `@"` text `A 5" gap.`, then the launch | no | yes |
| Bash | `<<'EOF'` text `The change.`, then the launch | yes | yes |
| Bash | `<<'EOF'` text `The change's diff.`, then the launch | no | yes |
| Bash | `<<'EOF'` text that is the launch line, nothing after it | yes | no |

## Design

Recommended: replace the body of `Split-ShellCommands` with calls to the shared
shell tokenizer `.agents/scripts/AgentShellLexer.psm1`, which already reads
here-strings and heredocs and serves the hook scripts. This removes a second
tokenizer instead of growing it.

- Import the module beside `AgentTranscriptCommon.psm1`.
- Keep the function's signature and result, a list of string lists, so
  `Parse-BridgeCommand` stays unchanged. For each token list from
  `Get-ShellTokenLists`, take the elements from `Get-ShellElements` and return
  each element's word `Value`s.
- Assign the `Get-ShellElements` result to a variable before looping over it.
  It returns its list wrapped in one outer array, so looping over the call
  directly yields one item.
- The tokenizer throws on text it cannot read, such as an unterminated quote.
  Catch that in `Split-ShellCommands` and return no commands, so one malformed
  command does not end the whole projection.

A trial of this design gave the "Correct" column for every row above. It also
kept the rows for a launch inside `-Command "& '...'"`, a launch assigned with
`$r = & ...`, a Bash launch with a leading `NAME=value` and a pipe, and a
`-Wait` call. On six real session transcripts it printed the same `bridge-*`
and `checkpoint-span` rows as the current script.

Not recommended: adding here-string and heredoc cases to the existing function,
which would keep two tokenizers to maintain.

## Critical files

- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- `Split-ShellCommands`, and the module import it needs.

## Out of scope

- `.agents/scripts/AgentShellLexer.psm1` and the hook scripts that use it.
- `Parse-BridgeCommand` and `Parse-BridgeArguments`.
- `Get-AllowedShellReadPath`, the `brief-missing` and `match` rows, and every
  row format.
- Any transcript path or transcript text in the repository.

## Acceptance criteria

Run the script once on a synthetic transcript under `Temp/`:

- Each command in the `## Context` table gives its "Correct" result.
- A launch through `-Command "& '...'"`, a launch assigned with `$r = & ...`, a
  Bash launch with a leading `NAME=value`, and a `-Wait` call still print their
  `bridge-launch` or `bridge-wait` row.
- A command that names `Invoke-Codex.ps1` and has an unterminated quote does not
  stop the run: it exits 0 and prints `checkpoint-span`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  Step 5 — Run targeted pre-review checks documents it, reports every row the
  change triggers passing.

## Notes

Tier 2: the fix changes which rows one tool prints, which is scoped tool
behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It touches no
build, landing, or claim coordination. It is not Tier 1, because the output
changes.

Origin: found while preparing a separate change to the same script's
`brief-missing` row, and left out of it because the tokenizer is a different
cause. No acceptance criterion of that change covers it.
