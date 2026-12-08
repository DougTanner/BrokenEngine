<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T23:09:42.732Z","dependsOn":["Documents/Plans/ChangeWorkflow/AddCognitiveExtremeAndParamCountPhase0Hints.md","Documents/Plans/ChangeWorkflow/AddCognitiveMassAndLocToMetricsHistory.md"],"tier":2} -->
# Benchmark and Optimize Code-Quality Metrics Runtime

## Context

`Invoke-CodeQualityMetrics.ps1 -Mode Compare` currently takes roughly 2 to 3.5
minutes per run (`.agents/skills/code-quality-metrics/references/worker.md`
lines 70-72), and `Snapshot` / `Invoke-CodeQualityMetricsHistory.ps1 -Mode
Generate` runs add noticeable latency to every landing that touches C++.

Code inspection of the current pipeline reveals several concrete runtime-cost
candidates, none of which have been broken down by stage timing yet:

- **Duplicate parsing per file**: in
  `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`
  lines 302-324, `capture()` normalizes and parses every file via `parse(f, ...)`
  for `normalized_tree_problem()`, `file_walks()`, and `typed_signatures()`,
  writes the normalized bytes to a temporary directory, and then calls
  `pipe.analyze_files(...)` (line 324), which reads and parses every file a
  second time.
- **Full-corpus recomputation in Compare**: `build()` (line 465) calls
  `capture()` independently on both `br` (baseline) and `before` (current),
  re-normalizing, re-parsing, and re-walking every unchanged corpus file on
  both sides.
- **Multiple AST walks and single-threaded execution**: `normalized_tree_problem()`
  (line 158), `file_walks()` (line 257), and `typed_signatures()` (line 176)
  each walk the tree-sitter AST separately in serial Python.
- **PowerShell and staging overhead**: `Invoke-CodeQualityMetrics.ps1` copies
  `ThirdParty/scb-check/src` into a fresh `Temp/CodeQualityMetrics/m-*` stage
  (line 130) and spawns a venv Python validation subprocess
  (`Test-BootstrapEnvironment`, line 194) on every invocation;
  `Invoke-CodeQualityMetricsHistory.ps1` invokes `BootstrapIdentity` three
  times around a single `Snapshot` (`Get-PreparedCapture` and `Measure-Commit`,
  lines 334-351).

This Plan uses an investigation-plus-bounded-optimization structure: measure
every stage first, compare Python/PowerShell optimizations against a native C++
port with measured evidence, apply bounded behavior-preserving wins inside
`.agents/skills/code-quality-metrics/scripts/`, and file a separate follow-up
Plan if a native C++ port is warranted.

## Design

### 1. Stage-level runtime benchmark (investigation portion)

- Measure wall-clock time for every stage of `Snapshot`, `Compare`, and
  `History Generate` (including the metrics added by the two prerequisite
  Plans):
  - PowerShell startup, `scb-check` source staging, and `Test-BootstrapEnvironment`
    validation.
  - Git corpus extraction (`current()` / `baseline()`).
  - C++ normalization (`normalize_cpp_bytes`).
  - `tree-sitter-cpp` parsing in the adapter loop vs. second parse inside
    `scb_check.pipeline.analyze_files`.
  - Per-file walks (`normalized_tree_problem`, `file_walks`, `typed_signatures`,
    including nesting, forwarders, uncalled-reference counting, and param-count).
  - `scb_check.pipeline.analyze_files` breakdown (clone detection vs. CC/Cog
    calculation vs. symbol extraction).
  - JSON serialization, `-Digest` / `-Phase0Hints` generation, and History SVG
    rendering.
- Record the measured breakdown, bottleneck ranking, and option comparison in
  `Documents/Investigations/ChangeWorkflow/CodeQualityMetricsRuntimeBenchmark.md`
  (without citing ephemeral `Temp/` paths).

### 2. Optimization path comparison

Compare two paths in the benchmark report using the measured stage timings:

- **Path A — Algorithmic / Python & PowerShell optimizations** inside
  `.agents/skills/code-quality-metrics/scripts/`:
  - Eliminate redundant `tree-sitter-cpp` parses (e.g., caching parsed objects
    for the `pipe.dispatch_parse_source_file` hook during `capture()`).
  - Merge `normalized_tree_problem()`, `file_walks()`, and `typed_signatures()`
    into a single AST pass per file.
  - Reuse per-file normalization/walk/signature results for byte-identical
    files across `Compare` baseline and current sides.
  - Evaluate multiprocessing or thread-pool parallelism for per-file
    normalization/parsing/walks while preserving strict deterministic ordering
    and byte-identical JSON output.
  - Evaluate reducing redundant `BootstrapIdentity` / staging overhead where
    contract invariants permit.
- **Path B — Native C++ executable port**:
  - Evaluate whether a native C++ metrics analyzer belongs in:
    1. `Tools/AgentHarness/` (note `Tools/AgentHarness/AGENTS.md`: owns only
       the loopback client/server agent protocol and exclusive harness locks,
       with no repository or analysis behavior),
    2. `Tools/WorktreeCli/` (note `Tools/WorktreeCli/AGENTS.md`: owns only
       serialized MSBuild invocation, landing leases, and the `Documents/Plans`
       scheduler), or
    3. A dedicated tool under `Tools/` (e.g., `Tools/CodeQualityMetrics/`).
  - Evaluate required dependencies (`tree-sitter` C runtime and
    `tree-sitter-cpp` grammar, license/vendoring rules under
    `ThirdParty/AGENTS.md`, `Prebuilts/` build and session bootstrap impact),
    reimplementation scope vs. `ThirdParty/scb-check` clone detection and
    CC/Cog calculation, and projected speedup over optimized Path A.

### 3. Bounded implementation and follow-up routing

- Apply only clearly justified, behavior-preserving Path A optimizations inside
  `.agents/skills/code-quality-metrics/scripts/` (never editing
  `ThirdParty/scb-check/`). Verify byte-for-byte identical JSON output on both
  `Snapshot` (including `-Phase0Hints`) and `Compare` against the pre-edit
  baseline on the same commit/targets, and record before/after timings in the
  benchmark report.
- Do not implement a C++ tool port inside this Plan. If measured post-Path-A
  timings still show a native C++ port is warranted, record the architecture
  recommendation in the benchmark report and file a separate follow-up Plan via
  `/create-follow-up-plans` (targeting `Tools/` and the appropriate Tier) for
  user decision and implementation.

## Critical files

- `.agents/skills/code-quality-metrics/scripts/Analyze-CodeQualityMetrics.py`
- `.agents/skills/code-quality-metrics/scripts/normalize_code_quality_metrics_cpp.py`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`
- `.agents/skills/code-quality-metrics/references/worker.md`
- `Documents/Investigations/ChangeWorkflow/CodeQualityMetricsRuntimeBenchmark.md`
- `Tools/AgentHarness/AGENTS.md` (read-only architectural boundary evaluation)
- `Tools/WorktreeCli/AGENTS.md` (read-only architectural boundary evaluation)

## In scope

- Stage-level timing instrumentation (temporary during measurement, removed
  before landing) and durable benchmark report at
  `Documents/Investigations/ChangeWorkflow/CodeQualityMetricsRuntimeBenchmark.md`.
- Evidence-based comparison of Path A (Python/PowerShell optimizations) and
  Path B (native C++ tool placement, dependencies, and projected speedup).
- Bounded, behavior-preserving Path A runtime optimizations inside
  `.agents/skills/code-quality-metrics/scripts/` that preserve deterministic
  JSON/SVG output and existing security/drift/contract invariants.
- Updating `.agents/skills/code-quality-metrics/references/worker.md` Compare
  runtime guidance if measured duration changes materially.
- Filing a follow-up Plan via `/create-follow-up-plans` if measured evidence
  justifies a native C++ port.

## Out of scope

- Modifying `Tools/AgentHarness/`, `Tools/WorktreeCli/`, `Tools/ToolCommon/`,
  or creating a new C++ tool project.
- Vendoring `tree-sitter` / `tree-sitter-cpp` into `ThirdParty/` or modifying
  `ThirdParty/scb-check/`.
- Changing metric definitions, JSON schema versions, History table format, or
  Phase-0 hint thresholds.
- Weakening drift checks, reparse-point checks, or immutable staging security
  guarantees.

## Acceptance criteria

1. `Documents/Investigations/ChangeWorkflow/CodeQualityMetricsRuntimeBenchmark.md`
   records measured per-stage wall-clock timings for `Snapshot`, `Compare`, and
   `History Generate`, compares Path A and Path B (explicitly evaluating
   `Tools/AgentHarness/`, `Tools/WorktreeCli/`, and a separate tool under
   `Tools/`), and reports before/after timings for every applied optimization.
2. Every applied Path A optimization produces byte-for-byte identical JSON
   output for `Snapshot` (`-OutputPath` and `-Phase0Hints`) and `Compare`
   against the unoptimized baseline on the same commit and targets, and
   identical `History Generate` outputs.
3. No temporary timing instrumentation remains in tracked files, and
   `ThirdParty/scb-check/` and `Tools/` remain unmodified.
4. If measured post-Path-A runtime still warrants a native C++ port, a
   decision-framed follow-up Plan is filed via `/create-follow-up-plans`;
   otherwise the benchmark report explicitly documents why Path A is sufficient.

## Notes

- Risk tier: **Tier 2** — scoped investigation and behavior-preserving runtime
  optimization inside `.agents/skills/code-quality-metrics/scripts/`; touches
  no engine determinism/CRC, wire, serialization, save/replay, threading, C++
  tool architecture, or build/bootstrap coordination.
- No C++ or GLSL files are modified; no MSBuild target build is required.
