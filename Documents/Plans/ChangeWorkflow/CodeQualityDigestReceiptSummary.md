<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T00:28:08.095Z","dependsOn":[]} -->
# Emit the Phase-0 metric summary in the code-quality digest receipt

## Context

`/external-deep-analysis` Phase 0 (`.agents/skills/external-deep-analysis/SKILL.md`
step 4) dispatches one `researcher` running `/code-quality-metrics` `Snapshot`
with the Phase-0 hints digest, and its brief's `Required sections` ask the
researcher to compute and relay, from the digest and the retained full report:
the `targetSelection` path count (never `paths`), the target's and corpus's
`verbosity` and `excessDecisions` values, each `hints` category's `total` and
`emitted` counts, and the count of the full report's `current.skips` rows plus
the rows themselves under the shared handoff overflow rule. Step 6 keeps those
values because the digest carries no metric values, and the skill's
`## Handoff` reports the metric values and the scoped-hint total/emitted
counts so successive runs show the trend. The hint counts already sit in the
digest's `hints` (`{items,total,emitted}` per category, `MetricContract.md`
`-Digest` paragraph), and the path count is the length of the digest's
`targetSelection.paths`, because `New-CodeQualityDigest` copies the report's
whole `targetSelection` (`{kind,scope,target,paths}` for Snapshot,
`MetricContract.md` report shape). The skip count is in the digest's
`coverage` too: the Snapshot digest copies `current.corpusCounts`
(`Invoke-CodeQualityMetrics.ps1:349-351`) and the Compare digest copies
`comparison.coverage`, whose `current.corpus` is that same object, and
`Analyze-CodeQualityMetrics.py:354` derives `corpusCounts.omitted` and the
`current.skips` rows from the same omitted paths, so the corpus `omitted` count
equals the number of `current.skips` rows in both modes. Only the four metric
values and the skip rows need the full report.

The session that wrote this Plan was declaring that inline metrics result as a
named section of `.agents/skills/code-quality-metrics/SKILL.md` `## Handoff`,
which step 4's brief requests by name. Treat that shape as a hypothesis: the
executing session first reads the current `## Handoff` of that skill and
step 4 to confirm where the field list lives.

Every one of those values is already in the full report the script builds:
`current.targetMetrics` and `current.corpusMetrics`
(MetricValues `{applicable,value,numerator,denominator}`), and `current.skips`
(`.agents/skills/code-quality-metrics/references/MetricContract.md`, report
shape). Yet no mode of
`.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`
emits them compactly: `New-CodeQualityDigest` selects only `profile`,
`targetSelection` (with `paths`), `coverage`, `comparison`, and optional
`hints`, and under `-DigestPath` stdout is only the
`broken-engine-code-quality-digest-receipt/v1` line
`{schemaVersion,mode,digestPath,digestBytes}`
(`Invoke-CodeQualityMetrics.ps1:541`, documented in `MetricContract.md`
`-DigestPath` paragraph and `references/worker.md` step 3). So the researcher
must open the full report and hand-derive those fields, and the skill body
carries that field list. A progressive-disclosure review reported this as
misplacement: a program can produce the compact result.

No tests exist for `Invoke-CodeQualityMetrics.ps1`; the receipt's only
documented consumers are `MetricContract.md`, `references/worker.md`, and the
Phase-0 brief.

## Design

1. In `Invoke-CodeQualityMetrics.ps1`, extend the `-DigestPath` receipt and
   bump its version to `broken-engine-code-quality-digest-receipt/v2`. Author's
   recommendation for the added fields, appended after `digestBytes` and taken
   from the same parsed report `New-CodeQualityDigest` reads (Snapshot and
   Compare alike, so the receipt keeps one shape):
   - `pathCount` — the number of `targetSelection.paths`;
   - `targetMetrics` and `corpusMetrics` — each
     `{verbosity,excessDecisions}`, copying the whole MetricValues from
     `current.targetMetrics` and `current.corpusMetrics` so `applicable:false`
     survives.
   The digest file (`broken-engine-code-quality-evidence/v4`) and the full
   report are unchanged. No v1 receipt reader exists, so nothing else changes
   for the bump.
2. Update the receipt line in `MetricContract.md` (`-DigestPath` paragraph)
   and the receipt name in `references/worker.md` step 3 to v2 with the added
   fields.
3. Shorten the inline field list — in the named `/code-quality-metrics`
   `## Handoff` section when the Context hypothesis holds, otherwise in
   `/external-deep-analysis` step 4's `Required sections` — to the digest's
   `profile`, `targetSelection` `kind`, `scope`, and `target`, its `coverage`
   (whose corpus `omitted` count is the skip count), each `hints` category's
   `total` and `emitted` counts, and the receipt's added fields, the path count
   `pathCount` included, relayed verbatim. Keep the `current.skips` rows under
   the overflow rule, cited from the retained full report, because neither the
   digest nor the receipt carries them. Step 6 then cites the receipt for the
   metric values instead of explaining the digest's gap, and still keeps the
   hint counts and the parse omissions.

Decision pre-staged for the executing session: keep the `researcher` dispatch.
`.agents/references/change-workflow.md` role table row `researcher` assigns
`/code-quality-metrics` to that role and `/code-quality-metrics` `## Inputs`
dispatches one, so main running the script directly would also change that
row. The author recommends keeping the dispatch, since the compact receipt
already removes the full-report reads for the four metric values, and carries
the path count as `pathCount`, relayed verbatim; the skip count comes from the
digest's `coverage`, and the skip rows themselves still come from the full
report's `current.skips`.

## Critical files

- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetrics.ps1`
- `.agents/skills/code-quality-metrics/references/MetricContract.md`
- `.agents/skills/code-quality-metrics/references/worker.md`
- `.agents/skills/code-quality-metrics/SKILL.md`
- `.agents/skills/external-deep-analysis/SKILL.md`

## In scope

- The receipt construction under `$pendingDigestPath` in
  `Invoke-CodeQualityMetrics.ps1` (the `digest-receipt` hashtable), and the
  `New-CodeQualityDigest` call just before it, which parses the report inline,
  so that the parsed report is kept for the receipt.
- The `-DigestPath` receipt paragraph of `MetricContract.md`.
- The receipt mention in `references/worker.md` step 3.
- The named inline metrics section of `/code-quality-metrics` `## Handoff`,
  when it exists.
- `/external-deep-analysis` Phase 0 steps 4 and 6.

## Out of scope

- The digest (`broken-engine-code-quality-evidence/v4`), `-Digest` stdout, the
  full report schema, `hints`, and the analyzer.
- The history modes and their receipts (`HistoryContract.md`).
- The `researcher` row of `change-workflow.md` and `/code-quality-metrics`
  `## Inputs`.

## Acceptance criteria

- A `Snapshot` run with `-Phase0Hints -DigestPath` prints one
  `digest-receipt/v2` line whose `pathCount` and four MetricValues equal the
  full report's corresponding values.
- The Phase-0 inline field list no longer asks the researcher to derive those
  values from the full report or the digest, and still requests the receipt's
  `pathCount` relayed verbatim, the digest's `coverage` (carrying the skip
  count), each `hints` category's `total` and `emitted` counts, and the
  `current.skips` rows under the overflow rule, so `/external-deep-analysis`
  `## Handoff` keeps every value it reports.

## Notes

- Change Workflow tier: Tier 2. Trigger: one tool's output contract (a
  versioned stdout receipt read only by agents) plus its consuming skill prose;
  no determinism, wire, save/replay, threading, or trust surface, and no
  persisted file format changes.
- Verification: run `Snapshot` through `/code-quality-metrics` once with and
  once without `-DigestPath` on a small target and compare the receipt against
  the full report's fields.
