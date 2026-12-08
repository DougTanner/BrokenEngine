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
  round-trip

## Inputs

The skill invocation's arguments hold the user-supplied `.terrain` path.

## Steps

1. Resolve one `.terrain` path from invocation arguments (ask the user only if
   missing or not ending in `.terrain`). Paths follow
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
   Done when one `.terrain` path is in hand.

2. Run the load wrapper from repo root (without `-AllowOverwrite`). Done when
   the call returns.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1 -InputPath '<input.terrain>'
   ```

   Quote `-InputPath` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).

3. Handle `broken-engine-gaea2-load/v2` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#load-wrapper-contract):
   `ok` → step 4; `input.needs-user` → ask per step 1 and re-run;
   `output.exists` → preserve the existing `Temp/` pair or confirm replacement
   with the user before re-running with `-AllowOverwrite`. Done when `code` is
   handled.

4. Handle `versionDrift` per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#load-wrapper-contract);
   on `changed`, suggest checking
   `../gaea2-shared/references/node-conventions.md`
   `## Per-type enum constraints`. Done when handled.

5. Report what was loaded. Read the resulting `.md` file's frontmatter and
   Mermaid block, then show a brief summary: node count, edge count, build
   resolution (or unavailable if frontmatter omits it), inline Mermaid topology,
   any version-drift note from step 4, and any loader warning from `stderr`. The
   file has five editable sections — Frontmatter, `## Topology`, `## Nodes`,
   `## Notes`, and `## Variables` (exact syntax is owned by
   `../gaea2-shared/scripts/load_terrain.py`). Done when that summary has been
   reported to the user.

6. Route next steps (client's explicit skill syntax): `gaea2-modify` to edit,
   `gaea2-save` to write back, `gaea2-diagnose` if Gaea 2 fails to open the
   result. Done when stated.

## Rules

- Gaea's accepted enum values, required fields, and port catalogues can shift
  between releases, so the wrapper's `versionDrift` object exists to catch that
  before it bites.
- Follow
  [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction)
  (no inline reconstruction).
- Treat `.passthrough.json` as opaque; hand-editing risks corrupting round-trip.
  For changes requiring `.passthrough.json` edits (modifiers, `$type`, or ports
  outside what [`gaea2-modify` step 5](../gaea2-modify/SKILL.md#steps) routes to
  the user), have the user edit the source `.terrain` and invoke `gaea2-load`
  using their client's explicit skill syntax.
