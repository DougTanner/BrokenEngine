# Gaea 3 Wrapper Contract

Shared pure-PowerShell 7 invocation rules and JSON envelope contracts for
`/gaea3-modify` and `/gaea3-save`. The `/gaea3-load` envelope
(`broken-engine-gaea3-load/v2`) lives solely in
[gaea3-load](../../gaea3-load/SKILL.md#steps).

## Shared invocation rules

All `gaea3-shared` scripts run directly in PowerShell 7 from the worktree root
with `-NoProfile -NonInteractive -File` per
[AGENTS.md](../../../../AGENTS.md#directives) (Bundled scripts). No Python
runtime is used, and `Gaea.exe` / `Gaea.Swarm.exe` are never executed.

- Quoting: single-quote path arguments so `$` stays literal; double ASCII `'`
  as `''` (or Unicode quotes), or pass values via `$env:`.
- Exit codes: `0` (`pass`), `1` (`error`), `2` (`blocked`).
- Stdout: one compact UTF-8 JSON object per invocation for the load, validate,
  and save wrappers; `Invoke-Gaea3InspectNodes.ps1` emits plain text instead of
  a JSON envelope. Do not reconstruct validation or save logic inline.
- Path resolution: directory-qualified relative paths resolve from the
  repository root. Bare names or `.md` filenames resolve via `Temp/<arg>.md` or
  `Temp/<arg>`. Relative `-Output` paths resolve from the repository root;
  omitting `-Output` targets the sibling `.terrain` beside the input `.md`.
- Sidecar schema: `.passthrough.json` must carry `__schema:
  "gaea3-passthrough-v2"` with a valid
  `source_terrain.Assets.$values[0].Terrain.Nodes` object. Older
  `gaea3-passthrough-v1` or malformed sidecars are rejected with
  `passthrough.unreadable` (exit `2`, `blocked`; no backward compatibility).
  Regenerate the sidecar with `/gaea3-load`.

## Markdown validator contract

`Invoke-Gaea3Validate.ps1` (read-only) validates a Gaea 3 Markdown view via
`Test-Gaea3MarkdownView` in
[`../scripts/Gaea3Common.psm1`](../scripts/Gaea3Common.psm1). `/gaea3-modify`
runs it directly; `/gaea3-save` consumes its payload inside
[Save wrapper contract](#save-wrapper-contract).

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/gaea3-shared/scripts/Invoke-Gaea3Validate.ps1 -InputPath '<Temp/name.md>'
```

Envelope: `broken-engine-gaea3-markdown/v1` with top-level fields
`schemaVersion`, `status`, `code`, `message`, and `payload` (`markdownPath`,
`passthroughPath`, `nodeCount`, `edgeCount`, `entryCount`, `entriesTruncated`,
`entries`). Branch on `code`:

- `ok` (exit `0`, `pass`) — proceed.
- `markdown.entries-reported` (exit `0`, `pass` from
  `Invoke-Gaea3Validate.ps1`; exit `2`, `blocked` from unwaived
  `Invoke-Gaea3Save.ps1`) — `payload.entries` holds `{nodeId, rule, message}`
  objects (`messageTruncated: true` if clipped); each skill states its gate.
- `input.invalid`, `markdown.missing`, `markdown.unreadable`,
  `passthrough.missing`, `passthrough.unreadable`,
  `markdown.structure-unparsed` (exit `2`, `blocked`) — validator proved
  nothing; resolve first.
- `internal.error` (exit `1`, `error`) — stop and report `message`.
- Truncation: if `payload.entriesTruncated` is `true`, report
  `payload.entryCount` and note omitted entries (entry, message, and envelope
  caps are owned by `../scripts/Gaea3Common.psm1`); mark
  `messageTruncated: true` entries as clipped.

## Save wrapper contract

`Invoke-Gaea3Save.ps1` runs `Test-Gaea3MarkdownView` in-process before
`Save-Gaea3TerrainView`
([`../scripts/Gaea3Common.psm1`](../scripts/Gaea3Common.psm1)) and writes the
`.terrain` atomically via `Write-Gaea3FileAtomic`.

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/gaea3-shared/scripts/Invoke-Gaea3Save.ps1 -InputPath '<name-or-Temp/path.md>' [-Output '<path.terrain>'] [-AllowValidationEntries] [-AllowOverwrite]
```

Envelope: `broken-engine-gaea3-save/v2` with fields `schemaVersion`, `status`,
`code`, `message`, `inputPath`, `outputPath`, `nodeCount`, `edgeCount`,
`noteCount`, `validation` (`null` or `broken-engine-gaea3-markdown/v1`),
`warnings`, and `truncated` (warning cap `$script:MaximumWarnings` is owned by
`../scripts/Invoke-Gaea3Save.ps1`; `truncated` is `true` when warnings exceed
that cap or `validation.payload.entriesTruncated` is `true`).
`-AllowValidationEntries` waives `markdown.entries-reported` only, never
blocked codes. Branch on `code`:

- `ok` (exit `0`, `pass`) — read `outputPath`, `nodeCount`, `edgeCount`,
  `noteCount`, `warnings`, `truncated`, and any waived `validation`.
- `input.needs-user` (exit `2`, `blocked`) — resolve input path with the user.
- `output.exists` (exit `2`, `blocked`) — target `outputPath` exists and
  `-AllowOverwrite` was not passed.
- `markdown.entries-reported` and validator blocked codes (exit `2`, `blocked`)
  — handle `validation` per
  [Markdown validator contract](#markdown-validator-contract).
- `validation.failed`, `save.failed`, `save.output-missing`, `internal.error`
  (exit `1`, `error`) — stop and report `message`.
