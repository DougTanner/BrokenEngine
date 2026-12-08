---
name: gaea3-save
description: Save edits from a Gaea 3 Markdown view back to a .terrain JSON file. Patches the gaea3-passthrough-v2 snapshot in-place and renumbers Newtonsoft $id/$ref references; pairs with /gaea3-load and /gaea3-modify.
argument-hint: <name-or-Temp/path.md> [--output <path.terrain>]
allowed-tools: [Read, PowerShell]
disable-model-invocation: true
---

# gaea3-save

## Purpose

Convert a `Temp/<name>.md` (plus its `gaea3-passthrough-v2` `.passthrough.json`
sidecar) back to a Gaea 3 `.terrain` JSON file.

## Inputs

The skill invocation's arguments hold a target name or path — either a bare name
(`Island.3.0`), a `.md` filename, or a full path — optionally followed by
`--output <path>`.

## Steps

1. Resolve input and output paths. Done when both paths (and any pre-overwrite
   capture) are fixed.
   - Ask which Markdown view to save if none was given; input paths follow
     [wrapper-contract.md](../gaea3-shared/references/wrapper-contract.md#shared-invocation-rules).
     Confirm the `.md` file exists first (if missing, resolve with the user or
     let the wrapper return `markdown.missing`); if the `.md` exists and
     `.passthrough.json` is missing or invalid, follow
     [`### Failure modes`](#failure-modes) before resolving `original_file`.
   - Output: `--output` if given; else `original_file` if the user asked to
     overwrite it (capture its pre-save contents for step 6); else
     `Invoke-Gaea3Save.ps1`'s default sibling `.terrain` — determine whether it
     is a disposable export in `Temp/` distinct from `original_file`.

2. Run `Invoke-Gaea3Save.ps1` per
   [wrapper-contract.md](../gaea3-shared/references/wrapper-contract.md#save-wrapper-contract).
   Done when it returns.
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
   - `Save-Gaea3TerrainView` in
     [`../gaea3-shared/scripts/Gaea3Common.psm1`](../gaea3-shared/scripts/Gaea3Common.psm1)
     owns in-place patching of the five editable regions and
     `$id`/`$ref`/`Port.Parent` renumbering.

3. Act on `broken-engine-gaea3-save/v2` per
   [wrapper-contract.md](../gaea3-shared/references/wrapper-contract.md#save-wrapper-contract)
   (`ok` → step 4). Done when `code` is handled.
   - `markdown.entries-reported` — show `validation.payload.entries` (with
     truncation per
     [wrapper-contract.md](../gaea3-shared/references/wrapper-contract.md#markdown-validator-contract));
     ask the user to invoke `/gaea3-modify` (client's explicit skill syntax) or
     approve re-running step 2 with `-AllowValidationEntries`.
   - `output.exists` — ask the user to confirm replacement (capturing
     `original_file` if overwriting it) before re-running with
     `-AllowOverwrite`, or to choose another `-Output` path (re-run without
     `-AllowOverwrite`).
   - `markdown.missing` / `input.needs-user` — resolve with the user and return
     to step 1.
   - `passthrough.missing` / `passthrough.unreadable` — follow
     [`### Failure modes`](#failure-modes).

4. `Invoke-Gaea3Save.ps1` verifies the saved `.terrain` JSON invariants before
   returning `ok`; no manual JSON invariant inspection is needed. Done when step
   3 returned `ok`.

5. Surface all step 3 `warnings` (noting `truncated: true`), plus `nodeCount`,
   `edgeCount`, `noteCount`, and `outputPath`. Done when reported.

6. If the user asks or confidence is low, diff against the pre-overwrite capture
   (steps 1 or 3) when `original_file` was overwritten, else `original_file` or
   a user-supplied original (if none exists, report unavailable). Ignore
   serialization noise (`$id` renumbering, viewport floats, Gaea-generated
   dates), compare Markdown dates and `$ref` targets by resolved location (node
   ID, port owner/name/ordinal, or nested path — never recursively expanding
   `Port.Parent`), and confirm remaining differences match the user's intended
   edits. Done when verified, unavailable, or unneeded.

## Rules

- Wrapper contract:
  [wrapper-contract.md](../gaea3-shared/references/wrapper-contract.md#shared-invocation-rules).

### Round-trip caveats to surface

- `$id` values renumber contiguously on every save (Newtonsoft design); compare
  per step 6.
- `Save-Gaea3TerrainView` writes no new timestamps, whereas Gaea 3 updates
  `DateLastSaved` on UI save; compare Markdown date edits per step 6.
- Unedited Gaea 3 structural fields (`Annotations`, nested `BuildDefinition`,
  `State.Viewport`, `BuildProfiles`, `Groups`, `GraphTabs`, `Regions`, `Macros`,
  `Directives`, `Modifiers`, port `DisplayName`) are preserved verbatim from
  `source_terrain`.
- Unknown non-structural property keys pass through verbatim into JSON; Gaea 3
  may ignore them, so warn on suspicious keys.

### Failure modes

- `passthrough.missing` / `passthrough.unreadable` — `.passthrough.json` is
  missing, malformed, or uses an older schema (such as `gaea3-passthrough-v1`).
  Stop; preserve the resolved Markdown (move it aside if at the loader's `Temp/`
  output path; see [gaea3-load](../gaea3-load/SKILL.md#steps)), ask the user to
  invoke `/gaea3-load` (client's explicit skill syntax) on the original
  `.terrain` to regenerate a `gaea3-passthrough-v2` sidecar, then pair the
  preserved Markdown with that sidecar (same dir/basename) before retrying
  `/gaea3-save`.
- `WARNING: edge ... not wired` — edge could not bind to an available target
  port (absent or occupied); save succeeds, but Gaea 3 may leave it
  disconnected.
- `WARNING: node n<ID> has no passthrough entry` — node absent from
  `source_terrain`; saver synthesizes `$type` (from a same-short-type sibling in
  `source_terrain`, else `V3.<Type>` heading prefix, else classic `Nodes`
  namespace with a `WARNING:`) and empty `Directives`/`Ports`/`Modifiers`
  (dropping incoming edges and leaving outgoing edges referencing absent
  outputs), which Gaea 3 may reject.
