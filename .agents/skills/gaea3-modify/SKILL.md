---
name: gaea3-modify
description: Edit a Gaea 3 terrain previously loaded by /gaea3-load — add/remove/move/rewire nodes or change node properties. Operates on the Markdown file in Temp/ produced by /gaea3-load; write back to .terrain with /gaea3-save.
argument-hint: <name-or-Temp/path.md>
allowed-tools: [Read, Edit, Glob, Grep, PowerShell]
disable-model-invocation: true
---

# gaea3-modify

## Purpose

Edit `Temp/<name>.md` for a loaded Gaea 3 terrain (only the invoking session
edits it; the only scripts run are the read-only validator in steps 2–3 and,
when verifying newly added nodes in step 5, `Invoke-Gaea3InspectNodes.ps1`).

## When to use

Editing a Gaea 3 terrain loaded by `/gaea3-load` (add/remove/move/rewire nodes
or edit properties, notes, or variables). For read-only sidecar limits, see
[`## Rules`](#rules); does not validate property names (`Save-Gaea3TerrainView`
forwards unknown non-structural keys verbatim, and Gaea 3 may ignore them).

## Inputs

Target name or path: bare name (`Island.3.0`), `.md` filename, or full path.

## Steps

1. Resolve the target from the invocation's arguments in this order. Done when
   one existing `.md` path is in hand.
   1. If the argument is an existing `.md` file path, use it.
   2. Otherwise look for an existing `.md` file at `Temp/<arg>.md` or
      `Temp/<arg>`.
   3. If still missing or ambiguous, list `Temp/*.md` and ask the user which.

2. Run baseline `Invoke-Gaea3Validate.ps1` per
   [wrapper-contract.md](../gaea3-shared/references/wrapper-contract.md#markdown-validator-contract)
   (record `payload.entries` and `payload.entriesTruncated`), then edit per
   [edit-operations.md](references/edit-operations.md). Read
   [node-conventions.md](../gaea3-shared/references/node-conventions.md) before
   adding a node; route edits hitting the read-only sidecar limits in
   [`## Rules`](#rules) to the user and stop. Done when baseline ran and edit is
   applied or routed.

3. Re-run `Invoke-Gaea3Validate.ps1` on the edited file per step 2 (required).
   Done when printed.

4. Gate on post-edit `broken-engine-gaea3-markdown/v1`. Done when `ok`, only
   reported pre-existing entries or exempt port-catalogue entries (routed to
   step 5) remain, or the user directed uncertain entries.

   - `markdown.entries-reported` — diff post-edit `payload.entries` against step
     2 by violation (`nodeId`, `rule`, affected edge/endpoint role/port, and
     before-and-after Mermaid edges so added/changed edges count as new; for
     `input-port-multiple-producers`, compare incoming
     `(source node, source port)` counts):
     - Always require a unique definition for every edited node (even if
       baseline was truncated); if clearing pre-existing `duplicate-node-id`
       would edit another node, ask which definition to retain.
     - Exempt `edge-port-catalogue-missing` and dynamic-port expansion
       `edge-port-invalid` on an existing `.passthrough.json` catalogue from
       fix-and-retry; keep the edge pending for step 5.
     - Fix any `directives-passthrough-mismatch` introduced by altering a
       read-only `directives:` line.
     - Untruncated baseline: fix new violations and re-run step 3; report
       pre-existing entries and ask before editing unrelated nodes, or on
       uncertain origins, `messageTruncated: true` matches, or post-edit
       `entriesTruncated` omissions.
     - Truncated baseline: report entries as uncertain and ask the user.
   - Blocked codes (including `passthrough.unreadable` for older sidecars) —
     resolve before finishing.

5. Check what the validator cannot. Done when passed or the user resolved
   issues.

   - Edited property, `name:`, note scalar (non-`position`/`size`), and variable
     values parse to the exact intended type and value under
     [`Gaea3Common.psm1`](../gaea3-shared/scripts/Gaea3Common.psm1)'s scalar
     parser
     ([edit-operations.md](references/edit-operations.md#edit-a-property)), and
     note `position`/`size` parse as two floats.
   - Route `### Missing port-catalogue message` (new nodes or
     `edge-port-catalogue-missing`) and dynamic-port expansions on existing
     catalogues (`edge-port-invalid`) to the user; keep affected edges pending
     until an updated `.passthrough.json` passes steps 3–4 with those port
     entries cleared (matching port/direction).
   - For newly added nodes, verify the node type per
     [node-conventions.md](../gaea3-shared/references/node-conventions.md).

## Handoff

### Missing port-catalogue message

"Node n<ID> (<Type>) has no `.passthrough.json` port catalogue entry — add the
node in Gaea 3 and reload with `/gaea3-load` before saving." When an edge
touches the node, also name the affected `<source/target>` endpoint and required
`<output/input>` port names. (State whether this session added the node;
save-time behavior lives in [gaea3-save](../gaea3-save/SKILL.md#failure-modes).)

## Rules

- Markdown is the source of truth for topology, properties, positions, names,
  notes, and variables; keep Mermaid and node sections in sync.
- `.passthrough.json` and per-node `directives:` lines are read-only for this
  session: when an edit needs `$type`, `Directives`, `Modifiers`, or `Ports`
  changed, document the limitation and ask the user to edit in Gaea 3 and run
  `/gaea3-load`.
- Wrapper contract:
  [wrapper-contract.md](../gaea3-shared/references/wrapper-contract.md#shared-invocation-rules).
- `no-path-to-output` is skipped when the graph has no output anchor (`Export`
  node or `SaveDefinition`), so dead-end chains in graphs without an output
  anchor go unreported.
