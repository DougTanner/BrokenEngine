# Code-Quality Metrics Runtime Benchmark and Optimization

## Scope and Environment

This report records stage-level wall-clock timings for the Broken Engine
code-quality metrics pipeline before and after stateless script optimizations,
compares those optimizations against a native C++ port, and states why the
optimized stateless scripts are sufficient without a persistent cache or native
rewrite.

All measurements were taken on the same Windows x64 workstation against commit
`de89fd74be428c9f16e0d4592a5817cc252cf5bb` (613 supported C++ files) with a warm
virtual environment cache. The historical diff `Compare` benchmark measured the
working tree at `de89fd74be428c9f16e0d4592a5817cc252cf5bb` against baseline
`3f664bc4ab04ba38168ef6d321893688582968a2`, exercising both unchanged-file hits
(`ShadowUniforms.cpp` and unchanged corpus files) and changed-file misses
(`GlobalUniforms.cpp`, `Render.h`, and other modified corpus files).

At `de89fd74be428c9f16e0d4592a5817cc252cf5bb`, the newest row of
`CodeQualityMetricsHistory.jsonl` has no C++ diff to `HEAD`, so
`Invoke-CodeQualityMetricsHistory.ps1 -Mode Generate` executes the
`carry-forward` path end-to-end. The `cpp-change` measurement stages
(`Get-BootstrapIdentity`, `Get-CaptureManifest`, and `Snapshot -Commit`) were
benchmarked directly to cover both history execution paths.

## Baseline Stage Breakdown

### Python Analyzer Stages (613 Corpus Files, Single Side)

| Stage | Baseline (ms) | Share of Snapshot |
| --- | ---: | ---: |
| `normalize_cpp_bytes` (total) | 64,851.9 | 55.1% |
| — `_namespace_scope_at` (inside normalizer) | 62,896.4 | 53.4% |
| — `_mask_nested_aggregate_designators` | 448.5 | 0.4% |
| — `_lex_kinds` | 413.5 | 0.4% |
| — `_mask_comma_assignments` | 252.2 | 0.2% |
| — remaining masking passes | 360.1 | 0.3% |
| `baseline()` Git blob reads (613 `git show` calls) | 15,419.7 | 13.1% |
| `scb_check.pipeline.analyze_files` (total) | 13,290.7 | 11.3% |
| — `_parse_sources` (2nd parse + `_count_tree_nodes`) | 11,301.8 | 9.6% |
| — `detect_clones` | 1,916.0 | 1.6% |
| — `build_project` (`_with_unique_generic` + `effects`) | 34.9 | <0.1% |
| — `run_rules`, `_run_and_filter_rules`, `_build_flags` | 12.5 | <0.1% |
| `dispatch_parse` (1st `tree-sitter-cpp` parse) | 11,229.6 | 9.5% |
| `file_walks` (including duplicate `_lex_kinds`: 414.5 ms) | 1,629.1 | 1.4% |
| Post-analysis function projection (`.resolve()` loop) | 712.7 | 0.6% |
| `typed_signatures` (separate AST walk) | 576.6 | 0.5% |
| Temp directory normalized-file writes | 296.2 | 0.3% |
| `normalized_tree_problem` (full AST walk) | 229.3 | 0.2% |
| `current()` working-tree scan (Compare current side) | 384.3 | — |
| `norm()` + `json.dumps()` (Snapshot / Compare) | 33.5 / 16.2 | <0.1% |

### PowerShell Entry Point and History Stages

| Stage | Baseline (ms) |
| --- | ---: |
| `pwsh -NoProfile` startup | 161.1 |
| System `python` probe | 81.0 |
| `New-ImmutableScbCheckSource` (staging copy) | 128.1 |
| `Test-BootstrapEnvironment` (with `sg.exe --version`) | 425.2 |
| `Get-BootstrapIdentity` (in-process function) | 56.6 |
| `-Phase0Hints` `ConvertFrom-Json` + `New-CodeQualityDigest` | 66.2 + 421.5 |
| History `Read-CommitHistory` (2,263 v4 rows) | 1,030.7 |
| History `Get-GeneratePlans` (`git log` + `git diff`) | 117.8 |
| History `Get-CaptureManifest` (`cpp-change` stage, per call) | 225.2 |
| History `Get-BootstrapIdentity` child process (`cpp-change`, per call) | 1,051.4 |
| History `New-HistorySvg` (8-band SVG) | 603.7 |
| History `New-HistoryOverlaySvg` (6-line overlay SVG) | 494.8 |

### Bottleneck Ranking (Baseline)

1. **Quadratic normalizer rescan (`_namespace_scope_at`) — 62.9 s per side**:
   `normalize_cpp_bytes` called `_namespace_scope_at` on every non-empty line,
   rescanning from byte 0 to the current offset even though
   `_mask_namespace_declaration` only acts on lines beginning with `template` or
   `extern`. This single loop consumed 53.4% of Snapshot time and over 125 s of
   a two-sided Compare run.
2. **Per-file `git show` subprocesses (`baseline()`) — 15.4 s**: Spawning 613
   `git show <sha>:<path>` processes on Windows dominated commit corpus
   extraction.
3. **Redundant second parse and unused `scb_check` pipeline — 13.3 s per side**:
   `capture()` parsed every file once to validate the normalized tree and run
   walks, wrote the normalized bytes to a temporary directory, and then called
   `scb_check.pipeline.analyze_files`, which re-parsed every file from disk and
   ran unused rule/effect/flag passes (`_parse_sources` alone cost 11.3 s).
4. **No cross-side reuse in `Compare` — ~2x total work**: Unchanged files were
   normalized, parsed, walked, and signature-extracted twice on every Compare.
5. **Redundant walks, lexing, and path resolution — ~2.5 s per side**:
   Duplicate `_lex_kinds()` in `file_walks`, separate AST traversals in
   `normalized_tree_problem` and `typed_signatures`, and per-symbol
   `Path.resolve()` calls in post-processing.
6. **Redundant History capture validation — ~2.5 s per `cpp-change` row**:
   `Invoke-CodeQualityMetricsHistory.ps1` ran `Get-BootstrapIdentity` and
   `Get-CaptureManifest` three times (once in `Get-PreparedCapture`, plus before
   and after the single `BaseCommit` Snapshot in `Measure-Commit`), and
   `Test-BootstrapEnvironment` probed `sg.exe --version` on every invocation
   even though `disableSg` is fixed `true`.

## Path A vs. Path B Comparison

### Path A: Stateless Python and PowerShell Optimizations (Selected)

Path A eliminates wasted work at the source and applies stateless algorithmic
optimizations directly inside `.agents/skills/code-quality-metrics/scripts/`:

- **Zero new dependencies or build impact**: Keeps `ThirdParty/scb-check/`
  pristine, adds no vendored libraries, and touches no C++ engine or tool
  projects.
- **Exact metric parity**: Continues calling upstream `scb_check`'s
  `dispatch_parse`, `_with_unique_generic_function_names`, and `detect_clones`
  in memory, guaranteeing byte-for-byte identical v6 JSON and v4 history
  outputs.
- **Strictly stateless**: Reuses per-file parse/walk/signature results only
  in-memory across the two sides of a single `Compare` invocation, with no
  persistent cache files or invalidation risk.
- **Measured performance**: Reduces `Snapshot` from 117.8 s to 18.3 s (6.4x)
  and `Compare` from 223.0–317.9 s to 20.8–21.1 s (10.7x–15.0x).

### Path B: Native C++ Executable Port

Path B would replace the Python analyzer with a compiled Windows x64 C++ tool
linking `tree-sitter` and `tree-sitter-cpp` directly:

- **Tool placement**:
  - `Tools/AgentHarness/` is unsuitable: `Tools/AgentHarness/AGENTS.md` scopes
    it exclusively to the loopback client/server agent protocol and exclusive
    harness ownership, with no repository or analysis logic.
  - `Tools/WorktreeCli/` is unsuitable: `Tools/WorktreeCli/AGENTS.md` scopes it
    to serialized MSBuild invocation, landing leases, and the `Documents/Plans`
    scheduler; coupling a C++ parser and metrics schema into the coordination
    CLI would complicate a critical bootstrap executable.
  - A dedicated `Tools/CodeQualityMetrics/` project (sharing `Tools/ToolCommon/`
    and built through the AgentTools candidate/promotion pipeline) is the only
    clean placement.
- **Dependencies and `ThirdParty/` policy**: `tree-sitter` and
  `tree-sitter-cpp` are MIT-licensed and compatible with the permissive license
  list in `ThirdParty/AGENTS.md`, but vendoring them requires explicit user
  approval, attribution notices, `Prebuilts/` wrapper/project registration, and
  adds them to the primary incremental build run at worktree creation and
  `/reset-worktree`.
- **Reimplementation scope**: Requires reimplementing `scb_check`'s
  `GenericTreeSitterParser` (SLOC, cyclomatic complexity, cognitive complexity,
  `SymbolIR` extraction, generic-name disambiguation), `detect_clones` (AST
  normalization and group hashing), `normalize_code_quality_metrics_cpp.py`, and
  `Analyze-CodeQualityMetrics.py` in C++ with byte-for-byte parity against the
  v6 contract.
- **Projected speedup over optimized Path A**: In optimized Path A, 11.3 s of
  the 18.3 s `Snapshot` runtime is spent inside `scb_check`'s single-threaded
  Python AST traversal in `dispatch_parse`, plus 1.9 s in `normalize_cpp_bytes`,
  1.8 s in `detect_clones`, and 1.2 s in `file_walks`. A multi-threaded native
  C++ port would likely cut a single-commit `Snapshot` from ~18.3 s to ~2–4 s
  (~4.5x–9x faster than optimized Path A).

## Applied Optimizations and Before/After Timings

### End-to-End Command Timings

| Workload | Before (ms) | After (ms) | Speedup | Output Identity |
| --- | ---: | ---: | ---: | --- |
| `Snapshot -Commit` + `-Phase0Hints` | 117,783.2 | 18,344.3 | 6.42x | Byte-identical (2 files) |
| `Compare` (same baseline, all hits) | 222,957.8 | 20,814.3 | 10.71x | Byte-identical |
| `Compare` (diff baseline `3f664bc4`) | 317,895.8 | 21,141.9 | 15.04x | Byte-identical |
| `BootstrapIdentity` | 1,109.9 | 816.5 | 1.36x | Byte-identical |
| `History Generate` (`carry-forward`) | 4,199.4 | 2,786.7 | 1.51x | Byte-identical (3 files) |
| `History Generate` (`cpp-change`, est.) | ~124,000 | ~22,000 | ~5.6x | Single-pass capture |

The `cpp-change` History Generate estimate sums `Read-CommitHistory` (1.0 s),
`Get-GeneratePlans` (0.1 s), a single `Get-PreparedCapture` (`BootstrapIdentity`
0.8 s + `Get-CaptureManifest` 0.2 s, down from three passes costing ~3.8 s),
`Snapshot -Commit` (18.3 s, down from 117.8 s), and SVG rendering (1.1 s).

### Per-Stage Before/After Breakdown (Single-Side Snapshot)

| Stage / Optimization | Before (ms) | After (ms) | Speedup |
| --- | ---: | ---: | ---: |
| `normalize_cpp_bytes` (gated `_namespace_scope_at`) | 64,851.9 | 1,855.5 | 34.95x |
| — `_namespace_scope_at` alone | 62,896.4 | 12.4 | 5,072.3x |
| `baseline()` (`git cat-file --batch` vs. `git show`) | 15,419.7 | 145.2 | 106.20x |
| Direct in-memory `detect_clones` + symbols (no `analyze_files`) | 13,290.7 | 1,792.9 | 7.41x |
| Temp directory normalized-file writes (eliminated) | 296.2 | 0.0 | — |
| `normalized_tree_problem` (`root.has_error` fast path) | 229.3 | 0.6 | 382.17x |
| `file_walks` (shared `_lex_kinds` from normalizer) | 1,629.1 | 1,171.1 | 1.39x |
| `typed_signatures` (reused `function_definition` + `source`) | 576.6 | 205.1 | 2.81x |
| Post-analysis function projection (no `Path.resolve()`) | 712.7 | 8.3 | 85.87x |
| `dispatch_parse` (single in-memory parse, unchanged) | 11,229.6 | 11,309.8 | 1.0x |

All eight pre/post acceptance artifacts (`Snapshot` full report, `Snapshot`
Phase-0 hints digest, same-baseline `Compare`, historical-diff `Compare`,
`BootstrapIdentity`, and the three `History Generate` outputs) matched
byte-for-byte with identical SHA-256 digests.

## Recommendation

**Stateless Path A is sufficient; no follow-up Plan for a native C++ port or a
persistent per-file cache is warranted.**

Routine `Compare` runs now complete in ~21 s (down from 223–318 s) and
`Snapshot` runs complete in ~18.3 s (down from 117.8 s), removing metrics
runtime as a landing bottleneck while keeping the analyzer strictly stateless
and preserving upstream `ThirdParty/scb-check/` as the single source of truth.
Porting the pipeline to a new `Tools/CodeQualityMetrics/` executable and
vendoring `tree-sitter`/`tree-sitter-cpp` would add permanent maintenance,
parity-testing, and bootstrap-build overhead for only ~15 s of wall-clock
savings per landing. Similarly, adding a persistent on-disk cache and worktree
seeding would introduce cache-invalidation complexity that is unnecessary at a
~20 s runtime; the one-time historical backfill
(`Documents/Plans/ChangeWorkflow/BackfillHistoryHighCogMassAndTotalLoc.md`) can
keep any cross-commit blob reuse strictly in memory inside its temporary
one-off driver script.
