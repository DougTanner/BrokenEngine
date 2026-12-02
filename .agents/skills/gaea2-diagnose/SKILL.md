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

1. Set up Python dispatch via `Invoke-Gaea2Python.ps1` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#python-wrapper-dispatch)
   and
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
   Done when every later script call uses that dispatch form.

2. Pick the log stream by how Gaea was invoked. Done when one log stream and its
   reader are chosen.

   | Source of error | Log | How to read |
   |---|---|---|
   | File-open / file-save failure (UI) | Non-Swarm log via `find_latest_log` in `../gaea2-shared/scripts/decode_gaea_err.py` | `decode_gaea_err.py --latest` |
   | Build / "Swarm" failure (UI or DataPacker headless Swarm) | Swarm log via `find_latest_log` in `../gaea2-shared/scripts/decode_gaea_err.py` | `decode_gaea_err.py --latest-swarm` |
   | Caller pasted a specific log path | that path | `decode_gaea_err.py --log <path>` |
   | Caller pasted a base64 `ERR` payload | inline | `decode_gaea_err.py --blob <text>` |

3. Collect the diagnostic input via
   [`decode_gaea_err.py`](../gaea2-shared/scripts/decode_gaea_err.py) (owns
   `ERR` decoding and truncation handling) through step 1's wrapper for the
   chosen stream. Done when one decoded `ERR`, a plain-text Swarm log, or a
   captured no-`ERR` UI symptom is in hand, or an unusable `--blob` stops the
   run.

   ```powershell
   pwsh -NoProfile -NonInteractive -Command '& ''.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1'' -Script decode_gaea_err.py -Arguments ''--latest''; exit $LASTEXITCODE'
   ```

   - Decoded `ERR` lines arrive in `stdout`; pass `'--full'` only when the full
     stack trace helps.
   - Standalone `--blob`: if `code: 'ok'` yields blank/unusable `stdout`, or
     `code: 'python.script-failed'`, report an unusable standalone payload, ask
     for the full payload or source log, and stop (`--blob` emits no `# Log:`
     marker).
   - Log modes (`--latest`, `--latest-swarm`, `--log`):
     - On `python.script-failed` (missing/unreadable log), report `stderr`, then
       carry a known UI symptom to step 4 or ask for the source log.
     - On `ok`, if `truncated` is true with no matching `ERR`, resolve the tail
       (e.g. decode the relevant `ERR` via `--blob`) or report incomplete
       evidence rather than taking the no-match branch.
     - Confirm any decoded exception matches the reported failure before
       diagnosing or editing; for `--latest`, if an untruncated log has no
       relevant entry, try the previous non-Swarm log matching `find_latest_log`
       in `../gaea2-shared/scripts/decode_gaea_err.py`. When untruncated `ok`
       leaves no relevant decoded exception (empty `stdout`, undecodable `ERR`,
       or unrelated exceptions — including after retry), read `<log_path>` from
       `stderr` (`# Log: <log_path>`): read a Swarm log as plain text for step
       4; for a non-Swarm UI log, carry the UI symptom to step 4.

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
   - Plain-text Swarm log: follow the matching headless Swarm row.
   - No pattern matches (decoded/plain-text exception or UI symptom): report
     the observed exception or symptom, path/message, available context, and
     what evidence is missing, then stop.

5. Find the valid value via `inspect_samples.py` (same wrapper, answer in
   `stdout`) when step 4's matched pattern calls for a sample lookup; skip and
   report the diagnosis whenever step 4 identifies no sample query. Done when
   the valid value/shape is known or no lookup applies.

   ```powershell
   pwsh -NoProfile -NonInteractive -Command '& ''.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1'' -Script inspect_samples.py -Arguments ''--enum'',''SatMap.Library''; exit $LASTEXITCODE'
   ```

   Other `-Arguments`: `'--type','Erosion2'`, `'--ports','Combine'`,
   `'--field-grep','Library'`, `'--list-types'` (query scope and exit behavior
   live in `../gaea2-shared/scripts/inspect_samples.py`). When a query omits a
   nested value or fails to match, inspect a full node in a shipping or
   known-good `.terrain` directly.

6. Apply or report the fix. Because `original_file` records only the load-time
   path, verify from user context or file state (not path equality alone) that
   the current `Temp/<basename>.md` and `.passthrough.json` pair corresponds to
   the failing `.terrain` version (or produced a failing saved
   `Temp/<basename>.terrain`). If verified and editable in Markdown, edit
   `Temp/<basename>.md`, ask the user to invoke `gaea2-save` (client's explicit
   skill syntax), and retry in Gaea 2 (repeating from step 3 on a second error).
   Otherwise — unverified provenance, no matching `Temp/` export, or fix outside
   editable Markdown (e.g. missing root key in `.passthrough.json`) — report the
   fix. Done when load succeeds, a second error returns to step 3, or the fix is
   reported.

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
- If `2.0\Logs\` does not exist, Gaea 2 was never opened on this machine; if
  `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<Project>\` does not exist, no
  build has been attempted via the DataPacker pipeline.

### Common error patterns

UI / compressed-log errors (decoded form):

| Decoded message starts with… | Likely cause | Fix |
|---|---|---|
| `[Newtonsoft.Json.]JsonSerializationException: Error converting value "X" to type '<Type>'` (when `<Type>` is an enum) | Invalid enum value (UI-label vs JSON-name mismatch) | Confirm `<Type>` is an enum, then `--enum NodeType.Property` and write JSON name |
| `JsonSerializationException: ... missing required member 'X'` or `Required property 'X' not found in JSON` | Required field absent | `--type <NodeType>` for node paths (step 5 fallback if omitted), or compare the corresponding object in a known-good `.terrain` for non-node paths |
| `JsonReaderException: Unexpected end of content` or "File is corrupt or missing additional data" (no decoded error) | Truncated/malformed JSON, or missing root key (e.g. `Macros`) as one hypothesis for the generic alert | Verify JSON completeness first (using a reader tolerant of bare `NaN`/`Infinity`); if parseable, compare root keys with a known-good sample |
| No usable decoded ERR, but a node loads dashed/deactivated | Silent node deactivation | Check `../gaea2-shared/references/node-conventions.md` |
| ERR mentions `CompositeFailure` / a Swarm log | Build-time evaluation error | From UI log, re-run `--latest-swarm`; in Swarm log, inspect or report insufficient detail; without source context, ask for the originating log or build context |

Headless / DataPacker-invoked Swarm errors (`*-SWARM.txt`; exit code from
DataPacker bake failure):

| Message | Likely cause | What this means |
|---|---|---|
| `IOException: The handle is invalid` after `Opening <name>.terrain...` | Swarm process console-handle setup (see `RunExecutableInNewConsole` in `Common/WindowsUtils.h`); not `.terrain` content | Stop and report: open `.terrain` in Gaea UI to confirm file health; if UI loads it, the fault is Swarm process environment |
| `FileNotFoundException: Could not find file ...` | Wrong or stale path from DataPacker | Stop and report: check DataPacker invocation arguments |
| `Unhandled exception. <Type>: <message>` with obfuscated frames (`at .(...)`) | Generic .NET unhandled exception (obfuscated frames are noise) | Use only the first-line exception type and message |
| Exit code `3762504530` (`0xE0434352`) | Standard Windows CLR unhandled-exception SEH code | No detail beyond ".NET crashed"; read Swarm log text |
