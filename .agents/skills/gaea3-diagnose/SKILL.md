---
name: gaea3-diagnose
description: >-
  Diagnose why Gaea 3 rejected a .terrain file or failed a Swarm build, strictly
  read-only. Use when the user reports a Gaea 3 load/save error, Swarm failure,
  deactivated node, or Serilog ERR payload. Locates Gaea 3 UI or Swarm logs,
  decodes plain-text and base64+gzip ERR entries, and inspects Nodes.json plus
  reference .terrain files for valid node types, ports, directives, and
  properties.
argument-hint: [-LatestSwarm | -Blob <base64> | -LogPath <path>]
allowed-tools: [Read, PowerShell, Glob, Grep]
disable-model-invocation: true
---

# gaea3-diagnose

## Purpose

Locate and decode Gaea 3 UI or Swarm log errors, cross-reference `Nodes.json`
and reference `.terrain` files for valid node schemas, and report read-only fix
guidance.

## When to use

- Gaea 3 fails to open or save a `.terrain` file or reports a load error.
- A Gaea 3 Swarm build fails or produces a `CRASH_SWARM_*` log.
- A Gaea 3 node loads deactivated or behaves unexpectedly.
- Runtime crashes inside the Gaea 3 binary itself go to QuadSpinner support.

## Inputs

Honor explicit invocation arguments (`-LatestSwarm`, `-Blob <base64>`,
`-LogPath <path>`, `-LogDir <dir>`, `-Full`, `-TerrainPath <path>`) first. When
omitted, infer the log stream from the user's report, defaulting to `-Latest`.

## Steps

1. Choose the input stream for `Invoke-Gaea3DecodeErr.ps1` from invocation
   arguments or the user's report (`-Latest` for UI load/save failures,
   `-LatestSwarm` or `-Swarm` for Swarm builds, `-LogPath` for an explicit log,
   `-Blob` for a pasted base64 payload). Done when one stream is chosen.

2. Run `Invoke-Gaea3DecodeErr.ps1` for the chosen stream (add `-LogDir '<dir>'`
   to override the default log root, or `-Full` when stack traces help). Done
   when the version banner and relevant error or UI symptom are captured, or
   missing/unusable evidence stops the run.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea3-shared/scripts/Invoke-Gaea3DecodeErr.ps1 -Latest
   ```

   - Confirm the Serilog version banner and decoded or plain-text `ERR` entries
     match the reported failure.
   - On an empty Swarm log or no matching `ERR` in `-Latest`, check whether a
     prior log (`-LogPath`) or a UI symptom applies; on unusable `-Blob` input,
     report it and ask for the full payload or source log, then stop.

3. Classify the error against `### Common error patterns` and
   `node-conventions.md`, extracting node type, JSON path, property, rejected
   value, or missing member. Done when the likely cause and lookup target are
   known, or an unmatched error stops the run.

4. When a node type, port, directive, or property shape needs verification, run
   `Invoke-Gaea3InspectNodes.ps1` against `Nodes.json` and any reference
   `.terrain` files. Done when the valid schema is known or no lookup applies.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea3-shared/scripts/Invoke-Gaea3InspectNodes.ps1 -Type '<NodeType>'
   ```

   - Other modes: `-ListTypes`, `-Search '<pattern>'`, and
     `-TerrainPath '<ref.terrain>'`. For multiple `.terrain` paths, pass an
     array with `-Command`:

     ```powershell
     pwsh -NoProfile -NonInteractive -Command "& '.agents/skills/gaea3-shared/scripts/Invoke-Gaea3InspectNodes.ps1' -TerrainPath 'a.terrain','b.terrain'"
     ```
   - Use `-TerrainPath` with a known-good reference `.terrain` (authoritative
     over `Nodes.json`) when a node type is absent from `Nodes.json` or when
     confirming exact `$type`, port `Name`/`DisplayName`/`Type`, `Directives`,
     or enum/scalar values.

5. Report the read-only diagnosis: state the Gaea 3 version banner, decoded or
   plain-text error, likely cause, valid node/port/property shape from step 4,
   and concrete fix guidance for the user to apply in Gaea 3 (then re-run
   `gaea3-load` to refresh `Temp/`). Done when the report is delivered.

## Rules

- Operate strictly read-only through `Invoke-Gaea3DecodeErr.ps1` and
  `Invoke-Gaea3InspectNodes.ps1`, and report fixes for the user to apply in
  Gaea 3 instead of editing `.terrain`, `Temp/`, or log files, writing to
  `%LOCALAPPDATA%`, or invoking `Gaea.exe` or `Gaea.Swarm.exe`.
- Confusable locations: Gaea 3 logs live under Local AppData (default root
  owned by `Invoke-Gaea3DecodeErr.ps1`), not Gaea 2's Roaming AppData
  (`%APPDATA%\QuadSpinner\Gaea\2.0\Logs`).

### Common error patterns

| Observed error or symptom | Likely cause | Lookup / guidance |
|---|---|---|
| `JsonSerializationException: Error converting value ...` (enum) | UI label vs JSON enum mismatch | Run `-Type` or `-TerrainPath`; report the exact JSON enum name |
| `JsonSerializationException` missing required member / property | Required node or root field absent | Run `-Type` or compare against a reference `.terrain` via `-TerrainPath` |
| `JsonReaderException` or generic corrupt/missing-data alert | Truncated/malformed JSON or missing root key | Verify JSON completeness, then compare root keys against a reference `.terrain` |
| Plain-text UI `ERR` or deactivated node with no `ERR` | Runtime UI state or silent node deactivation | Report plain-text `ERR`; check `node-conventions.md` for deactivation rules |
| Swarm failure or empty Swarm log | Build-time evaluation error or unlogged exit | Run `-LatestSwarm`; use first-line exception message or request build context |

## References

- [`node-conventions.md`](../gaea3-shared/references/node-conventions.md) —
  Gaea 3 node ID, `$type`, `Directives`, `DisplayName`, and `Nodes.json` rules.
