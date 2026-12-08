---
name: gaea2-diagnose
description: >-
  Diagnose why Gaea 2 rejected a .terrain file or failed a build. Use when the
  user reports an error like "File is corrupt or missing additional data",
  "Swarm failed to load", a node loading as deactivated (dashed border), or
  unexpected behavior after a /gaea2-save round-trip. Finds the latest Gaea 2
  session log (under %APPDATA%\QuadSpinner\Gaea\2.0\Logs — NOT Gaea 1's
  location), decodes its base64+gzip ERR payloads to extract the underlying
  Newtonsoft exception with JSON path, then cross-references the shipping
  Examples library to suggest the valid value or shape.
argument-hint: [--latest-swarm | --blob <base64> | --log <path>]
allowed-tools: [Read, Edit, PowerShell, Glob, Grep]
disable-model-invocation: true
---

# gaea2-diagnose

## Purpose

Find the right Gaea 2 log, decode the real Newtonsoft exception behind vague UI
or Swarm errors, cross-reference shipping samples for the valid value, and apply
or report the fix.

## When to use

- The user reports an error like "File is corrupt or missing additional data" or
  "Swarm failed to load".
- A node loads as deactivated (dashed border).
- Behavior is unexpected after a `gaea2-save` round-trip.
- This skill diagnoses without editing `.terrain`: property fixes follow step 6
  below; for structural graph changes, direct the user to invoke `gaea2-modify`
  using their client's explicit skill syntax.
- Runtime crashes in the Gaea binary itself go to QuadSpinner support, not this
  skill.

## Inputs

Honor explicit invocation arguments (`--latest-swarm`, `--blob <base64>`, or
`--log <path>`) first. When omitted, infer the stream from the user's report
per step 2, defaulting to `--latest` when the source is unknown.

## Steps

1. Dispatch Python via `Invoke-Gaea2Python.ps1` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#python-wrapper-dispatch)
   and
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
   Done when every call uses that form.

2. Pick the log stream by how Gaea was invoked. Done when one log stream and its
   reader are chosen.

   | Source of error | Log | How to read |
   |---|---|---|
   | File-open / file-save failure (UI) | Non-Swarm log via `find_latest_log` in `../gaea2-shared/scripts/decode_gaea_err.py` | `decode_gaea_err.py --latest` |
   | Build / "Swarm" failure (UI or DataPacker headless Swarm) | Swarm log via `find_latest_log` | `decode_gaea_err.py --latest-swarm` |
   | Caller pasted a specific log path | that path | `decode_gaea_err.py --log <path>` |
   | Caller pasted a base64 `ERR` payload | inline | `decode_gaea_err.py --blob <text>` |

3. Collect the diagnostic input via
   [`decode_gaea_err.py`](../gaea2-shared/scripts/decode_gaea_err.py) (owns
   `ERR` decoding and truncation handling) through step 1's wrapper for the
   chosen stream. Done when one decoded `ERR`, a plain-text Swarm log, or a
   captured no-`ERR` UI symptom is in hand, or missing/unusable evidence stops
   the run.

   ```powershell
   pwsh -NoProfile -NonInteractive -Command '& ''.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1'' -Script decode_gaea_err.py -Arguments ''--latest''; exit $LASTEXITCODE'
   ```

   - Decoded `ERR` lines arrive in `stdout`; pass `'--version','3'` for Gaea 3
     logs (log roots and `--version` default live in `LOG_DIR_BY_VERSION` /
     `decode_gaea_err.py`), and pass `'--full'` only when the stack trace
     helps.
   - Standalone `--blob`: on blank/unusable `stdout` (`ok`) or
     `python.script-failed`, report unusable payload, ask for full payload or
     source log, and stop.
   - Log modes (`--latest`, `--latest-swarm`, `--log`):
     - On `python.script-failed` (missing/unreadable log), report `stderr`, then
       carry a known UI symptom to step 4 or ask for the source log.
     - On `ok`, if `truncated` is true with no matching `ERR`, resolve the tail
       (e.g. via `--blob`) or report incomplete evidence rather than taking the
       no-match branch.
     - Confirm any decoded exception (or plain-text Swarm log and its error)
       matches the reported failure/build before diagnosing or editing; for
       `--latest`, if an untruncated log has no relevant entry, try the previous
       non-Swarm log matching `find_latest_log`. When untruncated `ok` leaves no
       relevant decoded exception (including after retry), read `<log_path>`
       from `stderr` (`# Log: <log_path>`): read a confirmed Swarm log as plain
       text for step 4, carry a non-Swarm UI symptom to step 4, or if neither
       exists, ask for the matching log or build context (or report incomplete
       evidence) and stop.

4. Classify step 3's input once against `### Common error patterns` below. Done
   when the matched row and next action are known, or the workflow stops on a
   matched stop row or unmatched input.

   - Decoded `ERR`: extract what the matched row needs (enum: JSON path,
     property, and rejected value; `missing required member` / `Required
     property`: member name and JSON path); for a node path, resolve the owning
     node type from the failing terrain (or report missing context if a
     standalone `--blob` omits it); for a non-node path, inspect the
     corresponding object in a known-good `.terrain`.
   - No usable decoded `ERR` (UI symptom): follow the matching UI row.
   - Plain-text Swarm log: follow the matching Swarm row.
   - No pattern matches (decoded/plain-text exception or UI symptom): report
     the observed exception or symptom, path/message, available context, and
     what evidence is missing, then stop.

5. When step 4 calls for a sample lookup, run `inspect_samples.py` (same
   wrapper, answer in `stdout`); otherwise skip and report. Done when the valid
   value/shape is known or no lookup applies.

   ```powershell
   pwsh -NoProfile -NonInteractive -Command '& ''.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1'' -Script inspect_samples.py -Arguments ''--enum'',''SatMap.Library''; exit $LASTEXITCODE'
   ```

   Other `-Arguments`: `'--type','Erosion2'`, `'--ports','Combine'`,
   `'--field-grep','Library'`, `'--list-types'` (query scope and exit behavior
   live in `../gaea2-shared/scripts/inspect_samples.py`). When a query omits a
   nested value or fails to match, inspect a full node in a shipping or
   known-good `.terrain` directly.

6. Apply or report the fix. Verify from user context or file state (not
   `original_file` path equality alone) that `Temp/<basename>.md` and
   `.passthrough.json` match the failing `.terrain` (or produced a failing
   `Temp/<basename>.terrain`). If verified and the fix is a Markdown property
   edit, edit `Temp/<basename>.md`, ask the user to invoke `gaea2-save`
   (client's explicit skill syntax), and retry in Gaea 2 (repeating from step 3
   on a second error). Route Mermaid topology changes per
   [When to use](#when-to-use). Otherwise — unverified provenance, no matching
   `Temp/` export, or non-property fix (e.g. missing root key in
   `.passthrough.json`) — report the fix. Done when load succeeds, a second
   error returns to step 3, or the fix is reported.

7. Promote durable constraints (stable enum, required field, deactivation rule)
   as a one-liner in `../gaea2-shared/references/node-conventions.md` under the
   matching section. Done when recorded or not durable.

## Rules

- Shipping examples (`SAMPLES_DIR_DEFAULT` in
  `../gaea2-shared/scripts/inspect_samples.py`) are authoritative over UI
  labels and docs (see `## Per-type enum constraints` in
  `../gaea2-shared/references/node-conventions.md`).

### Confusable locations

- `%APPDATA%\QuadSpinner\Gaea\Logs\` (without `2.0\`) is Gaea 1's log path.
  Different format, irrelevant to Gaea 2 errors.
- Gaea 3 logs live under Local AppData rather than Roaming AppData (see
  [Steps](#steps) step 3).
- If `2.0\Logs\` does not exist, Gaea 2 was never opened on this machine; if
  `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<Project>\` does not exist, no
  build has been attempted via the DataPacker pipeline.

### Common error patterns

UI / compressed-log errors (decoded form):

| Decoded message starts with… | Likely cause | Fix |
|---|---|---|
| `[Newtonsoft.Json.]JsonSerializationException: Error converting value "X" to type '<Type>'` (when `<Type>` is an enum) | Invalid enum value (UI-label vs JSON-name mismatch) | Confirm enum; `--enum NodeType.Property` (top-level node property) or inspect a known-good `.terrain`; write JSON name, or remove property only when a known-good sample (`<absent>`) or [node-conventions.md](../gaea2-shared/references/node-conventions.md#per-type-enum-constraints) confirms omission is intended |
| `JsonSerializationException: ... missing required member 'X'` or `Required property 'X' not found in JSON` | Required field absent | `--type <NodeType>` for node paths (step 5 fallback if omitted); non-node paths follow step 4 |
| `JsonReaderException: Unexpected end of content` or "File is corrupt or missing additional data" (no decoded error) | Truncated/malformed JSON, or missing root key (e.g. `Macros`) as one hypothesis for the generic alert | Verify JSON completeness first (using a reader tolerant of bare `NaN`/`Infinity`); if parseable, compare root keys with a known-good sample |
| No usable decoded ERR, but a node loads dashed/deactivated | Silent node deactivation | Check `../gaea2-shared/references/node-conventions.md` |
| ERR mentions `CompositeFailure` / a Swarm log | Build-time evaluation error | From UI log, re-run `--latest-swarm`; in Swarm log, inspect or report insufficient detail; without source context, ask for the originating log or build context |

Swarm errors (UI or DataPacker builds via `find_latest_log`; exit code is
DataPacker bake only):

| Message | Likely cause | What this means |
|---|---|---|
| `IOException: The handle is invalid` after `Opening <name>.terrain...` | Hypothesis: Swarm console-handle setup (`RunExecutableInNewConsole` in `Common/WindowsUtils.h`, DataPacker) | Stop and report: check `.terrain` in Gaea UI; confirm console setup from stack or launch evidence before attributing cause |
| `FileNotFoundException: Could not find file ...` | Missing or stale path | Stop and report missing path; check DataPacker arguments only if DataPacker launched the build |
| `Unhandled exception. <Type>: <message>` with obfuscated frames (`at .(...)`) | Generic .NET unhandled exception (obfuscated frames are noise) | Use only the first-line exception type and message |
| Exit code `3762504530` (`0xE0434352`) | Windows CLR unhandled-exception SEH code | No detail beyond ".NET crashed"; read Swarm log text |
