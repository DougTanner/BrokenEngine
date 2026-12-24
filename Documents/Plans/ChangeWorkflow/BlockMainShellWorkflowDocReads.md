<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:33:17.455Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main bundles several skill documents into one oversized shell read

## Context

Three `/next-plan` runs loaded workflow documents into the main session through
shell reads, several per call, instead of one `Read` per document:

- 2026-12-23, `claude/1df16273-68dc-4a69-a7f4-a60e7c517a98`: one shell read
  joined all of `finalize-changes/SKILL.md`, the `## Inputs` of two skills, and
  the top of `RefactorCandidates.md`, 22269 characters and one threshold breach.
  Ten Bash `cat` calls over `.agents` Markdown were also seen, one returning
  16460 characters from four skills.
- 2026-12-23, `claude/ff6ee0c2-a8d8-4ead-bb2f-21346688850f`: `cat` of
  `claim-results.md` plus `subagent-reporting.md` returned 27863 characters, one
  threshold breach; `prepare-change/SKILL.md` 11147; `subagent-handoff.md` 8784;
  `plan-audit` plus `plan-simplicity-review` 7772.
- 2026-12-23, `claude/6a016ffa-0030-4941-a0f7-a043048ca0b6`: Bash `cat` of
  `compile` and `update-affected-code` returned 11408 characters; a loop over
  five review skills 19292; `next-plan-checkpoint-review` with
  `verify-acceptance` 6421.

The rule is already written. Root `AGENTS.md` `## Environment` tells the Claude
Code main session to read `.agents/` Markdown with `Read`, one document per
call. Commit 38aaad3ee added that sentence on 2026-12-22 for this same symptom.
It chose the sentence over a proposed hook check, and its message records that
nobody had yet measured whether sessions follow the rule. The three runs above
are that measurement: each entry landed on, or was recorded in, a tree holding
the sentence, and the reads continued.

Nothing enforces the rule. `.agents/scripts/Invoke-PreToolUseHook.ps1`
`Get-ElementViolation` has no check on read commands. Given a `Bash` `cat` of
two `SKILL.md` files, a `Bash` loop running `cat .agents/skills/$s/SKILL.md`, or
a `PowerShell` `Get-Content` of two `SKILL.md` files, each without `agent_id`,
the hook exits 0 and prints nothing.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: 5dbc2979-b639-4912-845f-a0403d92a5f1
- Worktree/branch UUID: 6a016ffa-0030-4941-a0f7-a043048ca0b6
- Session branch: claude/6a016ffa-0030-4941-a0f7-a043048ca0b6
- Worktree:
  .claude\worktrees\BrokenEngine\6a016ffa-0030-4941-a0f7-a043048ca0b6
- Landing ref: claude/6a016ffa-0030-4941-a0f7-a043048ca0b6. Worktree reuse moves
  this branch, so resolve it to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when it is gone or prints nothing. Review that commit only
  when its diff is limited to the observing session's files.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design

First confirm the friction from the current tree and `## Context`. Only when
the transcript is genuinely needed, run `/next-plan-review <review ref>` in
bounded friction mode in a new session, supplying the client and conversation
session ID above. If the fix proves to lie outside `## In scope`, surface it for
re-planning instead of widening scope.

Recommended fix: have the hook block these reads, because the instruction alone
has now been tried and root `AGENTS.md` `Instruction changes` prefers a hook
wherever a program can decide a rule. Block a Claude Code `Bash` or `PowerShell`
call when all of these hold:

- the input has no non-empty `agent_id`, so it comes from the main session; the
  hook's write-boundary check already tells main from a subagent this way;
- a command element's name is `cat`, `Get-Content`, `gc`, or `type`;
- one of its arguments names a `.md` path under `.agents/` or `.claude/skills/`,
  with either separator, relative or rooted. Match inside the word: the lexer
  keeps an unspaced PowerShell array as one word and leaves the comma on each
  word of a spaced one. It also keeps `$s` in `.agents/skills/$s/SKILL.md`, so
  the recorded loop form is caught;
- the read is not bounded: no `-TotalCount`, `-Head`, `-First`, `-Tail`, or
  `-Last` argument, and no pipe after the command.

Block one document as well as several, because the rule names `Read` for both
and a check for several is avoided by splitting the call. The message names the
form to use: one `Read` call per document, when its step needs it.

If the hook already passes `agent_id` to its shell checks when this Plan runs,
as a check for main-session diffs would need, reuse that instead of adding a
second route.

Limits accepted on purpose: `sed`, `head`, a piped or bounded read, and a path
held wholly in a variable stay allowed. A read redirected to a file is blocked,
since no workflow step asks main for one.

## Critical files

- `.agents/scripts/Invoke-PreToolUseHook.ps1`

## In scope

- Root-cause confirmation as `## Design` states.
- In `.agents/scripts/Invoke-PreToolUseHook.ps1`: the new check, its
  `$script:Messages` entry, its call from `Get-ElementViolation`, the `agent_id`
  read for shell calls, and the header comment's list of blocked forms.

## Out of scope

- `.agents/scripts/AgentShellLexer.psm1`, hook registration, and all instruction
  prose; the `AGENTS.md` rule stays as written.
- Codex and Antigravity CLI sessions: the rule covers Claude Code only.
- Whether a `Read` came at the right step or repeated an earlier one; the
  checkpoint review keeps judging that.
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 2: the fix changes which commands the hook blocks, which is scoped tool
behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It touches no
Tier 3 surface.

The hook runs on every agent shell command, so try the change on a copy of the
hook beside a copy of `AgentShellLexer.psm1` under `Temp/` before editing the
tracked file. An unexpected error must still let the command run, and every
other command keeps its present result.

## Acceptance criteria

Send each command to the hook on standard input as
`{"tool_name":"<tool>","tool_input":{"command":"..."},"cwd":"..."}`, where `cwd`
is the worktree root. Exit 2 blocks the command and 0 allows it. `<a>` is
`.agents/skills/compile/SKILL.md` and `<b>` is
`.agents/references/risk-tiers.md`.

| Tool | `command` | `agent_id` | Exit |
|---|---|---|---|
| Bash | `cat <a> <b>` | absent | 2 |
| Bash | `cat <a>` | absent | 2 |
| Bash | `for s in compile sweep; do cat .agents/skills/$s/SKILL.md; done` | absent | 2 |
| PowerShell | `Get-Content <a>, <b> -Raw` | absent | 2 |
| PowerShell | `Get-Content <a>,<b> -Raw` | absent | 2 |
| Bash | `cat <a> <b>` | `a1` | 0 |
| PowerShell | `Get-Content <a> -TotalCount 20` | absent | 0 |
| Bash | `cat <a> \| head -20` | absent | 0 |
| Bash | `cat Common/Common.h` | absent | 0 |
| Bash | `cat Temp/notes.md` | absent | 0 |

- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

The hook limits how documents are loaded, not how many: reading several skills
one `Read` at a time before any is needed stays a checkpoint finding.
