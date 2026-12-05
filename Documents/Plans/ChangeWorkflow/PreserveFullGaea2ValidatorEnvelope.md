<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-01T23:20:37.297Z","dependsOn":[],"tier":3} -->
# Fix Gaea2 wrapper validator truncation and ConstrainedLanguage dispatch

## Context

Two defects share the Gaea2 Python wrapper transport: the 8,192-character
`stdout` cap truncates the validator envelope, and the child `$dispatch` string
in `Invoke-Gaea2PythonScript` drops its arguments under PowerShell
`ConstrainedLanguage` mode. Both fixes edit the same `$dispatch` string, so they
land together.

### Validator envelope truncation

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

`.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1` (`:108-137`,
`:209-226`) recovers from this truncation for `/gaea2-save` by retrying
`validate_markdown.py` directly via `Invoke-Gaea2ValidatorFull` without the
8,192-character cap. By contrast,
`.agents/skills/gaea2-shared/references/wrapper-contract.md` (`:95-122`,
`## Markdown validator gating`, command at `:102`) and
`.agents/skills/gaea2-modify/SKILL.md` (steps 2–3, `:43-52`) dispatch
`validate_markdown.py` directly through `Invoke-Gaea2Python.ps1`. When `stdout`
is truncated mid-JSON and `stderr` is empty, `/gaea2-modify` cannot read even a
clean baseline envelope. The comment at `validate_markdown.py:27-29` states
that `Invoke-Gaea2Python.ps1` cuts a child stream at 8192 characters, which
becomes false for the validator once its dispatch is untruncated.

### ConstrainedLanguage argument drop

`Invoke-Gaea2Save.ps1:86` and
`.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1:81` (`$dispatch` in
each file's `Invoke-Gaea2PythonScript`, `:60-106` and `:55-101`) pass child
arguments through indexed `GAEA2_PY_ARG_<i>` environment variables and read
them in the child `pwsh -Command` string via
`[Environment]::GetEnvironmentVariable('GAEA2_PY_ARG_' + $i)` (and
`[string[]]::new($c)`). Under PowerShell `ConstrainedLanguage` mode, the child
rejects `[Environment]::GetEnvironmentVariable` as a restricted method
invocation and passes empty arguments. On a missing `.md` path,
`Invoke-Gaea2Save.ps1` exits `2` with `input.invalid` instead of
`markdown.missing`.

## Design

1. **Full validator envelope.** Add an opt-in full-stdout switch (for
   example, `-UntruncatedStdout`) to
   `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1` so callers
   dispatching structured JSON emitters such as `validate_markdown.py` (which
   bounds its own `entries` list but cannot truncate path fields without
   breaking JSON) receive the complete `stdout` payload without the
   8,192-character cap, while keeping the default cap for all other scripts.
   Update `.agents/skills/gaea2-shared/references/wrapper-contract.md`
   (`## Python wrapper dispatch` and `## Markdown validator gating`) so direct
   `validate_markdown.py` dispatch passes the switch, and simplify
   `Invoke-Gaea2Save.ps1` to pass the same switch and remove its redundant
   `Invoke-Gaea2ValidatorFull` helper (`:108-137`) and retry path (`:209-226`,
   with the retry-only `$validatorParseFailed` state at `:199`/`:206` and the
   `$retriedValidator` condition at `:240`). Rewrite the
   `validate_markdown.py:27-29` comment so it no longer claims the wrapper cuts
   the validator's stream.
2. **ConstrainedLanguage-safe dispatch.** In both wrappers' `$dispatch`
   (`Invoke-Gaea2Save.ps1:86`, `Invoke-Gaea2Load.ps1:81`), replace
   `[string[]]::new($c)` and `[Environment]::GetEnvironmentVariable(...)` with
   PowerShell provider lookups (such as `$a = @(); for ($i = 0; $i -lt $c;
   $i++) { $a += (Get-Item -LiteralPath "Env:GAEA2_PY_ARG_$i").Value }`),
   preserving exact argument values without creating command-line quoting
   issues.

Rationale: handling untruncated stdout once in `Invoke-Gaea2Python.ps1` gives
`/gaea2-modify` and `/gaea2-save` the same lossless validator transport without
duplicating `ProcessStartInfo` plumbing, avoids a second validator execution on
long paths, and preserves the existing `broken-engine-gaea2-python/v1`,
`broken-engine-gaea2-save/v2`, and `broken-engine-gaea2-markdown/v1` JSON
envelope schemas. Replacing the .NET static method call in the child dispatch
string removes the ConstrainedLanguage failure at its source in both wrappers.

## Critical files

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1` (`param`
  `:7-11`, `Get-Gaea2CappedText` `:54-59`, child capture `:140-144`)
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1`
  (`Invoke-Gaea2PythonScript` `:60-106` with `$dispatch` `:86`,
  `Invoke-Gaea2ValidatorFull` `:108-137`, validator dispatch `:180`, retry
  `:196-226`, truncation flag `:240`)
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1`
  (`Invoke-Gaea2PythonScript` `:55-101`, `$dispatch` `:81`)
- `.agents/skills/gaea2-shared/references/wrapper-contract.md`
  (`## Python wrapper dispatch` `:3-27`, `## Markdown validator gating`
  `:95-122`)
- `.agents/skills/gaea2-shared/scripts/validate_markdown.py` (cap comment
  `:27-29`, `MAXIMUM_ENVELOPE_CHARACTERS` `:30`, `complete` `:367-379`, path
  fields `:389-390`)

## In scope

- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Python.ps1`: add the opt-in
  untruncated-stdout switch for child `stdout` capture while preserving the
  default 8,192-character cap when omitted and keeping the
  `broken-engine-gaea2-python/v1` schema unchanged.
- `.agents/skills/gaea2-shared/references/wrapper-contract.md`: document the
  switch under `## Python wrapper dispatch` and include it in the direct
  `validate_markdown.py` command under `## Markdown validator gating`.
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Save.ps1`: pass the switch
  when dispatching `validate_markdown.py`; remove the now-redundant
  `Invoke-Gaea2ValidatorFull` helper (`:108-137`) and retry path (`:209-226`,
  plus the retry-only state at `:199`, `:206`, and `:240`); make `$dispatch`
  (`:86`) ConstrainedLanguage-safe with `Env:` provider lookups.
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea2Load.ps1`: make `$dispatch`
  (`:81`) ConstrainedLanguage-safe with the same `Env:` provider lookups.
- `.agents/skills/gaea2-shared/scripts/validate_markdown.py`: rewrite the cap
  comment (`:27-29`) to match the untruncated validator dispatch.

## Out of scope

- `.agents/skills/gaea2-shared/scripts/validate_markdown.py` code: validation
  rules, `MAXIMUM_ENVELOPE_CHARACTERS` and the `entries` trimming loop, sidecar
  path derivation (already using `os.path.splitext` at
  `validate_markdown.py:388`), and the `broken-engine-gaea2-markdown/v1` schema
- `Invoke-Gaea2Load.ps1` outside `$dispatch`, `load_terrain.py`,
  `save_terrain.py`, `decode_gaea_err.py`, and `inspect_samples.py`
- Envelope schema version bumps (`broken-engine-gaea2-python/v1`,
  `broken-engine-gaea2-load/v2`, `broken-engine-gaea2-save/v2`) and
  `gaea2-*/SKILL.md` workflow prose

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
- Running `Invoke-Gaea2Save.ps1` on a missing `.md` path (and probing the child
  `$dispatch` snippet under `ConstrainedLanguage` mode) passes all arguments
  intact and returns exit `2` with `code: "markdown.missing"` (not
  `input.invalid`). `Invoke-Gaea2Load.ps1` uses the same
  ConstrainedLanguage-safe dispatch and passes arguments intact.
- `Validate-Skill.ps1` on `gaea2-modify` and `Invoke-StaticChecks.ps1`
  (covering the shared files and `gaea2-modify`) pass with zero errors.

## Notes

- Change Workflow tier: Tier 3 — serialization/data-layout change (changes what
  the versioned `Invoke-Gaea2Python.ps1` wrapper serializes in `stdout` from a
  capped prefix to the complete payload; `.agents/references/risk-tiers.md`).
- No C++, shader, build, or live `/agent-harness` exposure; verification is
  settled by PowerShell/Python probe commands on long Unicode path fixtures,
  PowerShell ConstrainedLanguage dispatch probes, and skill/static checks.
