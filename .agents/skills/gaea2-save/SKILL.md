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

1. Resolve input and output paths. Done when both paths are fixed (and any
   pre-overwrite snapshot is captured).
   - If no target is given, ask which Markdown view to save. Input paths follow
     [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction);
     step 2 reports missing `.md`/`.passthrough.json` for step 3.
   - Output: `--output` if given; else `original_file` if the user asked to
     overwrite it; else `Invoke-Gaea2Save.ps1`'s sibling `.terrain`, prompting
     to confirm overwrite or pick an unused path if it already exists.
   - Before overwriting `original_file`, capture its pre-save contents for
     steps 4 and 6.

2. Run the save wrapper per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#save-wrapper-contract).
   Done when that call returns.
   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1 -InputPath '<name-or-Temp/path.md>' [-Output '<path.terrain>'] [-AllowValidationEntries]
   ```
   - Pass `-Output` for `--output`, a user-chosen path from step 1, or
     overwriting `original_file`; omit it only for an unused or confirmed
     default.
   - Capture both files' content identities (e.g., hashes) before an unwaived
     run when readable. Pass `-AllowValidationEntries` only after explicit user
     approval of `markdown.entries-reported` while both identities match
     (refreshing `original_file`'s pre-overwrite capture right before
     overwriting); if either changed, return to step 1 without waiving.
   - [`save_terrain.py`](../gaea2-shared/scripts/save_terrain.py) owns parsing,
     reconstruction, and `$id`/`$ref`/port-parent fixups; never reproduce them.

3. Act on the `broken-engine-gaea2-save/v2` envelope per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#save-wrapper-contract).
   Done when the envelope's `code` has been acted on (continuing to step 4 on
   `ok`).
   - `markdown.entries-reported` — show `validation.payload.entries` (with
     truncation reporting per
     [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#markdown-validator-gating))
     and ask the user to invoke `gaea2-modify` (via their client's explicit
     skill syntax) or give explicit approval to re-run step 2 with
     `-AllowValidationEntries`.
   - `markdown.missing` — resolve the path with the user and return to step 1.
   - `passthrough.missing` — follow [`### Failure modes`](#failure-modes).
   - `input.needs-user` — return to step 1.

4. Sanity-check the output. Read the produced `.terrain` (use a JSON reader
   tolerant of bare `NaN`/`Infinity` from `save_terrain.py`'s `json.dump`) and
   confirm both. Done when both hold.
   - First key is `"$id": "1"` and the `$id` sequence is contiguous.
   - Asset/Terrain/Nodes hierarchy is intact, and matches the original (or step
     1's pre-overwrite capture) when available.

5. Report the result. Surface every entry of step 3's `warnings` array (and
   report when `truncated` is true; see `### Failure modes` below), then report
   node count, edge count, and output path. Done when reported.

6. Diff output against the original (`original_file`, or step 1's capture when
   overwriting) if the user asks or confidence is low; if unavailable, use a
   user-supplied original or report unavailable. Ignore serialization noise
   (`$id`, viewport floats, Gaea-generated dates), but compare Markdown dates
   and compare `$ref` targets by resolved location (node ID, port
   owner/name/ordinal, or nested path — never recursively expanding
   `Port.Parent` backreferences) so `$id` renumbering causes no false diff
   while real `$ref` retargeting surfaces. Done when taken, reported
   unavailable, or not needed.

## Rules

- Wrapper path resolution, stderr handling, and no-inline-reconstruction rules
  live in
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

- `ERROR: sidecar not found` — `.passthrough.json` is missing. Stop; tell the
  user to preserve the edited Markdown, invoke `gaea2-load` (client's explicit
  skill syntax) on the original `.terrain` to regenerate `.passthrough.json`,
  and pair it with the preserved Markdown (same dir/basename) before retrying
  `gaea2-save`.
- `WARNING: edge ... not wired` — edge could not bind to an available matching
  port on the target (port absent from its catalogue or already occupied by an
  earlier edge); save writes the file, but Gaea may leave the input
  disconnected.
- `WARNING: node ... has no passthrough entry` — node is absent from
  `.passthrough.json`; saver synthesizes the FQN with an empty `Ports` list
  (dropping incoming edges and leaving outgoing edges referencing absent
  outputs), which Gaea may reject.
