---
name: gaea2-save
description: Save edits from a Gaea 2 Markdown view back to a .terrain JSON file. Reconstitutes the Newtonsoft $id/$ref object graph; pairs with /gaea2-load and /gaea2-modify.
argument-hint: <name-or-Temp/path.md> [--output <path.terrain>]
allowed-tools: [Read, PowerShell]
disable-model-invocation: true
---

# gaea2-save

## Purpose

Convert a `Temp/<name>.md` (plus its `.passthrough.json` sidecar) back to a Gaea
2 `.terrain` JSON file.

## Inputs

The skill invocation's arguments hold a target name or path — either a bare name
(`Stylized Mountain`), a `.md` filename, or a full path — optionally followed by
`--output <path>`.

## Steps

1. Resolve input and output paths. Done when both paths (and any pre-overwrite
   capture) are fixed.
   - Ask which Markdown view to save if none was given; input paths follow
     [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
     Confirm the `.md` file exists first (if missing, resolve with the user or
     let the wrapper return `markdown.missing`); if the `.md` exists and
     `.passthrough.json` is missing, follow
     [`### Failure modes`](#failure-modes) before resolving `original_file`.
   - Output: `--output` if given; else `original_file` if the user asked to
     overwrite it (capture its pre-save contents for steps 4 and 6); else
     `Invoke-Gaea2Save.ps1`'s default sibling `.terrain` — determine whether it
     is a disposable export in `Temp/` distinct from `original_file`.

2. Run the save wrapper per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#save-wrapper-contract).
   Done when it returns.
   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1 -InputPath '<name-or-Temp/path.md>' [-Output '<path.terrain>'] [-AllowValidationEntries] [-AllowOverwrite]
   ```
   - Pass `-Output` for `--output`, a user-chosen path, or `original_file`; omit
     for the default sibling. Pass `-AllowOverwrite` on the first call only when
     step 1 established a disposable `Temp/` sibling distinct from
     `original_file`; omit it on the first call for `original_file`, user-chosen
     paths, or any sibling outside `Temp/` (let `output.exists` gate them in
     step 3).
   - Record content identities (e.g., hashes) of the Markdown file and
     `.passthrough.json` sidecar before an unwaived run when readable. Pass
     `-AllowValidationEntries` only after user approval of
     `markdown.entries-reported` while both match (refreshing `original_file`
     capture right before overwriting); if either changed, return to step 1.
   - [`save_terrain.py`](../gaea2-shared/scripts/save_terrain.py) owns parsing,
     reconstruction, and `$id`/`$ref`/port-parent fixups.

3. Act on `broken-engine-gaea2-save/v2` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#save-wrapper-contract)
   (`ok` → step 4). Done when `code` is handled.
   - `markdown.entries-reported` — show `validation.payload.entries` (with
     truncation per
     [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#markdown-validator-gating));
     ask the user to invoke `gaea2-modify` (client's explicit skill syntax) or
     approve re-running step 2 with `-AllowValidationEntries`.
   - `output.exists` — ask the user to confirm replacement (capturing
     `original_file` if overwriting it) before re-running with
     `-AllowOverwrite`, or to choose another `-Output` path (re-run without
     `-AllowOverwrite`).
   - `markdown.missing` / `input.needs-user` — resolve with user, return to step
     1.
   - `passthrough.missing` — follow [`### Failure modes`](#failure-modes).

4. Read the saved `.terrain` (JSON reader tolerant of bare `NaN`/`Infinity` from
   `save_terrain.py`) and confirm: `"$id": "1"` first with contiguous `$id`s,
   and intact Asset/Terrain/Nodes matching the pre-overwrite capture (steps 1
   or 3, when `original_file` was overwritten) or the original when available.
   Done when both hold.

5. Surface all step 3 `warnings` (noting `truncated: true`; caps live in
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#save-wrapper-contract)),
   plus node count, edge count, and output path. Done when reported.

6. If the user asks or confidence is low, diff against the pre-overwrite capture
   (steps 1 or 3) when `original_file` was overwritten, else `original_file` or
   a user-supplied original (if none exists, report unavailable). Ignore
   serialization noise (`$id`, viewport floats, Gaea-generated dates), compare
   Markdown dates and `$ref` targets by resolved location (node ID, port
   owner/name/ordinal, or nested path — never recursively expanding
   `Port.Parent`), and confirm remaining differences match the user's intended
   edits. Done when verified, unavailable, or unneeded.

## Rules

- Wrapper contract:
  [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).

### Round-trip caveats to surface

- `$id` values regenerate every save (Newtonsoft design); compare per step 6.
- `save_terrain.py` generates no timestamps (`fm_metadata_overlay` in
  `../gaea2-shared/scripts/save_terrain.py` owns precedence for keys present in
  each metadata template), whereas Gaea updates `DateLastSaved` on UI save;
  compare Markdown date edits per step 6.
- Float text can drift slightly (`repr(float)` vs C# `double.ToString("R")`,
  e.g. `15.870041` -> `15.870041000000001`); IEEE 754 values match — note, don't
  fix.
- Unknown property keys pass through verbatim into JSON; Gaea ignores them, so
  warn on suspicious keys.

### Failure modes

- `ERROR: sidecar not found` — `.passthrough.json` missing. Stop; preserve the
  resolved Markdown (move it aside if at the loader's `Temp/` output path; see
  [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#load-wrapper-contract)),
  ask the user to invoke `gaea2-load` (client's explicit skill syntax) on the
  original `.terrain` to regenerate `.passthrough.json`, then pair the preserved
  Markdown with that sidecar (same dir/basename) before retrying `gaea2-save`.
- `WARNING: edge ... not wired` — edge could not bind to an available target
  port (absent or occupied); save succeeds, but Gaea may leave it disconnected.
- `WARNING: node ... has no passthrough entry` — node absent from
  `.passthrough.json`; saver synthesizes `$type` (assuming `Nodes` namespace,
  wrong for automation/exporter nodes) and empty `Ports` (dropping incoming
  edges and leaving outgoing edges referencing absent outputs), which Gaea may
  reject.
