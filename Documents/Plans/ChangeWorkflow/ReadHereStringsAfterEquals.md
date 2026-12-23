<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T22:05:13.308Z","dependsOn":[],"tier":2} -->
# Fix: AgentShellLexer.psm1 — PowerShell here-strings misread after `=`

## Context

`.agents/scripts/AgentShellLexer.psm1` splits a shell command into words for
`.agents/scripts/Invoke-PreToolUseHook.ps1`, which blocks forbidden commands
such as `cd`, and for `.agents/scripts/Invoke-SubdirectoryAgentsHook.ps1`. It
misreads some PowerShell here-strings (`@'...'@`, `@"..."@`), so the first hook
can let a forbidden command run, or block a command that is allowed.

Confirmed root cause, both parts in `ShellLexer.ReadWord` (line 206):

- The here-string test (lines 211-224) runs only at the start of a word.
  PowerShell also starts a here-string directly after `=`, `:`, `,`, or `]`
  inside what this tokenizer reads as one word, as in `$x=@'`. There the loop
  below the test reads the quote as a plain one, so an apostrophe in the text
  ends the quoted string early.
- For an empty here-string, line 217 passes `Append` a length of -1, which
  throws.

When the tokenizer throws, the hook allows the command: its `catch` (lines
397-401) exits 1, which still runs the call.

Reproduced by sending each command to `Invoke-PreToolUseHook.ps1` on standard
input as
`{"tool_name":"PowerShell","tool_input":{"command":"..."},"cwd":"..."}`, where
`cwd` is the worktree root. `\n` is a line break. Exit 2 blocks the command, 0
allows it:

| `command` | Exit today | Correct |
|---|---|---|
| `$x=@'\ndon't\n'@; cd foo` | 1, `unterminated quote` | 2 |
| `$x=@"\nA 5" gap\n"@; cd foo` | 1, `unterminated quote` | 2 |
| `$x+=@'\ndon't\n'@; cd foo` | 1, `unterminated quote` | 2 |
| `[string]@'\ndon't\n'@; cd foo` | 1, `unterminated quote` | 2 |
| `Foo -B:@'\ndon't\n'@; cd foo` | 1, `unterminated quote` | 2 |
| `Foo 'a',@'\ndon't\n'@; cd foo` | 1, `unterminated quote` | 2 |
| `$x = @'\n'@; cd foo` | 1, the `Append` error | 2 |
| `$x=@'\nit's\ncd foo\nthat's all\n'@` | 2 | 0 |
| `@{key=@'\nit's\ncd foo\nthat's all\n'@}` | 2 | 0 |
| `$x = @'\nit's\ncd foo\nthat's all\n'@` | 0 | 0 |

Measured on this machine's main-session transcripts for this repository: of 380
distinct valid PowerShell commands holding a here-string opening, the tokenizer
threw on 9 and found different here-strings than PowerShell's own parser on 36.

## Design

Recommended: move the here-string case into the `ReadWord` loop, as its first
case.

- Apply it for PowerShell when `@` is followed by a quote that
  `IsHereStringStart` accepts, and the `@` is the first character of the word or
  follows `=`, `:`, `,`, `]`, or `+`. After a letter PowerShell reads `@'` as
  part of a bare word, as in `echo a@'`.
- Append the text to the word's `Value` and one U+0001 to its `View`, as today,
  move past the closing `'@` or `"@`, and continue the loop instead of
  returning.
- Use a length of 0 when the here-string is empty.
- Keep the `IsSplat` test before the loop, and keep throwing
  `unterminated here-string`.

A trial of this design gave the "Correct" column for every row above. On the 380
commands it threw on none and found the same here-strings as PowerShell's parser
in all of them.

Not recommended: replacing the tokenizer with PowerShell's parser for PowerShell
commands. Both hooks read this module's word and element fields, so that would
rewrite far more than the defect needs.

## Critical files

- `.agents/scripts/AgentShellLexer.psm1`

## In scope

- `ShellLexer.ReadWord`: its here-string case.

## Out of scope

- Every other member and function of `AgentShellLexer.psm1`, and how it reads
  Bash.
- `Invoke-PreToolUseHook.ps1` and `Invoke-SubdirectoryAgentsHook.ps1`: their
  rules, messages, and allowing a command when the tokenizer throws.
- Any transcript path or transcript text in the repository.

## Acceptance criteria

Run `Invoke-PreToolUseHook.ps1` once per command with the input form in
`## Context`:

- Each command in the `## Context` table gives its "Correct" exit code.
- `$x=@'\nabc; cd foo`, which has no closing `'@`, still exits 1, and
  `Foo @args; cd foo` still exits 2.
- The Bash command `cat <<'EOF'\ndon't\nEOF\ncd foo`, sent with `tool_name`
  `Bash`, still exits 2.

The static-checks runner, invoked as `.agents/references/change-workflow.md`
`#### Step 5 — Run targeted pre-review checks` documents it, reports every row
the change triggers passing.

## Notes

Tier 2: the fix changes which commands the hooks block, which is scoped tool
behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It changes no
hook rule and touches no Tier 3 surface. The hooks run on every agent shell
command, so try the edited module on a copy beside a copy of
`Invoke-PreToolUseHook.ps1` under `Temp/` before editing the tracked file.

Origin: found while preparing a change to
`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`,
which uses this module for Bash commands only. How the module reads PowerShell
text is outside that change's boundary, and no acceptance criterion of it covers
this. The defect came with the here-string case in commit 05e68dc54.
