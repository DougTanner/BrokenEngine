# Gaea 2 Wrapper Contract

## Python wrapper dispatch

Run `gaea2-shared` Python scripts from the worktree root:

```powershell
pwsh -NoProfile -NonInteractive -Command '& ''.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1'' -Script <script.py> -Arguments ''<arg>'',''<arg>''; exit $LASTEXITCODE'
```

- Use single-quoted `-Command` per
  [AGENTS.md](../../../../AGENTS.md#directives) (Bundled scripts) so `$` stays
  literal (`-File` misparses leading-dash `-Arguments`). PowerShell treats ASCII
  `'` and Unicode quotes (`‘`/`’`/`‚`/`‛`, U+2018–U+201B) as delimiters at both
  outer and inner `-Command` layers: quadruple literal quotes (e.g. `''''`,
  `’’’’`) or pass values via `$env:`.
- Common envelope fields across all three wrappers: `schemaVersion`, `status`,
  `code`, `message`, `interpreter`, `pythonVersion`, `probeLine`,
  `installCommand`, `stdout`, `stderr`, `truncated`.
- Stdout is one `broken-engine-gaea2-python/v1` JSON object carrying the common
  fields plus `script`, `arguments`, `workingDirectory`, and `exitCode`
  (`../scripts/Gaea2PythonCommon.psm1` preserves valid `broken-engine-gaea2-*`
  `schemaVersion` JSON objects in `stdout` untruncated; other `stdout` and all
  `stderr` cap at `$script:MaximumOutputCharacters`).
- `code`: `ok` (read `stdout`); `python.missing`/`python.stale`
  ([Missing or stale Python](#missing-or-stale-python)); `python.script-failed`
  (nonzero `exitCode`; inspect `stdout` inner envelope or `stderr`);
  `script.not-found`, `probe.not-found`, `python.probe-failed`,
  `internal.error` (dispatch failed; report `message`).

## Missing or stale Python

For `python.missing` / `python.stale` from any `Invoke-Gaea2*.ps1` wrapper:

- The failed dispatch did not run; never install Python.
- Tell the user Python is missing or too old, quoting `message` (and
  `probeLine` when present); for `python.missing`, pass `installCommand` (null
  for `python.stale`, which the user upgrades), and stop until confirmed.

## Load wrapper contract

`Invoke-Gaea2Load.ps1` emits `broken-engine-gaea2-load/v2` JSON: common fields
plus `inputPath`, `markdownPath`, `passthroughPath`, and `versionDrift` (capped
by `$script:MaximumOutputCharacters` in `../scripts/Invoke-Gaea2Load.ps1`).

`code`: `ok` (read `markdownPath`, `passthroughPath`, `versionDrift`, `stderr`);
`input.needs-user` ([gaea2-load](../../gaea2-load/SKILL.md#steps) step 3);
`output.exists` (blocked when either output exists without `-AllowOverwrite`);
`python.missing`/`python.stale`
([Missing or stale Python](#missing-or-stale-python)); `input.not-found`,
`load.failed`, `load.output-missing`, `internal.error`, dispatch errors (stop;
report `message` and `stderr`).

`versionDrift` (`exitCode`, `state`, `notice`): `unchanged` / `baseline-cached`
continue silently; `changed` surfaces `notice` and continues; `undetected`
(Gaea version detection, fingerprint, or cache failure in
`../scripts/check_gaea_version.py`) and `unknown` (unexpected exit) surface
`notice` as a soft warning and continue.

## Save wrapper contract

`Invoke-Gaea2Save.ps1` chains `validate_markdown.py` before `save_terrain.py`
and emits `broken-engine-gaea2-save/v2` JSON: common fields plus `inputPath`,
`outputPath`, `validation` (null or pass-through
`broken-engine-gaea2-markdown/v1`), and `warnings` (capped by
`$script:MaximumOutputCharacters` and `$script:MaximumWarnings` in
`../scripts/Invoke-Gaea2Save.ps1`). `-AllowValidationEntries` waives
`markdown.entries-reported` only, never blocked codes.

`code`: `ok` (read `outputPath`, `warnings`, waived `validation`);
`input.needs-user` ([gaea2-save](../../gaea2-save/SKILL.md#steps) step 3);
`output.exists` (blocked when `outputPath` exists without `-AllowOverwrite`);
`python.missing`/`python.stale`
([Missing or stale Python](#missing-or-stale-python));
`markdown.entries-reported` and validator blocked codes (handle `validation` per
[Markdown validator gating](#markdown-validator-gating)); `validation.failed`,
`save.failed`, `save.output-missing`, `internal.error`, dispatch errors (stop;
report `message` and `stderr`).

## No inline reconstruction

For all `gaea2-*` wrappers and `Invoke-Gaea.ps1`:

- Paths: directory-qualified relative paths resolve from repo root. Bare names:
  `Invoke-Gaea2Load.ps1` under `$script:ExamplesDirectory`
  (`../scripts/Invoke-Gaea2Load.ps1`), outputs in `Temp/`;
  `Invoke-Gaea2Save.ps1` via `$resolved` (`../scripts/Invoke-Gaea2Save.ps1`),
  relative `-Output` from repo root; `Invoke-Gaea2Python.ps1` `-Script` in
  `.agents/skills/gaea2-shared/scripts/`.
- Single-layer `-File` arguments (`Invoke-Gaea2Load.ps1`,
  `Invoke-Gaea2Save.ps1`, `Invoke-Gaea.ps1`): single-quote so `$` stays
  literal; double ASCII `'` (`''`) or Unicode quotes
  ([Python wrapper dispatch](#python-wrapper-dispatch)), or pass via `$env:`.
- Exit codes: `0` (`pass`), `1` (`error`), `2` (`blocked`).
- Stderr: `gaea2-*` wrappers report it in `stderr` (and `warnings` for save),
  and `Invoke-Gaea2Python.ps1` also mirrors child stderr (`2>$null`
  suppresses); `Invoke-Gaea.ps1` has no top-level `stderr` (decode stderr
  surfaces only under `logDecodeError.stderr` per
  [Run wrapper contract](#run-wrapper-contract)).
- Delegate interpreter discovery, Python execution, and chaining to the wrapper.

## Markdown validator gating

`gaea2-modify` dispatches `validate_markdown.py` (read-only) from repo root;
`gaea2-save` consumes it via [Save wrapper contract](#save-wrapper-contract).
Both read `payload.entries` and truncation metadata identically:

```powershell
pwsh -NoProfile -NonInteractive -Command '& ''.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1'' -Script validate_markdown.py -Arguments ''<Temp/name.md>''; exit $LASTEXITCODE'
```

Outer dispatch and Python checks follow
[Python wrapper dispatch](#python-wrapper-dispatch) and
[Missing or stale Python](#missing-or-stale-python). Branch on the inner
`broken-engine-gaea2-markdown/v1` `code` from `stdout` (not exit code),
including under `python.script-failed`; fall back to `stderr` only if `stdout`
has no envelope:

- `ok` — proceed.
- `markdown.entries-reported` — `payload.entries` (`{nodeId, rule, message}`,
  `messageTruncated: true` if clipped); each skill states its gate.
- `input.invalid`, `markdown.missing`, `markdown.unreadable`,
  `passthrough.missing`, `passthrough.unreadable`,
  `markdown.structure-unparsed` — validator proved nothing; resolve first.
- `internal.error` — stop; report inner `message`.
- Truncation — if `payload.entriesTruncated`, report `payload.entryCount` and
  note omission (`MAXIMUM_ENTRIES` / `MAXIMUM_ENVELOPE_CHARACTERS` in
  `../scripts/validate_markdown.py`); mark `messageTruncated: true` entries as
  clipped.

## Run wrapper contract

`../scripts/Invoke-Gaea.ps1` runs Gaea 2 or 3 (`-Mode Swarm|Gui|Compare`,
`-Version 2|3` required for `Swarm`/`Gui`) and emits one UTF-8
`broken-engine-gaea-run/v1` JSON envelope on stdout using the exit codes in
[No inline reconstruction](#no-inline-reconstruction) and
`$script:MaximumOutputCharacters` text capping (`truncated: true` when
clipped).

- Install discovery (`Swarm`/`Gui`): `GAEA2_PATH` or `GAEA3_PATH` accepts an
  install directory or direct `.exe` path (sibling `Gaea.Swarm.exe` or
  `Gaea.exe` resolved from its parent), falling back to the default install
  paths in `Resolve-GaeaInstall` (`../scripts/Invoke-Gaea.ps1`).
- `Temp/` confinement: `-BuildPath`, `-OutputDir`, `-LeftPath`, and
  `-RightPath` must resolve under worktree `Temp/` (`path.outside-temp`
  otherwise); `-BuildPath`/`-OutputDir` default under `Temp/gaea-run/`. Source
  `.terrain` files are never modified.
- `-Mode Swarm`: maps `-TerrainPath`, `-BuildPath`, `-NodeId`, `-Resolution`,
  `-VarsPath` (omitted if empty `{}` JSON), `-Seed`, and `-Silent` to
  version-specific `Gaea.Swarm.exe` flags in `../scripts/Invoke-Gaea.ps1`,
  with runner-enforced `-TimeoutSeconds`. Launches Gaea 2 `Gaea.Swarm.exe` in
  a hidden console without piped stdio; captures Gaea 3 `Gaea.Swarm.exe`
  stdout/stderr locally in memory and surfaces capped CLI diagnostics in
  `message` on `swarm.edition-gated` and `swarm.failed` without adding
  top-level fields. Returns `producedFiles`, `exitCode`, `logPath`, `logTail`,
  `decodedErrors`, and `logDecodeError`.
- `-Mode Gui`: accepts `-Version`, `-TerrainPath`, `-OutputDir`,
  `-TimeoutSeconds`, and `-KeepOpen`. Launches `Gaea.exe`, captures a window
  PNG into `Temp/`, records `mainWindowTitle` and post-launch log fields, and
  closes only the spawned PID unless `-KeepOpen` is set.
- `-Mode Compare`: compares `-LeftPath` and `-RightPath` under `Temp/`,
  reporting `leftOnly`, `rightOnly`, `common` (byte sizes, SHA-256 hashes, and
  PNG dimensions), and `summary`.
- Log decoding (`Swarm`/`Gui`): calls `Invoke-Gaea2PythonEnvelope` in-process
  (without `-MirrorStderr`) on `decode_gaea_err.py --version <2|3> --log`. On
  `python.missing`/`python.stale` or decode failure, preserves pure-PowerShell
  `logTail` and reports `logDecodeError` without failing the run.
- `code`: `ok`; `swarm.edition-gated` (`blocked`, exit `2`); `install.not-found`
  (`blocked`); `path.outside-temp`, `input.invalid`, `input.not-found`,
  `swarm.timeout`, `swarm.failed`, `gui.timeout`, `gui.capture-failed`,
  `internal.error`.
