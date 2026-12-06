---
name: gaea2-modify
description: Edit a Gaea 2 terrain previously loaded by /gaea2-load — add/remove/move/rewire nodes or change node properties. Operates on the Markdown file in Temp/ produced by /gaea2-load; the user writes the result back to a .terrain with /gaea2-save.
argument-hint: <name-or-Temp/path.md>
allowed-tools: [Read, Edit, Write, Glob, Grep, PowerShell]
disable-model-invocation: true
---

# gaea2-modify

## Purpose

Edit `Temp/<name>.md` for a loaded Gaea terrain (only the invoking session edits
it; the only script run is the read-only validator in steps 2–3).

## When to use

Editing a Gaea 2 terrain loaded by `/gaea2-load` (add/remove/move/rewire nodes
or edit properties). Does not change ports, modifiers, or `$type` (pinned in
`.passthrough.json`) or validate property names (`save_terrain.py` forwards
unknown keys verbatim, and Gaea may ignore them).

## Inputs

Target name or path: bare name (`Stylized Mountain`), `.md` filename, or full
path.

## Steps

1. Resolve the target from the invocation's arguments in this order. Done when
   one existing `.md` path is in hand.
   1. If the argument is an existing `.md` file path, use it.
   2. Otherwise look for an existing `.md` file at `Temp/<arg>.md` or
      `Temp/<arg>`.
   3. If still missing or ambiguous, list `Temp/*.md` and ask the user which.

2. Run baseline `validate_markdown.py` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#markdown-validator-gating)
   (record `payload.entries` and `payload.entriesTruncated`), then edit via
   `### Edit operations`. Read
   `../gaea2-shared/references/node-conventions.md` before adding a node; route
   node type changes to the user and stop (`.passthrough.json` pins `$type`).
   Done when baseline ran and edit is applied or routed.

3. Re-run `validate_markdown.py` on the edited file per step 2 (required). Done
   when printed.

4. Gate on post-edit `broken-engine-gaea2-markdown/v1`. Done when `ok`, only
   reported pre-existing entries or exempt port-catalogue entries (routed to
   step 5) remain, or user directed uncertain entries.

   - `markdown.entries-reported` — diff post-edit `payload.entries` against step
     2 (`CHECKS`/`MINIMUM_NODE_ID` in
     `../gaea2-shared/scripts/validate_markdown.py`) by violation (`nodeId`,
     `rule`, affected edge/endpoint role/port, and before-and-after Mermaid
     edges so added/changed edges count as new; for
     `input-port-multiple-producers`, compare incoming `(source node, source
     port)` counts):
     - Always require a unique definition for every edited node (even if
       baseline was truncated); if clearing pre-existing `duplicate-node-id`
       would edit another node, ask which definition to retain.
     - Exempt `edge-port-catalogue-missing` and dynamic-port expansion
       `edge-port-invalid` on an existing `.passthrough.json` catalogue from
       fix-and-retry; keep the edge pending for step 5.
     - Untruncated baseline: fix new violations and re-run step 3; report
       pre-existing entries and ask before editing unrelated nodes, or on
       uncertain origins, `messageTruncated: true` matches, or post-edit
       `entriesTruncated` omissions.
     - Truncated baseline: report entries as uncertain and ask the user.
   - Blocked codes — resolve before finishing.

5. Check what the validator cannot. Done when passed or user resolved issues.

   - Edited property, `name:`, note scalar (non-`position`/`size`), and variable
     values parse to the exact intended type and value under `parse_scalar`
     (`#### Edit a property`; quoted `"nan"`/`"inf"`/`"-inf"` decode to floats),
     and note `position`/`size` parse as two floats under `parse_notes`.
   - Route `### Missing port-catalogue message` (new nodes or
     `edge-port-catalogue-missing`) and dynamic-port expansions on existing
     catalogues (`edge-port-invalid`) to the user; keep affected edges pending
     until updated `.passthrough.json` passes steps 3–4 with those port entries
     cleared (matching port/direction).
   - On added or edited nodes, check enum values against
     [node-conventions.md](../gaea2-shared/references/node-conventions.md#per-type-enum-constraints)
     (documented omissions are valid) and `Mixer.Layer1` (step 3 checks only
     `Version: 2` and `PortCount`); ask if an enum is invalid or `Mixer.Layer1`
     is missing.

### Edit operations

#### Edit a property
Find `### n<ID>: <Type>`, edit the `key: value` line beneath it.
- Floats like `Duration: 15.870041` — keep float syntax (trailing `.0` if
  integer-valued).
- Ints like `Seed: 40828` — bare integer, no decimal.
- Strings — when quoting, use JSON-escaped `"..."` (escape `\` as `\\`, `"` as
  `\"`, and control characters like `\n`). Quote for `:`, `#`, `"`, newlines,
  empty string, leading/trailing whitespace, leading `[`/`{`, or
  boolean/`null`/numeric literals (`fmt_scalar` in
  `../gaea2-shared/scripts/load_terrain.py`, `parse_scalar` in
  `../gaea2-shared/scripts/save_terrain.py`). Quoted `"nan"`, `"inf"`, or
  `"-inf"` decodes to `float`, so write those exact literal strings unquoted.
- Booleans — `true` / `false` (lowercase).

#### Move a node
Edit the `position:` line: `position: 27225.0, 26250.0`. Two floats,
comma-separated. The X axis grows right; Y grows down (canvas space). Adjacent
grid spacing in the examples is typically ~150–300 units.

#### Rename a node
Edit or add `name: ...` under the node's heading (loader omits it when name ==
type); encode the value per `#### Edit a property`.

#### Add a node
1. Pick a free integer ID per `../gaea2-shared/references/node-conventions.md`
   (`## Id must be ≥ 100`), absent from Markdown `### n<ID>:` headings and
   `.passthrough.json` `nodes` keys.
2. Append a new node section at the bottom of `## Nodes`:
   ```
   ### n<NEW_ID>: <Type>
   position: <X>, <Y>
   <key>: <value>
   ...
   ```
3. Add `n<NEW_ID>["<Type>"]` to the Mermaid block (between `flowchart TD` and
   the edges).
4. Per `node-conventions.md`, step 3 checks `Version: 2` and `PortCount`;
   verify `Mixer.Layer1`, enums, and the port-catalogue handoff (offer a
   same-type port block from `SAMPLES_DIR_DEFAULT` in
   `../gaea2-shared/scripts/inspect_samples.py`) in step 5.

#### Remove a node
1. Delete the entire `### n<ID>: ...` section (heading + its property lines).
2. Delete the `n<ID>["<Type>"]` line from the Mermaid block.
3. Delete every Mermaid edge that mentions `n<ID>` (either side).

#### Rewire (change edges)
Edit edges in the Mermaid block: default (`Out` → `In`) is `nA --> nB`;
non-default is `nA -- "FromPort → ToPort" --> nB` (U+2192 `→`, not `->`).
- Input ports allow at most one producer; remove an existing edge before
  rewiring an occupied input.
- Step 3's validator (`check_edge_endpoints` / `check_edge_ports`) checks both
  endpoint ports against `.passthrough.json` and flags missing catalogues
  (handled in step 5).

#### Edit Notes
`## Notes` uses `### note<ID>` key/value blocks (`markdown:` supports a `|`
multiline block with 2-space continuation indent; `position:` and `size:` are
two comma-separated floats per `parse_notes` in
`../gaea2-shared/scripts/save_terrain.py`). Encode other single-line values per
`#### Edit a property`, and JSON-quote a literal `|` as `"|"` (`parse_notes`
treats bare `|` as a block header).

#### Edit Variables
`key: value` lines under `## Variables` (replace `(none)` when adding); encode
values per `#### Edit a property`.

## Handoff

### Missing port-catalogue message

"Node n<ID> (<Type>) has no `.passthrough.json` port catalogue entry — add one
(e.g., from a same-type sibling file) before saving." When an edge touches the
node, also name the affected `<source/target>` endpoint and required
`<output/input>` port names. (State whether this session added the node;
save-time behavior lives in
[gaea2-save](../gaea2-save/SKILL.md#failure-modes).)

## Rules

- Markdown is the source of truth for topology, properties, positions, names,
  notes, and variables; keep Mermaid and node sections in sync.
- `.passthrough.json` is read-only for this session: when an edit needs it
  changed, document the limitation and ask the user.
- Wrapper contract:
  [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
- One validator limit is worth knowing: the reaches-output rule is skipped
  entirely when the graph has no output anchor at all — no `Export` node and no
  node carrying `SaveDefinition`. That is common in the shipping examples
  (`Mesa` is one), so a dead-end chain in such a file goes unreported; examples
  that do carry a `SaveDefinition` anchor are checked normally.
