<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T23:09:33.420Z","dependsOn":["Documents/Plans/ChangeWorkflow/AddCognitiveMassAndLocToMetricsHistory.md"],"tier":2} -->
# Add Cognitive Extreme and High Parameter Count Phase-0 Hints

## Context

`.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`
(`-Phase0Hints`) currently emits eight capped hint categories for
`/external-deep-analysis` (`targetOutliers`, `cloneGroups`,
`extremeComplexityFunctions` for `CC > 30`, `longLowComplexityFunctions`,
`deepNestingFunctions` for `depth >= 4`, `sameNameForwarderFunctions`,
`uncalledFunctions`, and `skips`).

An empirical uniqueness and overlap analysis across commits `ae681f034`
(pre-sweep), `6004e5db9` (post-sweep), and `350e622e7` (after 68 Plans
executed) over 340 changed C++ files (319 matched cohort; 2,538 functions in
the `after` snapshot) identified two high-signal, non-redundant Phase-0
navigation categories currently missed by all existing hints:

- **Extreme cognitive complexity (`cog > 30`)**: dropped `-6.1%` full
  (`99 -> 93`) and `-11.1%` matched. In the `after` snapshot, `32.3%` (`30/93`)
  of `cog > 30` functions are missed by all four local Phase-0 function hints
  (`extremeComplexityFunctions`, `longLowComplexityFunctions`,
  `deepNestingFunctions`, `sameNameForwarderFunctions`), catching `depth <= 3`,
  `CC 11..30` hotspots with cognitive complexity up to `132`. `SymbolIR` in
  `ThirdParty/scb-check/src/scb_check/tree_walking/models.py` (line 198)
  already computes `cog_complexity`, requiring zero new parser work.
- **High parameter count (`paramCount > 7`)**: functions with `> 5` parameters
  dropped `-10.5%` full (`95 -> 85`) and `-15.8%` matched, with `92.9%`
  (`79/85`) missed by all four local Phase-0 hints (`91.8%` missed by all five
  including `uncalledFunctions`) and orthogonal per-file deltas
  (`delta r = +0.03` vs `verbosity`, `+0.32` vs `high_cog_mass`). Because
  `57/85` (`67%`) of `> 5`-parameter functions had 6-7 parameters (frequently
  legitimate SIMD/SoA/rendering helpers), raising the threshold to `> 7`
  parameters (`28` functions in the `after` snapshot) retains the strongest
  interface-bloat candidates while suppressing 6-7 parameter noise.

## Design

### Analyzer pointer-list additions (`Analyze-CodeQualityMetrics.py`)

- Bump `SCHEMA` (line 11) to `broken-engine-code-quality-metrics/v6` and
  `adapterVersion` (line 437) to `"10"`, updating `adapterVersion` in
  `Invoke-CodeQualityMetrics.ps1` (line 453) and the expected Snapshot
  `schemaVersion` check in
  `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`
  (line 297). No backward compatibility with earlier schema versions.
- Add `extremeCognitiveComplexityFunctions` and `highParamCountFunctions` to
  `POINTER_LISTS` (line 15), `capture()` (lines 289 and 348-349), and
  `capture_view()` (line 353):
  - `extremeCognitiveComplexityFunctions`: corpus-wide uncapped list of
    functions from `result.flags.findings.all_functions` with
    `f.cog_complexity > 30`, sorted by `(path, startLine, name)`. Recommended
    row shape: `{path, owner, name, signature, startLine, endLine, sloc, cc,
    cog, cogMass}`, parallel to `highComplexityFunctions`.
  - `highParamCountFunctions`: corpus-wide uncapped list computed inside
    `file_walks()` (lines 257-285) over each `function_definition` unit with a
    body by inspecting `declarator.child_by_field_name("parameters")` (the same
    `tree-sitter-cpp` `parameter_list` node already traversed in
    `typed_signatures()`, lines 182-186). Count parameter children matching
    parameter declaration node types (such as `parameter_declaration`,
    `optional_parameter_declaration`, `variadic_parameter_declaration`),
    treating a sole `void` parameter as `0`. Emit rows with `paramCount > 7`
    using shape `{path, name, startLine, endLine, paramCount}`, sorted by
    `(path, startLine, name or "")`.

### Phase-0 digest additions (`Invoke-CodeQualityMetrics.ps1`)

- In `New-CodeQualityDigest` (line 338), bump `schemaVersion` from
  `broken-engine-code-quality-evidence/v5` to
  `broken-engine-code-quality-evidence/v6`.
- In `Get-Phase0Hint` (lines 254-334), add two categories via
  `Get-FunctionHintCategory` (each target-path filtered, capped at
  `$script:HintLimit = 10`, tie-broken by path, numeric `startLine`, and name):
  - `extremeCognitiveComplexityFunctions`: ordered by `cog` descending.
  - `highParamCountFunctions`: ordered by `paramCount` descending.
- Recommended construction order in `hints`: place
  `extremeCognitiveComplexityFunctions` immediately after
  `extremeComplexityFunctions` and `highParamCountFunctions` before `skips`
  (10 categories total).

### Consumer and contract updates

- Update `.agents/skills/code-quality-metrics/references/MetricContract.md` to
  document the v6 report schema, v6 evidence digest schema, both new
  `CaptureView` pointer lists, parameter-count counting rules, and all 10
  Phase-0 `hints` categories with their weights and ordering.
- Update `.agents/skills/external-deep-analysis/SKILL.md` Step 18 (lines
  108-127) to list `hints.extremeCognitiveComplexityFunctions` and
  `hints.highParamCountFunctions` alongside the existing function hint
  categories as navigation evidence to inspect, noting that high parameter
  counts in SIMD/SoA or rendering helpers and high cognitive complexity from
  trust-boundary validation can be earned and never mandate mechanical splits.
- Check `.agents/skills/code-quality-metrics/SKILL.md` and
  `references/worker.md` for any category-count or schema wording that needs
  synchronization.

## Critical files

- `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`
- `.agents/skills/code-quality-metrics/references/MetricContract.md`
- `.agents/skills/code-quality-metrics/SKILL.md`
- `.agents/skills/code-quality-metrics/references/worker.md`
- `.agents/skills/external-deep-analysis/SKILL.md`

## In scope

- `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`:
  `SCHEMA`, `POINTER_LISTS`, `file_walks()`, `capture()`, `capture_view()`,
  `build()` `adapterVersion` check.
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`:
  `Get-Phase0Hint`, `New-CodeQualityDigest` (`v6`), `adapterVersion` (`'10'`).
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`:
  `Get-SnapshotEvidence` Snapshot schema version check (`v6`).
- `.agents/skills/code-quality-metrics/references/MetricContract.md`, `SKILL.md`,
  and `references/worker.md` contract/documentation synchronization.
- `.agents/skills/external-deep-analysis/SKILL.md`: Step 18 Phase-0 hint list
  and earned-complexity/parameter-count guidance.

## Out of scope

- Changes to `CodeQualityMetricsHistory.jsonl` columns, history schema version,
  or SVG charts.
- Changes to scalar metrics (`verbosity`, `excessDecisions`, `commentDensity`,
  `sameNameForwarders`, `highCogMass`, `totalLoc`).
- Adding other candidate hints evaluated as redundant or noisy (`cc_rating_E`,
  `god_functions_gt100_sloc`, `high_return_count`, `empty_or_stub_functions`).
- Editing `ThirdParty/scb-check/` upstream sources.
- Benchmarking or optimizing analyzer runtime.

## Acceptance criteria

1. `Invoke-CodeQualityMetrics.ps1 -Mode Snapshot -Target Engine/Source -Scope Recursive -Phase0Hints -RepositoryRoot <root>`
   emits `broken-engine-code-quality-evidence/v6` whose `hints` object contains
   all 10 categories, including `extremeCognitiveComplexityFunctions` (every
   item has `cog > 30`, ordered by `cog` descending, capped at 10) and
   `highParamCountFunctions` (every item has `paramCount > 7`, ordered by
   `paramCount` descending, capped at 10).
2. Full Snapshot output (`-OutputPath`) emits
   `broken-engine-code-quality-metrics/v6` with uncapped corpus-wide
   `extremeCognitiveComplexityFunctions` and `highParamCountFunctions` arrays
   sorted by `(path, startLine, name)`.
3. A function with `(void)` or `()` is counted as `0` parameters and never
   enters `highParamCountFunctions`; a function with `> 7` parameters (such as
   `SamplePlacementHeightmap` in `Engine/Source/Frame/IslandTerrain.cpp`) is
   detected with its exact parameter count.
4. `Invoke-CodeQualityMetricsHistory.ps1 -Mode Contract` and `-Mode Generate`
   succeed against the v6 Snapshot report.
5. `MetricContract.md` and `.agents/skills/external-deep-analysis/SKILL.md`
   Step 18 list and describe both new categories consistently.

## Notes

- Risk tier: **Tier 2** — scoped behavior change to code-quality-metrics
  scripts/contracts and `/external-deep-analysis` Step 18 agent guidance;
  touches no engine determinism/CRC, wire, serialization, save/replay,
  threading, or build/bootstrap coordination.
- No C++ or GLSL files are modified; no MSBuild target build is required.
