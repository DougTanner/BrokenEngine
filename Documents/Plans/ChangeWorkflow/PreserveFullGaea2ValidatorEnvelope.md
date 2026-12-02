<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T23:20:37.297Z","dependsOn":[]} -->
# Preserve full Gaea2 validator envelope for direct dispatch

## Context

`.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1` (`:16`, `:54-59`,
`:143`) caps child `stdout` at `$script:MaximumOutputCharacters = 8192`
characters and sets `truncated = true` before emitting the
`broken-engine-gaea2-python/v1` JSON envelope.

`.agents/skills/gaea2-shared/scripts/validate_markdown.py` (`:30`, `:372-378`)
tries to stay under that cap by popping `payload.entries` while the serialized
envelope exceeds `MAXIMUM_ENVELOPE_CHARACTERS = 7168`. Because `json.dumps`
escapes non-ASCII characters as six-character `\uXXXX` sequences and
`payload.markdownPath` / `payload.passthroughPath` (`validate_markdown.py:389-390`)
are never truncated, the loop at `:374` stops as soon as `entries` is empty. On
a long Unicode path, even a clean `ok` envelope with both input files present
exceeds 8,192 characters: an in-memory probe with both input files present on a
long Unicode path produced an 8,748-character `ok` envelope that
`Invoke-Gaea2Python.ps1` cut at 8,192 characters inside `payload.markdownPath`
with empty `stderr`.

`.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1` (`:79-108`,
`:180-197`) recovers from this truncation for `/gaea2-save` by retrying
`validate_markdown.py` directly via `Invoke-Gaea2ValidatorFull` without the
8,192-character cap. By contrast,
`.agents/skills/gaea2-shared/references/wrapper-contract.md` (`:106-124`,
`## Markdown validator gating`) and `.agents/skills/gaea2-modify/SKILL.md`
(`:43-54`) dispatch `validate_markdown.py` directly through
`Invoke-Gaea2Python.ps1`. When `stdout` is truncated mid-JSON and `stderr` is
empty, `/gaea2-modify` cannot read even a clean baseline envelope.

## Design

Recommendation: add an opt-in full-stdout switch (for example,
`-UntruncatedStdout`) to
`.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1` so callers
dispatching structured JSON emitters such as `validate_markdown.py` (which
bounds its own `entries` list but cannot truncate path fields without breaking
JSON) receive the complete `stdout` payload without the 8,192-character cap,
while keeping the default cap for all other scripts. Update
`.agents/skills/gaea2-shared/references/wrapper-contract.md`
(`## Python wrapper dispatch` and `## Markdown validator gating`) so direct
`validate_markdown.py` dispatch passes the switch, and simplify
`.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1` to pass the same
switch and remove its redundant `Invoke-Gaea2ValidatorFull` retry helper
(`:79-108`, `:180-197`).

Rationale: handling untruncated stdout once in `Invoke-Gaea2Python.ps1` gives
`/gaea2-modify` and `/gaea2-save` the same lossless validator transport without
duplicating `ProcessStartInfo` plumbing, avoids a second validator execution on
long paths, and preserves the existing `broken-engine-gaea2-python/v1`,
`broken-engine-gaea2-save/v2`, and `broken-engine-gaea2-markdown/v1` JSON
envelope schemas.

## Critical files

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1` (`param`
  `:7-11`, `Get-Gaea2CappedText` `:54-59`, child capture `:140-144`)
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1`
  (`Invoke-Gaea2PythonScript` `:67-77`, `Invoke-Gaea2ValidatorFull` `:79-108`,
  validator dispatch and retry `:151`, `:180-197`)
- `.agents/skills/gaea2-shared/references/wrapper-contract.md`
  (`## Python wrapper dispatch` `:3-25`, `## Markdown validator gating`
  `:106-124`)
- `.agents/skills/gaea2-shared/scripts/validate_markdown.py` (`:25-30`,
  `:372-390`, reference contract)

## In scope

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1`: add the opt-in
  untruncated-stdout switch for child `stdout` capture while preserving the
  default 8,192-character cap when omitted and keeping the
  `broken-engine-gaea2-python/v1` schema unchanged.
- `.agents/skills/gaea2-shared/references/wrapper-contract.md`: document the
  switch under `## Python wrapper dispatch` and include it in the direct
  `validate_markdown.py` command under `## Markdown validator gating`.
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1`: pass the switch
  when dispatching `validate_markdown.py` and remove the now-redundant
  `Invoke-Gaea2ValidatorFull` retry path (`:79-108`, `:180-197`).

## Out of scope

- `.agents/skills/gaea2-shared/scripts/validate_markdown.py` validation rules,
  sidecar path derivation, or `broken-engine-gaea2-markdown/v1` schema
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1`,
  `load_terrain.py`, `save_terrain.py`, and `decode_gaea_err.py`
- Envelope schema version bumps (`broken-engine-gaea2-python/v1`,
  `broken-engine-gaea2-save/v2`) and unrelated `gaea2-*/SKILL.md` workflow prose

## Acceptance criteria

- Dispatching `validate_markdown.py` via `Invoke-Gaea2Python.ps1` with the
  documented `wrapper-contract.md` `## Markdown validator gating` command on a
  long Unicode path whose `ok` envelope exceeds 8,192 characters returns exit
  `0`, `truncated: false`, and a complete, valid
  `broken-engine-gaea2-markdown/v1` JSON object in `stdout` (including the full
  `payload.markdownPath` and `payload.passthroughPath`).
- Dispatching `Invoke-Gaea2Python.ps1` without the new switch on a script whose
  stdout exceeds 8,192 characters continues to truncate `stdout` at 8,192
  characters and set `truncated: true`.
- `Invoke-Gaea2Save.ps1` on the same long Unicode path (both clean `ok` and
  missing-input `markdown.missing`) returns the full `validation` envelope with
  `truncated: false` in a single validator run, with `Invoke-Gaea2ValidatorFull`
  removed.
- `Validate-Skill.ps1` on `gaea2-modify` and `Invoke-StaticChecks.ps1`
  (covering the shared files and `gaea2-modify`) pass with zero errors.

## Notes

- Change Workflow tier: Tier 3 — serialization/data-layout change (changes what
  the versioned `Invoke-Gaea2Python.ps1` wrapper serializes in `stdout` from a
  capped prefix to the complete payload; `.agents/references/risk-tiers.md`).
- No C++, shader, build, or live `/agent-harness` exposure; verification is
  settled by PowerShell/Python probe commands on long Unicode path fixtures and
  skill/static checks.
