---
name: gaea3-load
description: Load a Gaea 3 .terrain file into an editable Markdown view (Mermaid topology + per-node properties) under Temp/.
argument-hint: <path-to-.terrain>
allowed-tools: [Read, PowerShell]
disable-model-invocation: true
---

# gaea3-load

## Purpose

Convert a Gaea 3 `.terrain` JSON into:
- `Temp/<basename>.md` — editable Markdown (frontmatter + Mermaid topology +
  per-node properties)
- `Temp/<basename>.passthrough.json` — sidecar with structural state needed for
  round-trip

## Inputs

The skill invocation's arguments hold the user-supplied `.terrain` path.

## Steps

1. Resolve one `.terrain` path from invocation arguments (ask the user only if
   missing or not ending in `.terrain`). Relative paths resolve from the
   repository root; outputs write to `Temp/`. Done when one `.terrain` path is
   in hand.

2. Run the load script (without `-AllowOverwrite`), single-quoting `-InputPath`
   so `$` stays literal (double ASCII `'` as `''` or Unicode quotes, or pass
   via `$env:`). Done when the call returns.

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea3-shared/scripts/Invoke-Gaea3Load.ps1 -InputPath '<input.terrain>'
   ```

3. Handle the `broken-engine-gaea3-load/v2` JSON envelope on stdout (exit `0`
   `pass`, `1` `error`, `2` `blocked`; fields `schemaVersion`, `status`,
   `code`, `message`, `inputPath`, `markdownPath`, `passthroughPath`,
   `versionDrift`, `warnings`) by `code`:
   - `ok` → continue to step 4.
   - `input.needs-user` → ask per step 1 and re-run.
   - `output.exists` → preserve the existing `Temp/` pair or confirm
     replacement with the user before re-running with `-AllowOverwrite`.
   - `input.not-found`, `load.failed`, `internal.error` → stop and report
     `message`.

   Done when `code` is handled.

4. Handle `versionDrift` (`{ state; notice }`):
   - `unchanged` or `baseline-cached` → continue silently.
   - `changed` → surface `notice`, suggest checking
     `../gaea3-shared/references/node-conventions.md`, and continue.
   - `undetected` → surface `notice` as a soft warning and continue.

   Done when handled.

5. Report what was loaded. Read the resulting `.md` file's frontmatter and
   Mermaid block, then show a brief summary: node count, edge count, build
   resolution (or unavailable if frontmatter omits it), inline Mermaid
   topology, any version-drift note from step 4, and any entries in `warnings`.
   The file has five editable sections — Frontmatter, `## Topology`,
   `## Nodes`, `## Notes`, and `## Variables` (exact syntax is owned by
   `../gaea3-shared/scripts/Gaea3Common.psm1`). Done when that summary has been
   reported to the user.

6. Route next steps: direct the user to `/gaea3-modify` to edit the Markdown
   view, `/gaea3-save` to write changes back to `.terrain`, and
   `/gaea3-diagnose` to troubleshoot Gaea 3 load failures (invoke via their
   client's explicit skill syntax). Done when stated.

## Rules

- Gaea 3's accepted enum values, required fields, and node catalogue can shift
  between releases, so `versionDrift` exists to catch drift before it bites.
- Treat `.passthrough.json` as opaque; hand-editing risks corrupting
  round-trip. For changes requiring `.passthrough.json` edits (modifiers,
  `$type`, directives, or ports), have the user edit the source `.terrain` in
  Gaea 3 and invoke `gaea3-load` using their client's explicit skill syntax.
- Never execute `Gaea.exe` or `Gaea.Swarm.exe`; `Invoke-Gaea3Load.ps1` reads
  version and node metadata passively.
