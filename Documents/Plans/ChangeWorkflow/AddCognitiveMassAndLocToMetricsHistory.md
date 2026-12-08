<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T23:09:23.804Z","dependsOn":[],"tier":2} -->
# Add Cognitive Mass and Total LOC to Code-Quality Metrics History

## Context

`CodeQualityMetricsHistory.jsonl` (`code-quality-metrics-history/v3`) currently
tracks only one code-quality dimension: `verbosity` (cloned SLOC divided by
parsed SLOC), overall and across five history areas (`verbosityEngine`,
`verbosityCommon`, `verbosityDataPacker`, `verbosityGame`,
`verbosityAgentTools`), alongside unplotted `supported` and `parsed` file
counts. It records no complexity or codebase-size series.

An empirical evaluation across commits `ae681f034` (pre-sweep), `6004e5db9`
(post-sweep), and `350e622e7` (after 68 Plans executed) over 340 changed C++
files (319 matched-file cohort) measured both native `ThirdParty/scb-check`
metrics and existing Broken Engine metrics:

- `high_cog_mass` (sum of `cog_complexity * sqrt(sloc)` over functions with
  `cog_complexity > 10`, already computed by `ThirdParty/scb-check` in
  `ThirdParty/scb-check/src/scb_check/tree_walking/models.py` lines 198, 231,
  and 239) dropped `-6.4%` on the full changed set (`82,315.13` to
  `77,036.79`) and `-11.7%` on the matched cohort. It is orthogonal to
  `verbosity` (per-file delta Pearson `r = +0.08`, Spearman `rho = 0.00`) and
  is the strongest single representative of the 14-metric complexity/mass
  cluster (`r = 0.90-0.99`).
- `total_loc` (parsed SLOC, already computed as `total` in
  `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`
  line 127 as the denominator of `verbosity`) dropped `-4.3%` on the full
  changed set (`47,947` to `45,894`) and `-6.5%` on the matched cohort. It is
  orthogonal to `verbosity` (`delta r = +0.14`, `rho = -0.04`) and provides
  codebase-size context for interpreting absolute `high_cog_mass` over time.

Adding both metrics requires zero new parser work and gives the over-time
history orthogonal coverage of duplication (`verbosity`), cognitive complexity
mass (`highCogMass`), and size (`totalLoc`).

## Design

### Snapshot and Compare report additions (`broken-engine-code-quality-metrics/v5`)

- In `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`:
  - Bump `SCHEMA` (line 11) from `broken-engine-code-quality-metrics/v4` to
    `broken-engine-code-quality-metrics/v5` and require `adapterVersion == "9"`
    (line 437), updating `adapterVersion` to `'9'` in
    `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`
    (line 453). No backward compatibility with v4.
  - In `capture()` (lines 330-333), read `f.cog_complexity` from each
    `SymbolIR` in `result.flags.findings.all_functions` (alongside existing
    `f.sloc` and `f.cyc_complexity`) so per-scope `highCogMass` can be summed
    as `sum(cog * sqrt(sloc))` for functions with `cog > 10`.
  - Add `highCogMass` and `totalLoc` to the scalar metric map in `metrics()`
    (line 126), `aggregate()` (line 138), the empty corpus map in `capture()`
    (line 288), and `deltas()` (line 356):
    - Recommended shape for `highCogMass`: `MetricValue` with `numerator` and
      `value` equal to the scope's summed cognitive mass for `cog > 10`
      functions, and `denominator = 1` when the scope contains at least one
      function (else `0`, `applicable: false`, `value: null`), matching
      `excessDecisions` and `sameNameForwarders`.
    - Recommended shape for `totalLoc`: `MetricValue` with `numerator` and
      `value` equal to `sum(len(x) for x in sloc.values())` (parsed SLOC), and
      `denominator = 1` when the scope contains at least one parsed file (else
      `0`, `applicable: false`, `value: null`).
  - Keep `outliers` and `targetOutliers` restricted to `verbosity` (neither
    `highCogMass` nor `totalLoc` enters outlier or Phase-0 hint buckets).

### History table and SVG chart additions (`code-quality-metrics-history/v4`)

- In `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`:
  - Bump `$script:HeaderText` (line 18) from `code-quality-metrics-history/v3`
    to `code-quality-metrics-history/v4` (rejecting v3 and older headers) and
    update `Get-SnapshotEvidence` (line 297) to require
    `broken-engine-code-quality-metrics/v5`.
  - Add `highCogMass` and `totalLoc` to `$script:RowFields` (line 20),
    `Read-History` (lines 148-173), `Get-SnapshotEvidence` (lines 296-319),
    `New-Row` (lines 322-328), and carry-forward rows (lines 357-361).
    Validate `highCogMass` as a non-negative finite JSON number or `null` and
    `totalLoc` as a non-negative JSON integer or `null` (so pre-v4 archive rows
    carry `null` cleanly while newly measured v4 rows carry numeric values).
  - Bump receipt schema versions in `New-Contract` (line 513) to
    `broken-engine-code-quality-history-contract/v4` and `Invoke-Generate`
    (line 538) to `broken-engine-code-quality-history-update/v5`.
  - Keep the exact three output filenames (`CodeQualityMetricsHistory.jsonl`,
    `CodeQualityMetricsHistory.svg`, `CodeQualityMetricsHistoryOverlay.svg`) so
    `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1` and
    `Invoke-FinalizeCandidateCommit.ps1` need no file-list changes:
    - Recommended SVG layout: expand `New-HistorySvg` (line 416) from 6 stacked
      bands to 8 stacked bands inside the fixed `3840x2160` canvas — the 6
      existing `verbosity` bands sharing one `[0, 1]` y range, plus one
      independently scaled band for `highCogMass` and one independently scaled
      band for `totalLoc` (with integer or compact axis labels appropriate to
      each series' scale, skipping `null` pre-v4 archive rows).
    - Keep `New-HistoryOverlaySvg` (line 442) plotting the 6 `verbosity` series
      that share the `[0, 1]` ratio scale.
- Perform the one-time v3-to-v4 conversion of the tracked
  `.agents/skills/code-quality-metrics/references/history/CodeQualityMetricsHistory.jsonl`
  and its two tracked SVGs (setting `highCogMass: null` and `totalLoc: null` on
  pre-v4 rows, matching the one-time v3 cutover noted in
  `references/history/README.md` line 10). Note that
  `Invoke-FinalizeLanding.ps1` lines 411-416 (`Assert-NoHistorySourceChanges`)
  forbids ordinary session patches from modifying those three reserved paths
  and reads `<PrimaryTip>:...CodeQualityMetricsHistory.jsonl`; coordinate the
  one-time v4 schema cutover with the landing procedure accordingly.

### Contract and documentation updates

- Update `.agents/skills/code-quality-metrics/references/MetricContract.md`,
  `.agents/skills/code-quality-metrics/references/HistoryContract.md`, and
  `.agents/skills/code-quality-metrics/references/history/README.md` to match
  the v5 report schema, v4 history table schema, bumped receipt schemas, and
  8-band SVG layout.

## Critical files

- `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`
- `.agents/skills/code-quality-metrics/references/MetricContract.md`
- `.agents/skills/code-quality-metrics/references/HistoryContract.md`
- `.agents/skills/code-quality-metrics/references/history/README.md`
- `.agents/skills/code-quality-metrics/references/history/CodeQualityMetricsHistory.jsonl`
- `.agents/skills/code-quality-metrics/references/history/CodeQualityMetricsHistory.svg`
- `.agents/skills/code-quality-metrics/references/history/CodeQualityMetricsHistoryOverlay.svg`

## In scope

- `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`:
  `SCHEMA`, `metrics()`, `aggregate()`, `capture()`, `deltas()`, `build()`
  `adapterVersion` check.
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`:
  `adapterVersion` bump (`'9'`).
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`:
  `$script:HeaderText`, `$script:RowFields`, `Read-History`,
  `Get-SnapshotEvidence`, `New-Row`, `New-HistorySvg`, `New-Contract`,
  `Invoke-Generate`.
- One-time v3-to-v4 conversion of the three tracked history files under
  `.agents/skills/code-quality-metrics/references/history/`.
- Contract and README documentation updates in `MetricContract.md`,
  `HistoryContract.md`, and `references/history/README.md`.

## Out of scope

- Adding new Phase-0 advisory hint categories (`extremeCognitiveComplexityFunctions`,
  `highParamCountFunctions`) or modifying `.agents/skills/external-deep-analysis/`.
- Backfilling historical `highCogMass` or `totalLoc` values by re-analyzing
  archive commits.
- Adding new tracked SVG filenames or altering `Invoke-FinalizeLanding.ps1`'s
  three-file history overlay contract.
- Editing `ThirdParty/scb-check/` upstream sources.
- Benchmarking or optimizing analyzer runtime.

## Acceptance criteria

1. `Invoke-CodeQualityMetrics.ps1 -Mode Snapshot -Target Engine/Source -Scope Recursive -RepositoryRoot <root>`
   emits `schemaVersion: "broken-engine-code-quality-metrics/v5"` containing
   `highCogMass` and `totalLoc` in `corpusMetrics`, `targetMetrics`, `files[]`,
   and `areas[]`, with `totalLoc.numerator` equal to `verbosity.denominator`
   for every parsed scope and `highCogMass` equal to the sum of
   `cog_complexity * sqrt(sloc)` over `cog_complexity > 10` functions.
2. `Invoke-CodeQualityMetrics.ps1 -Mode Compare` emits `highCogMass` and
   `totalLoc` delta objects in `comparison.corpus`, `comparison.target`, and
   `comparison.commonParsedCohort.metrics`, and neither metric appears in
   `outliers` or `targetOutliers`.
3. `Invoke-CodeQualityMetricsHistory.ps1 -Mode Contract` and `-Mode Generate`
   reject a v3 header and accept the converted v4 table, emitting a new row
   with numeric `highCogMass` and `totalLoc` on `cpp-change` (or carrying
   previous values on `carry-forward`) and writing deterministic UTF-8 LF
   without BOM `CodeQualityMetricsHistory.jsonl`,
   `CodeQualityMetricsHistory.svg` (8 bands including `highCogMass` and
   `totalLoc`), and `CodeQualityMetricsHistoryOverlay.svg` (6 verbosity series).
4. `MetricContract.md`, `HistoryContract.md`, and `references/history/README.md`
   accurately document all updated schemas, fields, validation rules, and chart
   layouts with no stale v3/v4 references.

## Notes

- Risk tier: **Tier 2** — scoped behavior change to the code-quality-metrics
  tooling and its contract documentation; touches no engine determinism/CRC,
  wire, serialization, save/replay, threading, or build/bootstrap coordination.
- No C++ or GLSL files are modified; no MSBuild target build is required.
