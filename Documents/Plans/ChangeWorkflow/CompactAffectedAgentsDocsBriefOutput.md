<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T03:12:30.452Z","dependsOn":[]} -->
# Fix: .agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1 — returns full per-file chain arrays when main only needs distinct governing paths for briefs

## Context

Three distinct sessions recorded the same friction against
`.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1`:

- 2026-12-02, `agy/9321b33e-b98f-403c-851d-f537853ef802`, selector:
  `Get-AffectedAgentsDocs.ps1` before the three `/plan-alternatives` briefs;
  observed full per-file chain objects in main when briefs only needed distinct
  governing paths, leaving per-file chains for researchers opening source.
- 2026-12-02, `agy/c1e302b8-50a3-4b06-b90e-197532698f9e`, selector:
  `Get-AffectedAgentsDocs.ps1` before `/plan-alternatives`; observed full
  per-file chain objects in main when `Governing paths` only needed distinct
  paths, leaving per-file chains to each researcher.
- 2026-12-02, `agy/8581bfca-cc54-4a7e-854e-1d274985656b`, selector:
  `Get-AffectedAgentsDocs.ps1` before `/plan-alternatives` and Plan review;
  observed full per-file chains in main when briefs only needed distinct
  governing paths, leaving per-file chains to workers.

In current source, `Get-AffectedAgentsDocs.ps1` (lines 432-462) always builds a
per-input `chains.items` entry containing `changedPath`, `governing`, and the
full `documents` ancestor array even when `-IncludeBudgets` is not passed. When
main runs the positional invocation documented in
`.agents/references/subagent-reporting.md` (`## Task brief`) for several paths,
shared ancestors such as `AGENTS.md` and `Engine/Source/AGENTS.md` repeat across
every entry.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: c92630fb-7eff-44ea-ae79-827608af84ab
- Worktree/branch UUID: 8581bfca-cc54-4a7e-854e-1d274985656b
- Session branch: agy/8581bfca-cc54-4a7e-854e-1d274985656b
- Worktree: .agy/worktrees/BrokenEngine/8581bfca-cc54-4a7e-854e-1d274985656b
- Landing ref: agy/8581bfca-cc54-4a7e-854e-1d274985656b
  The review ref the invoker passes to `/next-plan-review` is resolved from
  this ref to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H agy/8581bfca-cc54-4a7e-854e-1d274985656b -- Documents/Plans/ChangeWorkflow/CompactAffectedAgentsDocsBriefOutput.md`.
  When that ref is gone or the command prints nothing (a later session moved
  this Plan), run the same command with the ref omitted. Review the result only
  when the commit is attributable to the observing session recorded above alone
  (its diff limited to that session's files); never review an aggregate or
  multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: `agy` review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree
(`Get-AffectedAgentsDocs.ps1`, `Test-GetAffectedAgentsDocs.ps1`,
`.agents/references/subagent-reporting.md` `## Task brief`, and
`.agents/skills/update-claude-docs/references/worker.md`) and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode for incident key
`.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1` —
`returns full per-file chain arrays when main only needs distinct governing paths for briefs`,
resolving `<review ref>` per the provenance block above and supplying client
`agy` and conversation session ID `c92630fb-7eff-44ea-ae79-827608af84ab`.

Author's recommendation: keep `-IncludeBudgets` unchanged for
`/update-claude-docs` (which consumes per-file chains, hub candidates, and
token budgets), and give main's brief-preparation invocation a compact output
shape that returns the distinct governing `AGENTS.md` paths in deterministic
ordinal order without repeating per-file `chains.items` objects — either as the
default non-`-IncludeBudgets` mode (with a schema version bump if the default
shape changes) or via a dedicated compact switch referenced in
`.agents/references/subagent-reporting.md` `## Task brief`. Prefer changing the
default non-`-IncludeBudgets` mode if no other caller depends on per-file chains
without `-IncludeBudgets`, because that avoids adding an extra flag that
callers can forget.

Then make the smallest fix inside the `## In scope` boundary below. If
root-causing shows the fix lies outside that boundary, surface it for
re-planning instead of expanding scope.

## Critical files

- `.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1`
- `.agents/skills/update-claude-docs/scripts/Test-GetAffectedAgentsDocs.ps1`
- `.agents/references/subagent-reporting.md`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix confined to:
  - `.agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1`:
    argument parsing, non-`-IncludeBudgets` output assembly, schema version if
    the output contract changes, and output-cap trimming.
  - `.agents/skills/update-claude-docs/scripts/Test-GetAffectedAgentsDocs.ps1`:
    regression assertions covering distinct governing-path output and preserved
    `-IncludeBudgets` behavior.
  - `.agents/references/subagent-reporting.md` `## Task brief`: updating the
    `Get-AffectedAgentsDocs.ps1` invocation guidance to match the compact
    output.

## Out of scope

- The landed change the observing session produced.
- Changing `-IncludeBudgets` budget formulas, hub-candidate discovery, or
  `/update-claude-docs` audit/content rules.
- Unrelated skills or scripts; any transcript path, absolute path, or
  transcript text in the repository.

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior: updates `Get-AffectedAgentsDocs.ps1` CLI
output and its caller guidance in `.agents/references/subagent-reporting.md`);
escalate only if the fix reaches build or bootstrap coordination.

Invariants:

- `-IncludeBudgets` continues to emit per-file chains, `hubCandidates`, and
  `sizes` for `/update-claude-docs`.
- Relative paths resolve against the repository root; unknown dash-prefixed
  parameters and outside-repository paths still fail with their documented
  error codes.
- PowerShell scripts remain BOM-less UTF-8.
- Never embed transcript paths or home paths.

## Acceptance criteria

- Running the documented brief-discovery invocation against multiple paths that
  share ancestor `AGENTS.md` files — e.g.
  `pwsh -NoProfile -NonInteractive -File .agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1 Engine/Source/Graphics/AGENTS.md Engine/Data/Shaders/Water/AGENTS.md`
  (adding any documented compact flag if the chosen design uses one) — exits
  `0`, reports `status: "pass"` and `code: "ok"`, and returns the complete
  six-path union in ordinal order (`AGENTS.md`, `Engine/Data/AGENTS.md`,
  `Engine/Data/Shaders/AGENTS.md`, `Engine/Data/Shaders/Water/AGENTS.md`,
  `Engine/Source/AGENTS.md`, `Engine/Source/Graphics/AGENTS.md`), with each
  path appearing exactly once and without repeating per-file chain arrays.
- Running
  `pwsh -NoProfile -NonInteractive -File .agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1 -IncludeBudgets Engine/Source/Graphics/AGENTS.md Engine/Data/Shaders/Water/AGENTS.md`
  exits `0` and preserves per-file `chains` and `sizes` output.
- Running
  `pwsh -NoProfile -NonInteractive -File .agents/skills/update-claude-docs/scripts/Test-GetAffectedAgentsDocs.ps1`
  exits `0` with all assertions passing, including coverage for distinct
  governing-path output.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.

## Notes

- Checked all live Plans under `Documents/Plans/` at authoring time: no
  existing Plan duplicates this incident or modifies or deletes
  `Get-AffectedAgentsDocs.ps1`, so `dependsOn` is empty.
- Originated from Round 7 coherence finding `CR-010` on the three-row incident
  key in `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`.
