---
name: gaea2-load
description: Load a Gaea 2 .terrain file into an editable Markdown view (Mermaid topology + per-node properties) under Temp/. Pairs with /gaea2-modify and /gaea2-save for round-trip editing.
argument-hint: <path-to-.terrain>
allowed-tools: [Read, PowerShell]
disable-model-invocation: true
---

# gaea2-load

## Purpose

Convert a Gaea 2 `.terrain` JSON into:
- `Temp/<basename>.md` — editable Markdown (frontmatter + Mermaid topology +
  per-node properties)
- `Temp/<basename>.passthrough.json` — sidecar with structural state needed for
  round-trip (do not hand-edit)

## Inputs

The skill invocation's arguments hold the user-supplied `.terrain` path.

## Steps

1. Resolve the input path. Done when one input path ending in `.terrain` is in
   hand.

   - Read the `.terrain` path from the skill invocation's arguments; ask the
     user only when it is missing or does not end in `.terrain`.
   - Bare names and relative paths follow
     [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).

2. Check for an existing `Temp/` pair (`md_path` and `pt_path` derived from
   `base` in `../gaea2-shared/scripts/load_terrain.py`), then run the load
   wrapper from the session worktree root. Because both outputs are overwritten
   on load or reload, check whether either already exists; preserve both
   together or confirm replacement with the user so unsaved Markdown edits are
   never paired with another terrain's sidecar. Done when the load call has
   returned.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1 -InputPath '<input.terrain>'
   ```

   Pass `-InputPath` as a single-quoted literal matching the overwrite check so
   filenames containing `$` are never expanded.

3. Act on the `broken-engine-gaea2-load/v2` envelope per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#load-wrapper-contract).
   On `ok`, continue to step 4; on `input.needs-user`, ask the user per step 1
   and re-run. Done when the envelope's `code` has been acted on.

4. Handle `versionDrift` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#load-wrapper-contract);
   on `changed`, also suggest checking
   `../gaea2-shared/references/node-conventions.md`
   `## Per-type enum constraints` for drift. Done when its `state` has been
   handled.

5. Report what was loaded. Read the resulting `.md` file's frontmatter and
   Mermaid block, then show a brief summary: node count, edge count, build
   resolution (or unavailable if frontmatter omits it), inline Mermaid topology,
   any version-drift note from step 4, and any loader warning from `stderr`. The
   file has five editable sections — Frontmatter, `## Topology`, `## Nodes`,
   `## Notes`, and `## Variables` (exact syntax is owned by
   `../gaea2-shared/scripts/load_terrain.py`). Done when that summary has been
   reported to the user.

6. Point the user at the next skill. The user can now use `/gaea2-modify` to
   edit, then `/gaea2-save` to write back; if something fails when they open the
   result in Gaea 2, point them at `/gaea2-diagnose`. Done when that routing has
   been stated.

## Rules

- Gaea's accepted enum values, required fields, and port catalogues can shift
  between releases, so the wrapper's `versionDrift` object exists to catch that
  before it bites.
- Never reconstruct the wrapper's operations inline; follow
  [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
- Treat `.passthrough.json` as opaque (it holds graph/metadata state the
  Markdown view drops); hand-editing it risks corrupting round-trip. For
  structural changes, have the user edit the source `.terrain` and reload by
  invoking `gaea2-load` (via their client's explicit skill syntax), applying
  step 2's overwrite check before replacing an existing `Temp/<basename>.md` /
  `.passthrough.json` pair.
