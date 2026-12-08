# Gaea 3 Markdown Edit Operations

Editing reference for [`/gaea3-modify`](../SKILL.md#steps) (step 2).

## Edit a property

Find `### n<ID>: <Type>`, then edit, add, or remove `key: value` lines beneath
it (removing a non-structural key deletes it from the saved node).

- Floats — keep float syntax (trailing `.0` if integer-valued).
- Ints — bare integer, no decimal, no underscore digit separators.
- Strings — follow `Format-Gaea3StringScalar` and `ConvertFrom-Gaea3Scalar` in
  [`Gaea3Common.psm1`](../../gaea3-shared/scripts/Gaea3Common.psm1) for quoting
  and JSON escaping; quoted `"nan"`, `"inf"`, and `"-inf"` remain JSON strings.
- Booleans — `true` / `false` (lowercase); `null` for null; inline JSON arrays
  and objects stay valid JSON.
- Read-only `directives:` — leave untouched per [`## Rules`](../SKILL.md#rules).

## Move a node

Edit the `position:` line: `position: 27225.0, 26250.0` (two comma-separated
floats; X grows right, Y grows down).

## Rename a node

Edit or add `name: ...` under the node's heading (omitting `name:` resets `Name`
to the node's short type on save); encode the value per
[Edit a property](#edit-a-property).

## Add a node

1. Pick a free integer ID at or above `$script:MinimumNodeId` in
   [`Gaea3Common.psm1`](../../gaea3-shared/scripts/Gaea3Common.psm1) (per
   [node-conventions.md](../../gaea3-shared/references/node-conventions.md)),
   absent from Markdown `### n<ID>:` headings and `.passthrough.json`
   `source_terrain.Assets.$values[0].Terrain.Nodes` keys.
2. Append a new node section at the bottom of `## Nodes` (prefix the heading
   type with `V3.` when adding a V3 node that has no same-short-type sibling in
   `source_terrain`):
   ```
   ### n<NEW_ID>: <Type>
   position: <X>, <Y>
   <key>: <value>
   ...
   ```
3. Add `n<NEW_ID>["<Type>"]` to the Mermaid block (between `flowchart TD` and
   the edges).
4. Route the missing port-catalogue handoff in step 5.

## Remove a node

1. Delete the entire `### n<ID>: ...` section (heading + its property lines).
2. Delete the `n<ID>["<Type>"]` line from the Mermaid block.
3. Delete every Mermaid edge that mentions `n<ID>` (either side).

## Rewire (change edges)

Edit edges in the Mermaid block: default (`Out` → `In`) is `nA --> nB`;
non-default is `nA -- "FromPort → ToPort" --> nB` (U+2192 `→`, not `->`).

- Input ports allow at most one producer; remove an existing edge before
  rewiring an occupied input.
- Step 3's validator checks both endpoint ports against `.passthrough.json` and
  flags missing catalogues (handled in step 5).

## Edit Notes

`## Notes` uses `### note<ID>` key/value blocks (`markdown:` supports a `|`
multiline block with 2-space continuation indent; `position:` and `size:` are
two comma-separated floats). Encode other single-line values per
[Edit a property](#edit-a-property), and JSON-quote a literal `|` as `"|"`.

## Edit Variables

`key: value` lines under `## Variables` (replace `(none)` when adding); encode
values per [Edit a property](#edit-a-property).
