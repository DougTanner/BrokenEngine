<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T19:09:56.446Z","dependsOn":[],"tier":2} -->
# Remove the Unused Tier Alternation from the Subdirectory AGENTS Hook

## Context

`.agents/scripts/Invoke-SubdirectoryAgentsHook.ps1` treats two search forms as
lookups rather than file access, so they inject no ancestor `AGENTS.md`: a
heading-only `-Pattern` (`$script:HeadingPatternRegex`), and a two-branch
alternation of a heading pattern with `Tier`, `Risk tier`, or `Expected Tier`
over Plan files only, with no piped input (header comment lines 6-7).

The alternation existed for one caller: the `/prepare-change`
(`mode: claimed-plan`) ordinary-claim input in
`.agents/skills/prepare-change/SKILL.md` `## Inputs`, where main read the
claimed Plan's risk-tier statement with
`Select-String -LiteralPath '<claim.plan>' -Pattern '^## |Tier'` and the text
cited `Test-IsHeadingLookupPattern` as the exemption. The change that added
each Plan's risk tier to its v3 scheduler metadata replaced that read with the
claim result's `claim.tier`, deleted the `Select-String` text, and deleted the
hook's companion Antigravity exemption `Test-IsExemptPlanTierRead`; it kept the
alternation out of its own scope under the minimum-change rule.

A search of every tracked file, plus the `Projects/Coretide` and
`Projects/CoretideSurvivors` clones, finds no instruction, skill, or script
that still issues a heading-or-tier alternation; `Test-IsHeadingLookupPattern`
is referenced only from the hook itself. The remaining `Expected Tier` text
in Plan bodies and
`.agents/skills/create-follow-up-plans/references/tooling-friction-plan-template.md`
is prose, not a search pattern. The tier half of the alternation, and the
helpers that only serve it, now have no caller.

Code that exists only for the alternation, by symbol (lines at the tree that
removed the caller):

- `$script:PlanFileRelPathRegex` (`:29`).
- `Test-IsPlanFilePath` (`:59-70`) and `Test-AreAllPlanFileTargets`
  (`:72-87`), each called only from the next item's chain.
- `Test-IsHeadingLookupPattern` (`:475-494`): everything after the
  `$script:HeadingPatternRegex.IsMatch($Pattern)` return, and the
  `$PathOperands`, `$HasDynamicPath`, `$CwdComparable`, and `$IsPiped`
  parameters, which only that remainder reads.
- Its two call sites (`:710`, the `rg`/`grep` branch, and `:836`, the
  `select-string`/`sls` branch), which collect `$pathOperands` and
  `$hasDynamicPath` only to pass them in.

## Design

Recommended: reduce `Test-IsHeadingLookupPattern` to the heading-only test
(`$script:HeadingPatternRegex.IsMatch($Pattern)`) with a single `$Pattern`
parameter; delete `Test-AreAllPlanFileTargets`, `Test-IsPlanFilePath`, and
`$script:PlanFileRelPathRegex`; pass only the pattern at both call sites; and
rewrite header comment lines 6-7 to name the one remaining lookup (a
heading-only search). Rationale: root `AGENTS.md` `## Directives` keeps one
current behavior and removes code with no caller.

At each call site, remove the `$pathOperands` and `$hasDynamicPath`
accumulation, but keep every `return $false` the argument parse already takes
(splats, dynamic patterns, trailing commas, unknown flags, multiple patterns),
since those rejections also guard the heading-only exemption. Where a path
loop then only records values nobody reads, drop the recording and keep the
rejection checks.

Behavior after the change: a `'^## |Tier'`-style search of a Plan file counts
as file access and loads its ancestor `AGENTS.md` files, like any other
content search. No current instruction issues that form.

## Critical files

- `.agents/scripts/Invoke-SubdirectoryAgentsHook.ps1`

## In scope

- `Invoke-SubdirectoryAgentsHook.ps1`: header comment lines 6-7;
  `$script:PlanFileRelPathRegex`; `Test-IsPlanFilePath`;
  `Test-AreAllPlanFileTargets`; `Test-IsHeadingLookupPattern`'s alternation
  branch and its unused parameters; the two `Test-IsHeadingLookupPattern` call
  sites and the `$pathOperands`/`$hasDynamicPath` collection that feeds only
  them.

## Out of scope

- The heading-only exemption and `$script:HeadingPatternRegex`, the
  metadata-lookup, Temp-only `git diff`, and every other hook path, and the
  BOM-stripping step.
- `.agents/scripts/AgentShellLexer.psm1`, `Invoke-PreToolUseHook.ps1`,
  `.agents/hooks.json`, and `.codex/config.toml`.
- The `Expected Tier` prose in Plan bodies and the tooling-friction template.
- `Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md` and the
  instruction text it owns.

## Risk tier and invariants

Tier 2 — trigger: one subsystem's tool behavior (the Antigravity and Codex
subdirectory `AGENTS.md` hook stops exempting one search form). No
determinism/CRC, wire, serialization, save/replay, threading, trust, or
build/bootstrap surface is touched.

Invariants: the hook still exits 0 and fails open on any error; a heading-only
search (for example `Select-String -LiteralPath '<Plan path>' -Pattern '^## '`)
still injects no `AGENTS.md`.

## Acceptance criteria

- `git grep -n -E "PlanFileRelPathRegex|Test-IsPlanFilePath|Test-AreAllPlanFileTargets|heading-or-tier"`
  finds no match, and `Test-IsHeadingLookupPattern` takes only the pattern.
- The script parses (`pwsh -NoProfile -NonInteractive -Command` with
  `[System.Management.Automation.Language.Parser]::ParseFile` on it reports no
  errors).
- The static-checks runner reports no failure in the changed file.

## Notes

- `/plan-simplicity-review` triggers on this Plan (tool behavior).
