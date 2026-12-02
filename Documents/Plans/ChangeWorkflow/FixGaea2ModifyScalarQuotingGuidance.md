<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T00:45:11.553Z","dependsOn":[]} -->
# Fix Gaea2 modify scalar quoting and value verification guidance

## Context

`.agents/skills/gaea2-shared/scripts/save_terrain.py` decodes Markdown scalar
values through `parse_scalar` (`:22-55`) across four sections:

- `parse_node_sections` (`:138-141`) parses both `name:` (`:139`, written to
  `node["Name"]` at `:337`) and node property lines (`:141`) with
  `parse_scalar`.
- `parse_notes` (`:188`) parses every note key other than `position`, `size`,
  and `|` multi-line blocks with `parse_scalar`.
- `parse_variables` (`:208`) parses every variable `key: value` line with
  `parse_scalar`.

When a scalar begins and ends with `"`, `parse_scalar` (`:25-33`) decodes it
with `json.loads` (`:27`) and falls back to `s[1:-1]` on invalid JSON (`:29`).
Unquoted `true`, `false`, `null`, `[...`, `{...`, and numeric literals without
`_` parse as booleans, `None`, JSON arrays/objects, floats, or integers
(`:34-55`). On the load side,
`.agents/skills/gaea2-shared/scripts/load_terrain.py` `fmt_scalar` (`:59-79`)
emits quoted strings via `json.dumps(v)` (`:77`) whenever a string is empty,
contains `:`, `#`, `\n`, or `"`, has leading or trailing whitespace, matches a
boolean/`null`/`nan`/`inf`/`-inf` or numeric literal, or starts with `[` or
`{`.

`.agents/skills/gaea2-modify/SKILL.md` does not match this contract in three
places (all pre-existing at baseline `41651481`):

1. `#### Edit a property` (`:87-89`) tells agents to `quote with "..."` without
   requiring JSON string escaping (`\` and `"` inside quotes). Quoting a path
   such as `C:\new` as `"C:\new"` causes `parse_scalar` (`save_terrain.py:27`)
   to decode `\n` as a newline; the decoded value is still a `str`, so it
   silently corrupts the requested text.
2. `#### Rename a node` (`:97-99`), `#### Edit Notes` (`:147-150`), and
   `#### Edit Variables` (`:152-154`) do not reference the string-encoding rule
   even though all three go through `parse_scalar`. Writing an unquoted
   `name: true` or `name: 100` emits a JSON boolean or integer into
   `node["Name"]` (`save_terrain.py:139`, `:337`).
3. Step 5 (`:70-73`) checks only that property values still parse as their
   original type, which passes `"C:\new"` despite the corrupted newline and
   omits edited `name:`, note, and variable scalars.

## Design

Recommendation: update `.agents/skills/gaea2-modify/SKILL.md` to align its
scalar-editing instructions and post-edit verification with `parse_scalar`
(`save_terrain.py:22-55`) and `fmt_scalar` (`load_terrain.py:59-79`):

1. In `#### Edit a property` (`:82-90`), specify JSON-escaped double-quoted
   strings (matching `json.dumps`: escape `\` as `\\`, `"` as `\"`, and control
   characters such as `\n`) whenever quoting a string, and include `"` and
   newline characters alongside `:`, `#`, leading/trailing whitespace, leading
   `[`/`{`, and boolean/`null`/numeric literals (citing `fmt_scalar` in
   `../gaea2-shared/scripts/load_terrain.py` and `parse_scalar` in
   `../gaea2-shared/scripts/save_terrain.py`).
2. In `#### Rename a node` (`:97-99`), `#### Edit Notes` (`:147-150`), and
   `#### Edit Variables` (`:152-154`), point scalar values to the same
   scalar/string-encoding rule in `#### Edit a property` so string names,
   single-line note values, and variable values cannot silently turn into
   booleans, numbers, or escaped control characters.
3. In Step 5 (`:70-73`), broaden the scalar check from type-only property
   checking to verifying that edited property, `name:`, note, and variable
   values parse to the exact intended type and value under `parse_scalar`.

Rationale: the Python loader and saver already implement the full JSON-quoted
scalar contract; documenting it once in `#### Edit a property` and referencing
it from `Rename a node`, `Edit Notes`, `Edit Variables`, and Step 5 closes both
the silent text-corruption bug and the unquoted-rename type bug with minimal
prose and no script changes.

## Critical files

- `.agents/skills/gaea2-modify/SKILL.md` (`## Steps` step 5 `:70-78`,
  `#### Edit a property` `:82-90`, `#### Rename a node` `:97-99`,
  `#### Edit Notes` `:147-150`, `#### Edit Variables` `:152-154`)
- `.agents/skills/gaea2-shared/scripts/save_terrain.py` (`parse_scalar`
  `:22-55`, `parse_node_sections` `:138-141`, `parse_notes` `:184-189`,
  `parse_variables` `:206-209`, `node["Name"]` `:337`, reference contract)
- `.agents/skills/gaea2-shared/scripts/load_terrain.py` (`fmt_scalar` `:59-79`,
  reference contract)

## In scope

- `.agents/skills/gaea2-modify/SKILL.md`:
  - `#### Edit a property` (`:82-90`): require JSON string escaping when
    quoting strings and align the quoting triggers with `fmt_scalar` /
    `parse_scalar`.
  - `#### Rename a node` (`:97-99`), `#### Edit Notes` (`:147-150`), and
    `#### Edit Variables` (`:152-154`): reference the `#### Edit a property`
    scalar/string-encoding rule for scalar values.
  - Step 5 (`:70-73`): verify exact parsed type and value (not type alone) for
    edited property, `name:`, note, and variable scalars.

## Out of scope

- `.agents/skills/gaea2-shared/scripts/save_terrain.py`,
  `.agents/skills/gaea2-shared/scripts/load_terrain.py`,
  `.agents/skills/gaea2-shared/scripts/validate_markdown.py`, and PowerShell
  wrappers
- Other `gaea2-*` skills (`gaea2-load`, `gaea2-save`, `gaea2-diagnose`) and
  unrelated sections of `.agents/skills/gaea2-modify/SKILL.md` (such as
  `#### Add a node`, `#### Remove a node`, and `#### Rewire`)

## Acceptance criteria

- `.agents/skills/gaea2-modify/SKILL.md` `#### Edit a property` states JSON
  string escaping rules for quoted strings (`\\`, `\"`, control characters) so
  a Windows path such as `C:\new` is written as `"C:\\new"` and decodes via
  `parse_scalar` to the exact text `C:\new` without turning `\n` into a
  newline.
- `#### Rename a node`, `#### Edit Notes`, and `#### Edit Variables` each
  direct scalar values to the `#### Edit a property` encoding rule so values
  such as `true` or `100` are JSON-quoted when a string is intended.
- Step 5 requires verifying both the parsed type and exact decoded value of
  edited property, `name:`, note, and variable scalars.
- `Validate-Skill.ps1` on `.agents/skills/gaea2-modify/SKILL.md` returns
  `VALID`, and `Invoke-StaticChecks.ps1` passes with zero errors.

## Notes

- Change Workflow tier: Tier 1 — mechanical (documentation-only update to one
  skill's instructions aligning prose with existing `save_terrain.py` and
  `load_terrain.py` behavior; no code, public signature, or invariant
  exposure).
- No C++, shader, script, build, or live `/agent-harness` exposure;
  verification is settled by `Validate-Skill.ps1`, `Invoke-StaticChecks.ps1`,
  and review against `parse_scalar` / `fmt_scalar`.
