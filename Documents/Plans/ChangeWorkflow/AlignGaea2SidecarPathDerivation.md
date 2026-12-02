<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T22:54:29.638Z","dependsOn":[]} -->
# Align Gaea2 validator sidecar path derivation with saver

## Context

`.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1` (`:152`) gates
`.agents/skills/gaea2-shared/scripts/save_terrain.py` by running
`.agents/skills/gaea2-shared/scripts/validate_markdown.py` on the same resolved
Markdown path before saving. Both Python scripts derive the sibling
`.passthrough.json` sidecar path independently, using different stem rules:

- `validate_markdown.py:386-388` checks `markdown_path.lower().endswith(".md")`
  and slices `markdown_path[:-3] + ".passthrough.json"`.
- `save_terrain.py:548-549` calls `base, _ = os.path.splitext(md_path)` and
  uses `base + ".passthrough.json"`.
- `load_terrain.py:341-343` and `Invoke-Gaea2Load.ps1:134-143` also follow
  Python's `os.path.splitext` stem rule, where leading dots belong to the stem
  rather than the extension.

On CPython 3.12 for Windows, `os.path.splitext('C:\\worktree\\Temp\\.md')`
returns `('C:\\worktree\\Temp\\.md', '')`. For a dotfile literally named `.md`
(for example, `Temp/.md`):

- `validate_markdown.py:388` resolves `<dir>/.passthrough.json`.
- `save_terrain.py:548-549` resolves `<dir>/.md.passthrough.json`.

As a result, the gated save either blocks a valid `(.md, .md.passthrough.json)`
pair with `passthrough.missing` or passes validation against an unrelated
`<dir>/.passthrough.json` and then writes a `.terrain` from an unchecked
`<dir>/.md.passthrough.json`.

## Design

Recommendation: update `validate_markdown.py:388` to derive `passthrough_path`
with `os.path.splitext(markdown_path)[0] + ".passthrough.json"` so it matches
`save_terrain.py:548-549`, `load_terrain.py:341-343`, and
`Invoke-Gaea2Load.ps1:134-143`.

Rationale: `os.path.splitext` is already the shared convention across the saver
and loader scripts. For ordinary `.md` filenames (including multi-dot names
such as `foo.bar.md` and hidden files such as `.hidden.md`), `splitext()[0]`
produces the same stem as `[:-3]`; for a bare dotfile named `.md`, both
`validate_markdown.py` and `save_terrain.py` resolve
`<dir>/.md.passthrough.json`, closing the validation/save split with a
single-line change.

## Critical files

- `.agents/skills/gaea2-shared/scripts/validate_markdown.py` (`main`, `:385-395`)
- `.agents/skills/gaea2-shared/scripts/save_terrain.py` (`main`, `:547-557`,
  reference contract)

## In scope

- `.agents/skills/gaea2-shared/scripts/validate_markdown.py`: align sidecar
  path derivation at `:388` with `save_terrain.py:548-549` (`os.path.splitext`).

## Out of scope

- `.agents/skills/gaea2-shared/scripts/save_terrain.py`,
  `.agents/skills/gaea2-shared/scripts/load_terrain.py`, and PowerShell
  wrappers (`Invoke-Gaea2Save.ps1`, `Invoke-Gaea2Load.ps1`)
- Validation rule semantics, JSON envelope schema
  (`broken-engine-gaea2-markdown/v1`), or `gaea2-*/SKILL.md` workflow prose

## Acceptance criteria

- Running `validate_markdown.py` on a dotfile path ending in `/.md` (or `\.md`)
  reports `payload.passthroughPath` equal to `<dir>/.md.passthrough.json`,
  matching the `pt_path` derived by `save_terrain.py:548-549`.
- With `<dir>/.md` and `<dir>/.md.passthrough.json` present (and no
  `<dir>/.passthrough.json`), `validate_markdown.py` does not fail with
  `passthrough.missing` and validates `<dir>/.md.passthrough.json`.
- With `<dir>/.md` and `<dir>/.passthrough.json` present (and no
  `<dir>/.md.passthrough.json`), `validate_markdown.py` exits `2` with
  `code: "passthrough.missing"`.
- Ordinary `.md` paths (e.g., `Temp/Island.md`, `Temp/a.b.md`) continue to
  resolve `<stem>.passthrough.json` unchanged.

## Notes

- Change Workflow tier: Tier 2 — scoped behavior (changes runtime tool script
  behavior inside one skill-script subsystem with no determinism/CRC, wire,
  serialization, save/replay, threading, trust-boundary, build/bootstrap, or
  cross-subsystem integration exposure).
- No C++, shader, build, or live `/agent-harness` exposure; verification is
  settled by Python 3.12 probe commands against `validate_markdown.py` and
  `save_terrain.py`.
