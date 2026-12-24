<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T02:14:49.374Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan/SKILL.md — main reads codex-bridge.md whole

## Context

Three `/next-plan` runs read all of `.agents/references/codex-bridge.md` into
the main session when they needed only `## Inputs` and `## Steps`:

- 2026-12-18, `agy/57365f98-fa16-4433-bd35-761d6856935a`: whole read, 8542
  characters.
- 2026-12-23, `claude/1b005436-ac1b-4ebc-9edd-5163eae32c89`: whole read, 8947
  characters, before the first bridge launch.
- 2026-12-23, `claude/6a016ffa-0030-4941-a0f7-a043048ca0b6`: whole read with the
  `Read` tool, 8947 characters. `Invoke-Codex.ps1 -CheckModels` then reported
  the usage limit, so no bridge run followed.

The rule is already written. `.agents/references/change-workflow.md`
`### Delegation roles`, which every main session receives at its start, names
`## Inputs` and `## Steps`, and `## Rules` only on a failed run or suspect
result. More prose is therefore unlikely to help. A file read returns the whole
file unless the reader already knows the line numbers, so the file's shape
invites the read: `## Rules` and `## Write-capable workers` follow the wanted
sections and hold about a quarter of the text.

`Documents/Plans/ChangeWorkflow/BlockMainShellWorkflowDocReads.md` does not
cover this: it blocks shell reads and sends main to the `Read` tool, which is
the tool the latest run used.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: b0019711-eaf2-4c27-a99c-c6143a20711c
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

First confirm the friction from the current tree and `## Context`. Only when the
transcript is genuinely needed, run `/next-plan-review <review ref>` in bounded
friction mode in a new session, supplying the client and conversation session ID
above. If the fix proves to lie outside `## In scope`, surface it for
re-planning instead of widening scope.

Recommended fix: split the file, so that reading `codex-bridge.md` whole is the
right read. Root `AGENTS.md` `Instruction changes` prefers making the wrong
action impossible.

- Move `## Rules` and `## Write-capable workers`, with their wording unchanged
  except for links, into a new
  `.agents/references/codex-bridge-rules.md`. Their mentions of steps link back
  to `codex-bridge.md`.
- In `codex-bridge.md`, point each mention of those two sections at the new
  file and list it under `## References`.
- Point every other citation of the two sections at the new file, and drop the
  section names from the `change-workflow.md` sentence, which then names one
  file for the launch and the other for a failed run or suspect result.
- Add `codex-bridge.md` to `$script:MainOwnedReferenceDocs` in
  `Get-TranscriptProjection.ps1`, the list of references main may read whole,
  so the checkpoint review stops reporting a read that is now correct. Leave
  `codex-bridge-rules.md` off it.

Alternative considered: only add today's file to that list. It is one word, but
it accepts the unneeded text on every run instead of removing it.

## Critical files

- `.agents/references/codex-bridge.md`
- `.agents/references/codex-bridge-rules.md` (new)
- `.agents/references/change-workflow.md`
- `.agents/scripts/Invoke-Codex.ps1`
- `.agents/skills/author-3d-asset/SKILL.md`
- `.agents/skills/improve-model-shape/SKILL.md`
- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- Cause confirmation as `## Design` states.
- `codex-bridge.md` and `codex-bridge-rules.md`: the move and its links.
- `change-workflow.md` `### Delegation roles`: the Codex bridge citation in the
  bullet about non-Codex hosts.
- `Invoke-Codex.ps1`: the `.NOTES` sentence that cites the two sections.
- `author-3d-asset/SKILL.md` and `improve-model-shape/SKILL.md`: the link that
  cites `## Write-capable workers`.
- `Get-TranscriptProjection.ps1`: the `$script:MainOwnedReferenceDocs` entry.

## Out of scope

- What the bridge does: its routes, fallbacks, waits, and launch commands.
- Whether main runs `-CheckModels` before reading the file; that command and
  its fallback are part of `## Steps`.
- Any hook on the `Read` tool.
- Citations that name the file or its steps only, which stay correct.
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 2: the fix changes what agents read and which reads the checkpoint review
reports, which is an instruction and scoped tool change in
`.agents/references/risk-tiers.md` `### Risk tiers`. It touches no Tier 3
surface. Every rule in the moved sections survives exactly once.

## Acceptance criteria

1. `codex-bridge.md` holds no `## Rules` or `## Write-capable workers` heading,
   and `codex-bridge-rules.md` holds both.
2. A search of tracked files under `.agents/` finds no citation that sends a
   reader to either section in `codex-bridge.md`.
3. The static-checks runner, invoked as the Run targeted pre-review checks step
   in `.agents/references/change-workflow.md` documents it, reports every row
   the change triggers passing.
