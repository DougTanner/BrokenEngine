<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T22:29:55.871Z","dependsOn":[],"tier":2} -->
# Measure main's context on Codex in `Get-ChangeWorkflowSteps.ps1 -CloseRound`

## Context
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1 -CloseRound` measures main's
  context from main's own host transcript and, at or above
  `$wrapUpContextTokens`, prints a main `(favor wrap-up)` row (header text of
  the `-CloseRound` parameter and output). The measurement `try` block after
  the `$wrapUpContextTokens` assignment locates the transcript from the host's
  session-ID environment variable: `CLAUDE_CODE_SESSION_ID` on Claude Code,
  then `ANTIGRAVITY_CONVERSATION_ID` on Antigravity CLI. On any other host,
  Codex included, it measures nothing and prints no row, so a long Codex
  session never gets the wrap-up signal.
- Deferred capability: the Codex host case of that measurement. The session
  that filed this Plan fully prepared it, and it passed plan audit, simplicity
  review, and fixture verification there, but round-3 `/coherence-review`
  finding M1 (Medium) found that merging it into that session's change
  conflicted with `.agents/references/change-workflow.md` Step 8 Leftovers
  (baseline `e4e8602fd`), so it was backed out. Removal verified: the step
  script and this Plan matched the session's candidate commit byte for byte,
  and the script holds no `CODEX_THREAD_ID`.
- Codex exposes the thread ID to the agent's shell, observed locally:
  - In three Codex sessions (codex-cli 0.172.0 twice, 0.173.0 once), main's
    shell printed a `CODEX_THREAD_ID` equal to that session's own rollout ID.
  - A codex-cli 0.171.0 subagent's shell held the subagent's own thread ID in
    `CODEX_THREAD_ID` and main's (root) ID in `CODEX_SESSION_ID`. The
    measurement runs in main's shell, so it reads `CODEX_THREAD_ID`.
  - The installed codex-cli 0.174.0 was not observed; its binary contains the
    string `CODEX_THREAD_ID`.
  - openai/codex `main`, `codex-rs/protocol/src/shell_environment.rs`
    `populate_env` inserts `CODEX_THREAD_ID` into the child environment when a
    thread ID is supplied (verified by `/verify-external-claims`).
- Rollout store: Codex writes each rollout as
  `sessions/YYYY/MM/DD/rollout-<timestamp>-<thread_id>.jsonl` under its home
  (`<USERPROFILE>\.codex`); openai/codex
  `codex-rs/rollout/src/rollout_file_name.rs`. The existing
  `.agents/skills/next-plan-review/scripts/Find-AgentSessionTranscript.ps1`
  `:421-447` already uses the same store root and the `*-<id>.jsonl` filter
  (recursive).
- Counter: per-turn usage is an `event_msg` record whose `payload.type` is
  `token_count`, with `payload.info.last_token_usage` (the latest turn) and
  `payload.info.total_token_usage` (cumulative across the session). Across
  4,717 local token_count records from December 2026, `input_tokens` was at
  least `cached_input_tokens` in every one, so `input_tokens` already includes
  cache reads and is the context count alone; the largest observed was
  323,560.
- User decisions recorded by the filing session: the user asked to do this
  Plan and asked whether a deterministic script should measure the context
  size; so the step script decides deterministically, and no live Codex
  session check is a prerequisite step. The user then chose to land that
  session's change first and run this Plan separately, per
  `.agents/references/change-workflow.md` Step 8 Leftovers.

## Design
Add a Codex host case to the `-CloseRound` measurement `try` block in
`Get-ChangeWorkflowSteps.ps1`, after the Claude Code and Antigravity CLI cases,
so a set Claude Code or Antigravity variable still wins:

- Taken when `CODEX_THREAD_ID` is nonempty: find the newest rollout (by last
  write time) matching `*-<id>.jsonl` under `<USERPROFILE>\.codex\sessions`,
  recursive, as the Claude Code case picks its newest transcript.
- Read the latest record whose `type` is `event_msg` and whose `payload.type`
  is `token_count`, and only that one: when its
  `payload.info.last_token_usage.input_tokens` is not a non-negative integer,
  there is no measurement; never fall back to an earlier record. Use
  `input_tokens` alone (never `total_token_usage`) and compare it with the
  existing `$wrapUpContextTokens`.
- A missing variable, missing or unreadable rollout, or no valid counter gives
  no measurement and no row, under the block's existing no-throw `catch`.
- Extend the `-CloseRound` header text's host list with the Codex case.

The author recommends the shape that passed review in the filing session:
about 6-10 lines inside the existing block — a `$codex` flag set by a third
`elseif` after the Antigravity CLI case, and Codex arms in the existing
record-type/counter selection and the usage selection, with the loop breaking
on the first matching `token_count` record whatever its validity — plus the
header clause.

`.agents/skills/next-plan/references/follow-up-provenance.md` stays unedited:
its Codex sentence describes the provenance block, which matches
`.agents/skills/create-follow-up-plans/references/tooling-friction-plan-template.md`,
and that template is out of scope.

If the change needs anything beyond `## In scope`, surface it for re-planning
instead of widening scope.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or
`/agent-harness` exposure; no live Codex session is needed.

## Critical files
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope
- The Codex host case in the `-CloseRound` main-context measurement `try`
  block of `Get-ChangeWorkflowSteps.ps1`, and the matching clause in the
  `-CloseRound` header text.

## Out of scope
- The budget value `$wrapUpContextTokens`, the wrap-up row's text, ordering,
  and halt behavior, and the Claude Code and Antigravity CLI cases.
- `.agents/skills/next-plan/references/follow-up-provenance.md` and the
  provenance block's field shapes in `/create-follow-up-plans`.
- Any hook that runs every turn.
- `/next-plan-review`'s Codex session discovery
  (`Find-AgentSessionTranscript.ps1`).
- Any transcript path or transcript text in the repository.

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the step script's round-close
measurement). Never embed a transcript path or home path; compose the store
location at run time from environment variables. The measurement never throws:
the close has already committed when it runs.

## Acceptance criteria
Settled by `-CloseRound` runs against scratch fixtures: a fixture rollout under
a scratch `USERPROFILE`, with `CLAUDE_CODE_SESSION_ID` and
`ANTIGRAVITY_CONVERSATION_ID` cleared except in the precedence round.
- With `CODEX_THREAD_ID` set and the latest `token_count` record's
  `last_token_usage.input_tokens` at or above `$wrapUpContextTokens`,
  `-CloseRound` prints the `(favor wrap-up)` row; below it, none. In both
  fixtures `total_token_usage.input_tokens` sits on the opposite side of the
  budget.
- An at-budget `token_count` record followed by a malformed last
  `token_count` record prints no row.
- A missing variable, a missing rollout, or a rollout without a
  `token_count` record prints no row and the close still succeeds.
- Host precedence: with an at-budget Codex rollout restored and
  `CLAUDE_CODE_SESSION_ID` naming a below-budget Claude Code transcript, no
  row prints.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.

## Notes
- Originating finding: round-3 `/coherence-review` M1 (Medium) in the filing
  session; the measurement's acceptance held on Claude Code and Antigravity CLI
  only, and the Codex case was backed out.
