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
it; the only script run is the read-only validator in steps 2–3). The companion
`.passthrough.json` is read-only — if ports or modifiers must change, document
the limitation and ask the user.

## When to use

Editing a Gaea 2 terrain previously loaded by `/gaea2-load` — adding, removing,
moving, or rewiring nodes, or changing node properties.

- Doesn't change ports/modifiers — those are in passthrough JSON.
- Doesn't change `$type` / type FQNs — pinned by passthrough.
- Doesn't validate that a property name is real for the given node type — the
  parser is permissive; if you invent `Foo: 1` on an Erosion2 it'll round-trip
  through but Gaea will likely ignore it.

## Inputs

The skill invocation's arguments hold a target name or path: either a bare name
(`Stylized Mountain`), a `.md` filename, or a full path.

## Steps

1. Resolve the target from the invocation's arguments in this order. Done when
   one existing `.md` path is in hand.
   1. If the argument is an existing `.md` file path, use it.
   2. Otherwise look for an existing `.md` file at `Temp/<arg>.md` or
      `Temp/<arg>`.
   3. If still missing or ambiguous, list `Temp/*.md` and ask the user which.

2. Run a baseline `validate_markdown.py` pass per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#markdown-validator-gating)
   (recording `payload.entries` and `payload.entriesTruncated`), then edit via
   `### Edit operations` below. Read
   `../gaea2-shared/references/node-conventions.md` before adding a node. Route
   node type changes to the user and stop (`.passthrough.json` pins `$type`).
   Done when the baseline pass ran and the edit is applied or routed.

3. Re-run `validate_markdown.py` on the edited file using step 2's contract
   (required). Done when the post-edit envelope is printed.

4. Gate on the post-edit inner `broken-engine-gaea2-markdown/v1` envelope. Done
   when `code` is `ok`, only reported pre-existing entries remain, or the user
   has directed how to handle uncertain entries.

   - `markdown.entries-reported` — compare post-edit `payload.entries` against
     step 2's baseline (`CHECKS` and `MINIMUM_NODE_ID` in
     `../gaea2-shared/scripts/validate_markdown.py`), matching by underlying
     violation (e.g. same `nodeId`, `rule`, and target port); for
     `input-port-multiple-producers`, compare the Markdown's incoming edges for
     that input by `(source node, source port)` preserving duplicate counts and
     treat any added or changed edge as a new violation:
     - Baseline not truncated: fix displayed new violations and re-run step 3;
       also resolve `duplicate-node-id` on any edited node before finishing so
       a duplicate heading cannot shadow the edit. Report remaining pre-existing
       entries (e.g. unwired required inputs in shipping examples) for user
       direction before editing unrelated nodes. Treat any entry whose origin is
       uncertain, matching entries with `messageTruncated: true`, and omitted
       entries when post-edit `entriesTruncated` is true as uncertain and ask
       the user.
     - Baseline truncated: report entries as uncertain and ask the user rather
       than assuming pre-existing.
   - Blocked codes — resolve before reporting done.

5. Check what the validator cannot. Done when each check passes or the user has
   resolved any invalid value.

   - Property values still parse as their original type ("Edit a property").
   - For new nodes, surface `### New node port-catalogue message` below.
   - For newly-added or edited existing nodes, verify enum values against
     `## Per-type enum constraints` in
     `../gaea2-shared/references/node-conventions.md`; if a requested value is
     invalid, do not leave it — ask the user before finishing.

### Edit operations

#### Edit a property
Find `### n<ID>: <Type>`, edit the `key: value` line beneath it.
- Floats like `Duration: 15.870041` — change the number, keep float syntax (a
  trailing `.0` if integer-valued).
- Ints like `Seed: 40828` — bare integer, no decimal.
- Strings — quote with `"..."` for `:`, `#`, leading/trailing whitespace,
  leading `[`/`{`, or boolean/`null`/numeric values (`parse_scalar` in
  `../gaea2-shared/scripts/save_terrain.py`).
- Booleans — `true` / `false` (lowercase).

#### Move a node
Edit the `position:` line: `position: 27225.0, 26250.0`. Two floats,
comma-separated. The X axis grows right; Y grows down (canvas space). Adjacent
grid spacing in the examples is typically ~150–300 units.

#### Rename a node
Edit the `name: ...` line under the node's heading. If no `name:` line exists
(the loader omits it when name == type), add one.

#### Add a node
1. Pick a free integer ID within the valid range in
   `../gaea2-shared/references/node-conventions.md` (`## Id must be ≥ 100`),
   absent from both Markdown `### n<ID>:` headings and `.passthrough.json`
   `nodes` keys (avoids reusing a removed node's sidecar entry).
2. Append a new node section at the bottom of `## Nodes`:
   ```
   ### n<NEW_ID>: <Type>
   position: <X>, <Y>
   <key>: <value>
   ...
   ```
3. Add `n<NEW_ID>["<Type>"]` to the Mermaid block (between `flowchart TD` and
   the edges).
4. Check required per-type fields in
   `../gaea2-shared/references/node-conventions.md`
   (`` ## Types that require `Version: 2` ``), which step 3's validator also
   checks; handle the new-node port-catalogue message (offering to quote a
   same-type port block from `SAMPLES_DIR_DEFAULT` in
   `../gaea2-shared/scripts/inspect_samples.py`) and enum checks in step 5.

#### Remove a node
1. Delete the entire `### n<ID>: ...` section (heading + its property lines).
2. Delete the `n<ID>["<Type>"]` line from the Mermaid block.
3. Delete every Mermaid edge that mentions `n<ID>` (either side).

#### Rewire (change edges)
Edit edge lines inside the Mermaid block.
- Default port pair (`Out` → `In`): `nA --> nB`.
- Non-default ports: `nA -- "FromPort → ToPort" --> nB`. Use the U+2192 arrow
  `→` (not `->`); the loader emits this exact char.
- To re-target an edge, change either side. To add an edge, append a new line.
  To remove, delete the line.
- A node's input port can be wired to at most one producer (Gaea graph rule). If
  you add an edge into an input port that's already wired, remove the old edge
  first; otherwise the saver keeps only one Record per port and Gaea may reject
  the file.
- Verify every added or changed destination port name against the target node's
  `.passthrough.json` port catalogue (`Type` containing `In`, not `Out`; see
  `../gaea2-save/SKILL.md` `### Failure modes`). If the target node has no
  `.passthrough.json` port catalogue entry, do not mark the edge ready to save
  — surface `### New node port-catalogue message` and ask the user to supply the
  missing port catalogue before saving.

#### Edit Notes
The `## Notes` section uses `### note<ID>` blocks with key/value lines. The
`markdown:` value supports a `|` block for multi-line text — keep the 2-space
indentation on continuation lines.

#### Edit Variables
Plain `key: value` lines under `## Variables`. Replace `(none)` with one or more
lines if adding variables.

## Handoff

### New node port-catalogue message

"I added <Type> as node n<NEW_ID> without a `.passthrough.json` port catalogue
entry — saving emits an empty `Ports` list and drops incoming edges unless you
add one with matching target port names (e.g., from a same-type sibling file)."
(See `../gaea2-save/SKILL.md` `### Failure modes`.)

## Rules

- The Markdown is the source of truth for topology, properties, positions,
  names, notes, and variables. The Mermaid block and per-node sections must stay
  in sync.
- Wrapper path resolution, stderr handling, and no-inline-reconstruction rules
  live in
  [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
- One validator limit is worth knowing: the reaches-output rule is skipped
  entirely when the graph has no output anchor at all — no `Export` node and no
  node carrying `SaveDefinition`. That is common in the shipping examples
  (`Mesa` is one), so a dead-end chain in such a file goes unreported; examples
  that do carry a `SaveDefinition` anchor are checked normally.
