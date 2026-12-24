<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:26:22.849Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main reads the full implementation diff itself

## Context

Four `/next-plan` runs printed the whole implementation diff into the main
session, although a worker had already reported it or a reviewer was about to
read it:

- 2026-12-23, `claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac`:
  `git diff --no-color <baseline>` after the implementer handoff printed a
  two-file wording diff.
- 2026-12-23, `claude/6a016ffa-0030-4941-a0f7-a043048ca0b6`: `git diff --stat`
  and then `git diff` after the implementation handoffs; the stat and the
  handoffs were enough to dispatch the next steps.
- 2026-12-23, `claude/cb787bdd-bb7a-46d9-a69b-98329db7c2ed`: `git diff HEAD`
  after `Repair-SessionForkPoint.ps1 -Advance` printed a two-file diff the
  advance worker's handoff had already compared.
- 2026-12-23, `claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe`: `git diff` run
  after `Get-ChangeWorkflowSteps.ps1 -Tier 1 -Landing` printed the diff of one
  guide paragraph the implementer had already verified.

The rule is already written: `.agents/references/change-workflow.md`
`### Resolving Ambiguity` has main route every diff to a `locator`, and every
main session receives that text at its start. Commits 53088a9dc and c3a440f02
both tightened it before these four runs. More prose is therefore unlikely to
stop the reads.

Nothing enforces the rule. `.agents/scripts/Invoke-PreToolUseHook.ps1` checks
each Claude Code shell command but has no check for a diff: given
`git diff --no-color <commit>` as a `PowerShell` tool call without `agent_id`,
which is how a main-session call arrives, it exits 0 and prints nothing.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: 279fe240-58e2-4bb7-a59e-9ea4effe0386
- Worktree/branch UUID: 1efa2570-3c4c-4d2b-a827-2ada4d9f41ac
- Session branch: claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac
- Worktree:
  .claude\worktrees\BrokenEngine\1efa2570-3c4c-4d2b-a827-2ada4d9f41ac
- Landing ref: claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac. Worktree reuse moves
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

Recommended fix: have the hook block a main-session `git diff` that prints a
patch. Root `AGENTS.md` prefers a hook to prose wherever a program can decide a
rule, and the hook input already tells main from a subagent: a subagent's call
carries a non-empty `agent_id`, which the hook's write-boundary check uses.

Block a Claude Code `Bash` or `PowerShell` call when all of these hold:

- the input has no non-empty `agent_id`;
- a command element is `git` with the subcommand `diff`, found with
  `Get-GitSubcommandIndex` so options such as `-C <path>` are skipped;
- its arguments hold no option that prints a summary instead of a patch:
  `--stat`, `--shortstat`, `--numstat`, `--name-only`, `--name-status`,
  `--quiet`, or `--check`;
- its output is neither piped nor redirected. Main legitimately redirects a diff
  into a `Temp/` evidence file for `.agents/references/codex-bridge.md`
  `## Steps` step 2, and that output never enters its context.

The message names the rule and what to do instead: use `--stat`, take the
content from the worker's handoff, or ask a `locator` for one row per fact.

Limits accepted on purpose: a piped diff still prints, and `git show` is not
checked, because none of the four runs used either form.

## Critical files

- `.agents/scripts/Invoke-PreToolUseHook.ps1`

## In scope

- Root-cause confirmation as `## Design` states.
- In `.agents/scripts/Invoke-PreToolUseHook.ps1`: the new check, its
  `$script:Messages` entry, the `agent_id` read for shell calls, and the header
  comment's list of blocked forms.

## Out of scope

- `.agents/scripts/AgentShellLexer.psm1`.
- The text of `change-workflow.md` and of `/next-plan`; the rule there stays.
- `git show`, piped diffs, and any other main-session read.
- Antigravity CLI and Codex sessions: the four runs were all on Claude Code.
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 2: the fix changes which commands the hook blocks, which is scoped tool
behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It touches no
Tier 3 surface.

The hook runs on every agent shell command, so try the change on a copy of the
hook beside a copy of `AgentShellLexer.psm1` under `Temp/` before editing the
tracked file. An unexpected error must still let the command run.

## Acceptance criteria

Send each command to the hook on standard input as
`{"tool_name":"PowerShell","tool_input":{"command":"..."},"cwd":"..."}`, where
`cwd` is the worktree root. Exit 2 blocks the command and 0 allows it.

| `command` | `agent_id` | Exit |
|---|---|---|
| `git diff` | absent | 2 |
| `git diff HEAD` | absent | 2 |
| `git diff --no-color HEAD` | absent | 2 |
| `git diff --stat; git diff` | absent | 2 |
| `git diff --stat` | absent | 0 |
| `git diff --name-only HEAD` | absent | 0 |
| `git diff HEAD > Temp/evidence.txt` | absent | 0 |
| `git status --short` | absent | 0 |
| `git diff HEAD` | `a1` | 0 |

- The first four rows give the same exits with `tool_name` `Bash`.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.
