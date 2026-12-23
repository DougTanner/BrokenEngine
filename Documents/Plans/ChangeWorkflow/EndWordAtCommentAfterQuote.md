<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:22:58.182Z","dependsOn":[],"tier":2} -->
# Fix: AgentShellLexer.psm1 — a comment touching a closing quote is read as text

## Context

`.agents/scripts/AgentShellLexer.psm1` splits a shell command into words for
`.agents/scripts/Invoke-PreToolUseHook.ps1`, which blocks forbidden commands
such as `cd`, and for `.agents/scripts/Invoke-SubdirectoryAgentsHook.ps1`.
PowerShell can start a comment directly after a string's closing quote, as in
`$x = 'a'#don't`. The tokenizer reads that comment as part of the word.

Confirmed root cause: the loop in `ShellLexer.ReadWord` goes on with the same
word after `ReadSingleQuoted` or `ReadDoubleQuoted` returns, and only
`ShellLexer.ReadTokens` reads `#` as a comment, at the start of a word. An
apostrophe or quotation mark in the comment then opens a string that never
closes, and the tokenizer throws `unterminated quote`. The hook's `catch` exits
1, which still runs the call, so the whole command goes unchecked. Without a
quote in the comment, the comment's text is checked as commands instead.

PowerShell does not always start a comment there. Its parser gives:

| Text before the `#` | Comment |
|---|---|
| `'a'` or `"a"` as a whole word, also after `=` and a space or after `&` | yes |
| `'a','b'`, `b,'a'`, `$y,'a'` | yes |
| `-B:'a'` | yes |
| `$x='a'` as a statement | yes |
| `$y='a'` as an argument (`Foo $y='a'`) | no |
| `b'a'`, `b='a'`, `b:'a'`, `--b:'a'`, `-B='a'`, `$y'a'`, `'a'b'c'` | no |
| ``b`,'a'`` (escaped comma) | no |

Observed by sending each command to `Invoke-PreToolUseHook.ps1` on standard
input as
`{"tool_name":"PowerShell","tool_input":{"command":"..."},"cwd":"..."}`, where
`cwd` is the worktree root. `\n` is a line break. Exit 2 blocks the command, 0
allows it, 1 is an error that allows it:

| `command` | Exit today | Correct |
|---|---|---|
| `$x = 'a'#don't\ncd foo` | 1 | 2 |
| `$x = "a"#don't\ncd foo` | 1 | 2 |
| `Foo 'it''s'#don't\ncd foo` | 1 | 2 |
| `Foo 'a','b'#don't\ncd foo` | 1 | 2 |
| `Foo -B:'a'#don't\ncd foo` | 1 | 2 |
| `& 'a'#don't\ncd foo` | 1 | 2 |
| `$x = 'a'#c; cd foo` | 2 | 0 |
| `Foo 'a'#c; cd foo` | 2 | 0 |

How often it happens: none of 386 distinct real PowerShell commands, all holding
a here-string opening, has this form. The defect is proven by constructed
commands only.

## Design

Recommended: in the `ReadWord` loop, end the word after a quoted string when the
shell is PowerShell, the next character is `#`, and the word's raw text before
the opening quote matches ``^$|(?<!`),$|^-[A-Za-z]+:$``. That is: nothing, an
unescaped comma, or a parameter name with its colon. `ReadTokens` then reads the
comment as it does today.

- Take the raw text before calling `ReadSingleQuoted` or `ReadDoubleQuoted`; the
  two quote branches can become one that holds the test once.
- Do not end the word at every closing quote. `b'a'c` is one word to PowerShell,
  and callers split comma lists such as `'a','b'` out of one word.
- Do not end it at every `#` after a quote. For `Foo b='a'#c; cd foo` that would
  hide a `cd` that PowerShell runs and the hook blocks today.
- Accepted limit: `$x='a'#don't` without spaces, and strings after an operator
  or a hash-table key (`'b'+'a'`, `-replace'a'`, `@{k='a'`), keep today's
  result.
  `ReadWord` cannot tell the statement `$x='a'` from the argument in
  `Foo $y='a'`, and guessing wrong would hide a command.

A trial of this rule gave the "Correct" column for every row above, kept the
result of every "no" row in the first table, and gave the same tokens as before
for all 386 real commands.

## Critical files

- `.agents/scripts/AgentShellLexer.psm1`

## In scope

- `ShellLexer.ReadWord`: its single-quote and double-quote branches.

## Out of scope

- Every other member and function of `AgentShellLexer.psm1`, the here-string
  case of `ReadWord`, and how the module reads Bash.
- A comment touching anything other than a closing quote, such as
  `$x = $y.Z#don't` or `$x = $y[0]#don't`. These fail the same way.
- `Invoke-PreToolUseHook.ps1` and `Invoke-SubdirectoryAgentsHook.ps1`: their
  rules, messages, and allowing a command when the tokenizer throws.

## Acceptance criteria

Run `Invoke-PreToolUseHook.ps1` once per command with the input form in
`## Context`:

- Each command in the second `## Context` table gives its "Correct" exit code.
- These still exit 2: `Foo b='a'#c; cd foo`, `Foo $y='a'#c; cd foo`,
  `Foo 'a'b'c'#c; cd foo`, and ``Foo b`,'a'#c; cd foo``.
- The Bash command `echo 'a'#c; cd foo`, sent with `tool_name` `Bash`, still
  exits 2.

The static-checks runner, invoked as `.agents/references/change-workflow.md`
`#### Step 5 — Run targeted pre-review checks` documents it, reports every row
the change triggers passing.

## Notes

Tier 2: the fix changes which commands the hook blocks, which is scoped tool
behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It touches no
Tier 3 surface. The hooks run on every agent shell command, so try the edited
module on a copy beside a copy of `Invoke-PreToolUseHook.ps1` under `Temp/`
before editing the tracked file.

Origin: found while reviewing a change to the here-string case of `ReadWord`.
Ordinary quoted strings are outside that change's boundary, no acceptance
criterion of it covers them, and the defect is in the module as committed at
0f69b00b5, before that change.
