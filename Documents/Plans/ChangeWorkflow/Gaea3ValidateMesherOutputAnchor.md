<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T02:46:26.102Z","dependsOn":[],"tier":2} -->
# Recognize Mesher as a Gaea 3 Validator Output Anchor

## Context

Validating `Engine/Data/Islands/IslandGaea3.terrain` through
`.agents/skills/gaea3-shared/scripts/Invoke-Gaea3Validate.ps1` reports two
false-positive `no-path-to-output` entries on nodes that do bake and export:

- `n309` (`Mesher`, `"Name": "Mesh"`, `"Format": "GLTF"`,
  `Engine/Data/Islands/IslandGaea3.terrain:1684-1738`)
- `n450` (`Meshify`, `"Name": "Meshify"`, feeding `309:In`,
  `Engine/Data/Islands/IslandGaea3.terrain:1739-1770`)

Verified root cause in current source:

- `.agents/skills/gaea3-shared/scripts/Gaea3Common.psm1:1440-1485`
  (`Test-Gaea3MarkdownView`, rule `# 7. no-path-to-output`) collects output
  anchors at `:1444` with
  `$sec.Type -ceq 'Export' -or $sec.RawProperties.Contains('SaveDefinition')`.
  It omits `Mesher`, and its diagnostic message at `:1482` mentions only
  `Export` or `SaveDefinition`.
- In Gaea 3 (`QuadSpinner.Gaea.Nodes.Mesher, Gaea.Nodes`), `Mesher` exports
  meshes directly through its own `Format` (`GLTF`, `OBJ`, `FBX`) without a
  `SaveDefinition` block (`SaveDefinition.Format` uses heightfield/image
  `FileFormats`, which does not include `GLTF`). Adding a synthetic
  `SaveDefinition` to a `Mesher` node would be invalid.
- `.agents/skills/gaea3-modify/SKILL.md:111-112` states the same incomplete
  anchor rule (`Export` node or `SaveDefinition`).
- Parity note: `.agents/skills/gaea2-shared/scripts/validate_markdown.py:307`
  (`check_reaches_output`) has the identical check, but `.agents/skills/gaea2-*`
  is scheduled for removal in
  `Documents/Plans/Engine/RemoveGaea2AndSwitchMesherAdaptiveTris.md`, so that
  retiring Python script does not need updating here.

## Design

Author's recommendation (the claiming session's plan review may refine this):

1. In `.agents/skills/gaea3-shared/scripts/Gaea3Common.psm1`
   (`Test-Gaea3MarkdownView`, rule `no-path-to-output`, lines `1440-1485`):
   - Treat `$sec.Type -ceq 'Mesher'` as an output anchor alongside
     `$sec.Type -ceq 'Export'` and
     `$sec.RawProperties.Contains('SaveDefinition')`.
   - Update the `no-path-to-output` entry message at `:1482` to name `Export`,
     `Mesher`, or `SaveDefinition` so diagnostic wording matches the predicate.
2. In `.agents/skills/gaea3-modify/SKILL.md:111-112`:
   - Update the `no-path-to-output` rule bullet to list `Export`, `Mesher`, or
     `SaveDefinition` as output anchors.

## Critical files

- `.agents/skills/gaea3-shared/scripts/Gaea3Common.psm1`
- `.agents/skills/gaea3-modify/SKILL.md`

## In scope

- Adding `Mesher` as an output anchor and updating the `no-path-to-output`
  message in `Test-Gaea3MarkdownView` inside
  `.agents/skills/gaea3-shared/scripts/Gaea3Common.psm1:1440-1485`.
- Updating the `no-path-to-output` output-anchor description in
  `.agents/skills/gaea3-modify/SKILL.md:111-112`.

## Out of scope

- Editing `.agents/skills/gaea2-shared/scripts/validate_markdown.py` or any
  other `.agents/skills/gaea2-*` file (tracked for deletion under
  `Documents/Plans/Engine/RemoveGaea2AndSwitchMesherAdaptiveTris.md`).
- Modifying any `.terrain` asset under `Engine/Data/Islands/` or any C++ /
  DataPacker / shader file.
- Adding unrequested anchor types (such as `Unity` or `Unreal`) or changing
  other validation rules in `Test-Gaea3MarkdownView`.

## Acceptance criteria

- Running `Invoke-Gaea3Load.ps1` then `Invoke-Gaea3Validate.ps1` on the tracked
  Gaea 3 island archetype (`Engine/Data/Islands/IslandGaea3.terrain`, or
  `Engine/Data/Islands/Island.terrain` if the Gaea 3 archetype cutover has
  already landed) exits `0` with `status: pass`, `code: ok`, `entryCount: 0`,
  and zero `no-path-to-output` entries for `n309` (`Mesher`) or `n450`
  (`Meshify`).
- In a temporary loaded Markdown graph containing a `Mesher` anchor (and no
  other anchor, or alongside `Export` anchors), an un-`Marked` node with no
  downstream path to any `Export`, `Mesher`, or `SaveDefinition` anchor still
  triggers `no-path-to-output`, and the entry message names `Export`, `Mesher`,
  or `SaveDefinition`.
- `.agents/skills/gaea3-modify/SKILL.md` lists `Export`, `Mesher`, and
  `SaveDefinition` as `no-path-to-output` anchors.
- Changed skill files pass `/external-skill-creator` validation and
  `Invoke-StaticChecks.ps1`.

## Notes

- **Risk tier**: Tier 2 — scoped tool behavior change in one subsystem
  (`.agents/skills/gaea3-shared/scripts/Gaea3Common.psm1`) plus matching skill
  documentation update (`.agents/skills/gaea3-modify/SKILL.md`), with no
  determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, affinity,
  threading, allocation, shader, C++ build, or live engine harness exposure
  (`.agents/references/risk-tiers.md`).
- **Sparse checkout**: Session worktrees skip `Engine/Data/Islands/` by
  default; if reading `Engine/Data/Islands/IslandGaea3.terrain` (or
  `Island.terrain`) to run the acceptance check, materialize it or run
  `git sparse-checkout disable` first without modifying tracked island assets.
