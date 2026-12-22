<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T23:15:17.183Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main loads several whole workflow documents through one shell call

## Context

Recorded symptom: "Main loads whole workflow documents through shell cat,
several per call, instead of one capped Read per document when its step needs
it".

- 2026-12-19, `claude/c033379a-bbc2-4de3-b1a0-a4cf68565888`: `cat` of
  `claim-results.md` plus `prepare-change/SKILL.md` returned 25824 characters;
  `subagent-reporting.md` plus `subagent-handoff.md`, 21798;
  `run-checkpoint.md` plus `finalize-changes/SKILL.md`, 21356. Five more
  single-file `cat` reads of skill files were not measured.
- 2026-12-21, `claude/49d7965d-c796-4aad-a8d3-3e7c82351f6b`:
  `finalize-changes/SKILL.md` and `run-checkpoint.md` in one shell call returned
  20780 characters, although the checkpoint needed only the second.
- 2026-12-22, `claude/6a016ffa-0030-4941-a0f7-a043048ca0b6`: two
  `Get-Content -Raw` calls over four `SKILL.md` files each returned 24588
  characters (`glsl-review`, `agent-harness`, `comment-review`,
  `coherence-review`) and 17022 (`update-vcxproj`, `compile`,
  `update-affected-code`, `update-claude-docs`).

Cause confirmed in the current tree: the rule exists only as prose.
`.agents/references/subagent-reporting.md`
`## Pre-dispatch inventory and bounded reading` lets main read a public
`SKILL.md` or small reference whole once per checkpoint span via
`Read`/`read_file`, but `.agents/scripts/Invoke-PreToolUseHook.ps1`
`Get-ElementViolation` has no check on read commands. Given a `PowerShell` input
with `Get-Content` over two `SKILL.md` files, and a `Bash` input with `cat` over
`finalize-changes/SKILL.md` and `run-checkpoint.md`, the hook exits 0 with no
message. The violation is found only afterwards, by the end-of-run checkpoint.

Session provenance (machine-local; not reproducible after cleanup):

- Client: claude
- Conversation session ID: ce63d5c7-a47d-413d-8a10-36f9bfd31193
- Worktree/branch UUID: 6a016ffa-0030-4941-a0f7-a043048ca0b6
- Session branch: claude/6a016ffa-0030-4941-a0f7-a043048ca0b6
- Worktree: .claude\worktrees\BrokenEngine\6a016ffa-0030-4941-a0f7-a043048ca0b6
- Landing ref: claude/6a016ffa-0030-4941-a0f7-a043048ca0b6. Resolve it to the
  commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and review that commit, only when its diff is limited to that session's files.
  When the ref is gone or the command prints nothing, run it without `<ref>`.
- Run any review before `/cleanup-worktrees` removes that worktree.

## Design

Recommended: enforce the existing rule in the hook and leave the prose alone,
because a program can decide it and root `AGENTS.md` `Instruction changes`
prefers a script there. The cause is confirmed above, so the transcript is not
needed. Only if it proves necessary, run `/next-plan-review <review ref>` in
bounded friction mode with the client and conversation session ID above.

Add one check to `Invoke-PreToolUseHook.ps1` that blocks a shell call when all
of these hold:

- The input is Claude Code `Bash` or `PowerShell` with an absent or empty
  `agent_id`, so it comes from the main session. The hook already uses
  `agent_id` this way for its write boundary. Subagents stay free to read their
  worker files by shell.
- The command word is a whole-file reader: `cat`, `Get-Content`, `gc`, or
  `type`.
- An argument names a workflow document: a `.md` path under `.agents/skills/`,
  `.claude/skills/`, or `.agents/references/`, in either separator, relative or
  rooted. The lexer leaves a trailing comma on each word of a spaced PowerShell
  array (`a.md, b.md`) and keeps an unspaced array in one word, so match the
  path inside the word instead of testing how the word ends.
- The read is not bounded: no `-TotalCount`, `-Head`, `-First`, `-Tail`, or
  `-Last` argument, and no pipe after the reader.

Block a single document as well as several. The rule names `Read` for every
whole read, the first entry includes single-file `cat` reads, and a
several-only check would be avoided by splitting the call. The message should
name the correct form: read one workflow document per `Read` call, when its step
needs it.

Reuse the existing lexer elements and `$script:Messages`, and add the new form
to the script's header comment. Reads the lexer cannot see, such as a loop
variable or a quoted inner `pwsh -Command`, stay allowed, as the header already
states for every other rule. If the fix turns out to need a file outside
`## In scope`, surface it for re-planning.

## Critical files

- `.agents/scripts/Invoke-PreToolUseHook.ps1`

## In scope

- `Invoke-PreToolUseHook.ps1`: the header comment, `$script:Messages`, one new
  test function, its call from `Get-ElementViolation`, and passing whether the
  call is from the main session through `Get-ShellRuleViolation` from the Claude
  Code `Bash`/`PowerShell` branch.

## Out of scope

- Codex and Antigravity CLI: every entry is from a Claude Code session, and
  Codex reads files through its shell.
- Whether a `Read` came at the right step, or repeated an earlier one; the
  checkpoint review keeps judging that.
- `Get-TranscriptProjection.ps1`, its allowlist and its cap.
- `AgentShellLexer.psm1`, hook registration, and all instruction prose.
- The landed change the recording session produced.

## Risk tier and invariants

Tier 2: scoped tool behavior in one hook script, which changes what agents can
run. It does not touch build or bootstrap coordination; escalate if it does.

- The hook still fails open on an unexpected error.
- Every command the hook allows or blocks today, other than the new form, keeps
  its result.
- No transcript path, transcript text, or home path enters the repository.

## Acceptance criteria

Settle the first three by piping hook JSON to
`pwsh -NoProfile -File .agents/scripts/Invoke-PreToolUseHook.ps1` and reading
the exit code; add no test file.

- Without `agent_id`, each of these exits 2 with the new message: a `Bash`
  `cat` of two workflow documents, a `Bash` `cat` of one, and a `PowerShell`
  `Get-Content <a>, <b> -Raw` with and without the space after the comma.
- The same inputs with a non-empty `agent_id` exit 0.
- Without `agent_id`, each of these exits 0: `Get-Content` of a workflow
  document with `-TotalCount`, one piped to `Select-String`, `cat` of a source
  file, and `cat` of a `Temp/` file.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The hook limits how documents are loaded, not how many. Reading eight skills
one `Read` at a time before any is needed would still break the prose rule and
still be a checkpoint finding.
