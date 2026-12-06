<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:01:20.463Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/scripts/Invoke-Codex.ps1` — main writes a near-identical Codex bridge brief per reviewer each round and reads full review outputs back

## Context
- `Invoke-Codex.ps1` takes one `-PromptFile` per launch (`.NOTES` one-call
  contract), and `.agents/references/codex-bridge.md` `## Inputs` requires a
  fresh `Temp/` task brief per run, kept immutable on retries (`## Steps`
  step 2). A completed receipt prints compact decision fields only for an
  unambiguous passing shared-handoff run; for a non-passing run it prints the
  out-file's bytes verbatim (`.NOTES`).
- 2026-12-06, 16858ab0: per round, main wrote 4-8 near-identical review briefs, 18 brief
  writes totalling about 39k characters over the session.
- 2026-12-06, ff96043d: about 38k characters of briefs across four rounds, and main read
  full review outputs back, about 65k characters across 17 reads.
- An earlier incident (2026-12-01, `.agents/skills/next-plan`, "main prints
  whole prior-round review briefs to reuse them for the next round") recorded
  10,367 characters entering main from printing three round-6 briefs.
- Proposed by the analysis that filed this Plan: one shared round brief with
  per-reviewer deltas (for example a round mode in `Invoke-Codex.ps1`), and
  main receives only compact finding rows.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- 16858ab0, one run — Client: claude;
  Conversation session ID: 0a07e7cb-af9d-4d18-b65d-d3bf20d4ae9c;
  Worktree/branch UUID: 16858ab0-db14-4272-8192-03e779e90333;
  Session branch: claude/16858ab0-db14-4272-8192-03e779e90333;
  Worktree: .claude\worktrees\BrokenEngine\16858ab0-db14-4272-8192-03e779e90333
- ff96043d, one run — Client: claude;
  Conversation session ID: df61b2d4-fa37-4381-8d7e-8931a6703e32;
  Worktree/branch UUID: ff96043d-3b73-4029-8fef-e581c519b7ee;
  Session branch: claude/ff96043d-3b73-4029-8fef-e581c519b7ee;
  Worktree: .claude\worktrees\BrokenEngine\ff96043d-3b73-4029-8fef-e581c519b7ee
- Observed in an earlier session: every entry above is an observing session's,
  not the recording session's. The recording session did not attribute each
  observing session's landed commit hash; the reviewing session resolves it
  from that session's landings on primary and passes that hash as the review
  ref, never the observing branch, which worktree reuse moves past its
  landing.
- Landing ref: the recording session's branch
  claude/dfd806c6-114c-4c20-81ae-eabf93bd0e71, which survives exactly as long
  as its worktree. To find the commit that added this Plan, run
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when the ref is gone or the command prints nothing; review a
  result only when it is attributable to one session alone, never an aggregate
  or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktrees recorded
  above: Claude review requires the conversation session IDs above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`: which brief fields repeat across a round's reviewers, and which
receipt path put full outputs into main. Only when the transcript is genuinely
needed, in a new session run `/next-plan-review <review ref>` in bounded
friction mode, with the review ref the provenance block above defines,
supplying the recorded client and conversation session ID. Then make the
smallest fix inside the `## In scope` boundary below; if the fix lies outside
it, surface it for re-planning instead of expanding scope.

The author recommends: (1) let a launch take one shared round brief plus a
short per-reviewer delta file (skill, mode, and the fields that differ), the
script joining them into the prompt Codex receives, so main writes the shared
part once per round; (2) for a non-passing run, print one compact row per
finding (ID, severity, `path:line`, one-line claim) instead of the out-file's
bytes, keeping the full handoff at `outFile` for the workers main dispatches
next. The parameter names and row form are preparation's choice.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `.agents/scripts/Invoke-Codex.ps1`
- `.agents/references/codex-bridge.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `Invoke-Codex.ps1` launch parameters,
  prompt assembly, and receipt findings output with its `.NOTES`, and
  `codex-bridge.md` `## Inputs` and `## Steps` step 2

## Out of scope
- Codex model presets, routes, sandbox, retry, and stall rules
- Native `reviewer` dispatch briefs
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the Codex bridge script).
Never embed transcript paths or home paths.

## Acceptance criteria
- A round's bridge reviews launch from one shared brief plus per-reviewer
  deltas, and a non-passing receipt prints compact finding rows with the full
  handoff left at `outFile`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
