<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T15:36:30.618Z","dependsOn":[],"tier":2} -->
# Remove aged Antigravity CLI history in /cleanup-worktrees

## Context

The user wants Antigravity CLI session history covered by automatic cleanup,
the same way Claude Code and Codex sessions are, and directed that this Plan be
filed.

Current state, measured on 2026-12-11:

- Codex: `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1`
  (the block after the `Temp/` cleanup, around line 281) calls
  `Remove-AgedFiles` on `%USERPROFILE%\.codex\sessions` with a 30-day cutoff
  and a strict relative-path regex matching only rollout logs, after refusing a
  reparse-point `.codex` or `sessions` root. `Write-Report` prints the result
  under `Codex logs removed:`.
- Claude Code: prunes its own transcripts through Claude Code's built-in
  `cleanupPeriodDays` setting (default 30 days). Nothing in the repository
  configures it, and the script does nothing for Claude Code.
- Antigravity CLI: nothing cleans it. Its store,
  `%USERPROFILE%\.gemini\antigravity-cli`, holds:
  - `conversations\<uuid>.db` — one file per conversation, about 15.7 GB in
    total;
  - `brain\<uuid>\` — one folder per conversation with the same uuid, about
    9.7 GB in total;
  - shared index files `conversation_summaries.db`,
    `jetbox_summaries_proto.pb`, and `history.jsonl`;
  - `settings.json`, with no retention key present.

  The store measured 25.6 GB about 20 days after Antigravity CLI was installed
  on 2026-11-21 (about 1.3 GB per day). The oldest conversation dates from
  2026-11-21, so a 30-day cutoff frees nothing until about 2026-12-21.

Repository readers of the store: `Get-AgentAgyBrainRoot` in
`.agents/scripts/AgentTranscriptCommon.psm1` resolves the `brain` root (from
`ANTIGRAVITY_APP_DATA_DIR` when set, else the default path above) for
transcript discovery, which `/next-plan-review` uses; it reads recent sessions,
so a 30-day cutoff does not affect it.

Unproven, and settled by this Plan's investigation portion:

1. Whether Antigravity CLI has its own built-in retention setting.
2. Whether deleting one conversation's `conversations\<uuid>.db` and
   `brain\<uuid>\` leaves stale entries in `conversation_summaries.db`,
   `jetbox_summaries_proto.pb`, or `history.jsonl` that break Antigravity's
   history list or resume.

## Design

First, settle both unproven facts above from Antigravity CLI's own
documentation or settings schema and, for fact 2, a direct trial on one aged
conversation (first copy that conversation's `.db` and `brain` folder and the
shared index files aside so the trial is reversible), then open Antigravity's
history list and confirm it still loads and other conversations still resume.

Then make the smallest change inside the `## In scope` region, by the outcome
recorded in `## Unresolved decisions`. Surface any change outside that region,
such as editing Antigravity's shared index files, for re-planning instead of
widening scope.

When the script path is taken, the author recommends:

- A block after the Codex block, parallel to it: resolve
  `%USERPROFILE%\.gemini\antigravity-cli` the same way the Codex block resolves
  `.codex`, skip with a residual when `.gemini`, `antigravity-cli`,
  `conversations`, or `brain` is a reparse point, and use the same 30-day
  cutoff.
- Key age on each `conversations\<uuid>.db` file's `LastWriteTime`, matched by
  a strict uuid filename regex, and delete that file together with the
  `brain\<uuid>\` folder of the same uuid. Rationale: brain files of a live
  conversation can be older than the conversation itself, so per-file aging
  through `Remove-AgedFiles` alone could strip part of a conversation still in
  use. Reuse `Remove-AgedFiles` only where its per-file behavior fits.
- Leave the shared index files and `settings.json` untouched.
- A deletion failure (for example, a file Antigravity holds open) adds a
  residual, as the Codex block does.
- `Write-Report` gains an `Antigravity history removed:` section parallel to
  `Codex logs removed:`, honoring `-Preview` the same way, and both
  `Write-Report` calls pass the new list.

## Critical files

- `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1`
- `.agents/skills/cleanup-worktrees/SKILL.md`

## In scope

- Investigation of the two unproven facts in `## Context`.
- `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1`: a new
  Antigravity block after the Codex block, `Remove-AgedFiles` only if the new
  block needs a parameter it lacks, `Write-Report` (new report section and
  parameter), and the two `Write-Report` call sites.
- `.agents/skills/cleanup-worktrees/SKILL.md`: frontmatter `description`,
  `## Purpose`, `## Handoff`, and the `## Rules` bullet naming the script's
  cutoffs and target path boundaries, updated to name Antigravity history.

## Out of scope

- Editing, compacting, or rewriting Antigravity's shared index files
  (`conversation_summaries.db`, `jetbox_summaries_proto.pb`, `history.jsonl`)
  or `settings.json`; if deleting per-conversation files breaks the history
  list, surface it for re-planning.
- Any change to Claude Code or Codex cleanup, including configuring
  `cleanupPeriodDays`.
- Changing the existing cutoffs or the worktree and `Temp/` cleanup.
- `AgentTranscriptCommon.psm1` and other transcript readers.

## Unresolved decisions

Mechanism, chosen by the investigation's outcome:

- Antigravity CLI has a built-in retention setting: prefer it, as Claude Code's
  `cleanupPeriodDays` is preferred over script code. It lives in the user's
  profile, outside the repository, so the user sets it; the realized repository
  change is empty unless the user wants it recorded. The executing session
  presents the setting name and recommended value (30 days, matching Codex) and
  takes the user's observed result as completion evidence.
- No built-in setting, and deleting a conversation's `.db` and `brain` folder
  leaves the history list working: take the script path in `## Design`.
- No built-in setting, and that deletion breaks the history list: stop and
  surface for re-planning, since the fix would need to edit Antigravity's index
  files, which this Plan excludes.

Recommendation: the script path, unless a built-in setting exists.

## Acceptance criteria

- The change summary records both investigation results with their source or
  trial evidence, and the mechanism `## Unresolved decisions` selects.
- Script path: `/cleanup-worktrees preview` on a machine with Antigravity
  history lists, under `Antigravity history removed:`, exactly the conversations
  whose `.db` is older than the cutoff, each with its `brain` folder, and
  deletes nothing; a real run removes them, leaves younger conversations and
  the shared index files in place, and Antigravity's history list still opens.
  Before about 2026-12-21, when no conversation has reached the cutoff, the
  section reads `- none`; verify eligibility with a temporarily shorter cutoff
  or against a copy, never by deleting live history the user still wants.
- A reparse-point Antigravity root is skipped with a residual and no deletion.
- `SKILL.md` names Antigravity history wherever it names Codex logs.

## Notes

- Risk tier 2: scoped behavior of one tool script (`/cleanup-worktrees`) plus
  an agent-behavior change to its skill instructions; no determinism, wire,
  serialization, threading, or trust surface.
- The deleted files live outside the repository; the script only runs from the
  primary checkout and only by manual invocation.
- Never put a user account name or absolute user-profile path in tracked text;
  write `%USERPROFILE%\.gemini\antigravity-cli`.
