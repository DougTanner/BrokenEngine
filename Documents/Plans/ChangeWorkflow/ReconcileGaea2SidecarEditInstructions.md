<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:11:31.193Z","dependsOn":[],"tier":1} -->
# Reconcile Gaea 2 Sidecar Edit Instructions

## Context

The two Gaea 2 skills give the user contradictory instructions when a terrain
edit needs a `.passthrough.json` change:

- `.agents/skills/gaea2-load/SKILL.md` `## Rules` (the bullet starting "Treat
  `.passthrough.json` as opaque") says hand-editing the sidecar risks corrupting
  the round-trip, and for any change requiring a sidecar edit (ports,
  modifiers, `$type`) has the user edit the source `.terrain` and invoke
  `gaea2-load` again.
- `.agents/skills/gaea2-modify/SKILL.md` `## Handoff`
  `### Missing port-catalogue message` tells the user to add the missing port
  catalogue entry to `.passthrough.json` (for example, from a same-type sibling
  file) before saving. Step 5 of the same skill routes that message to the user
  and keeps the affected edges pending until the updated `.passthrough.json`
  passes validation, and `#### Add a node` step 4 offers a same-type port block
  from `inspect_samples.py`'s samples directory for that purpose.

Both instructions already differed at commit `abcddeccd`; a later review
surfaced the contradiction, which that review's change did not create.

Facts that bear on which instruction holds:

- `gaea2-load` regenerates both `Temp/<basename>.md` and
  `Temp/<basename>.passthrough.json` from the `.terrain`
  (`.agents/skills/gaea2-shared/references/wrapper-contract.md`
  `## Load wrapper contract`; it blocks with `output.exists` unless overwrite
  is allowed). Following the load rule after `/gaea2-modify` added a node
  therefore discards the Markdown edits, including the added node, unless the
  user first recreates that node in Gaea.
- `save_terrain.py` builds each node's `Ports` from the sidecar node's `ports`
  list (`.agents/skills/gaea2-shared/scripts/save_terrain.py`, the
  `ports_values` loop) and warns `edge ... not wired` for a node added in
  `/gaea2-modify` without a port catalogue, so a sidecar catalogue entry is the
  only way a Markdown-added node's edges save.

## Design

Author's recommendation (the executing session confirms or overrides it at
Plan review): the `gaea2-modify` handoff is the correct instruction for its
narrow case, and the `gaea2-load` rule is too broad. Rationale: a missing port
catalogue arises from a node added in Markdown, which a reload would erase,
while ports, modifiers, or `$type` of an existing node can be changed in Gaea
and reloaded without losing anything the Markdown alone holds.

Under that recommendation, rewrite the `gaea2-load` `## Rules` bullet so the
reload route covers changing ports, modifiers, or `$type` of nodes that exist
in the source `.terrain`, and states that a missing port catalogue for a node
added by `/gaea2-modify` follows `gaea2-modify`'s
`### Missing port-catalogue message` instead. Link that heading rather than
restating its text. Leave `gaea2-modify` unchanged.

If the executing session instead judges the reload route correct for every
case, rewrite `gaea2-modify`'s `### Missing port-catalogue message`, step 5
routing, and `#### Add a node` step 4 to that route and leave `gaea2-load`
unchanged; it does not change both skills.

## Critical files

- `.agents/skills/gaea2-load/SKILL.md`
- `.agents/skills/gaea2-modify/SKILL.md`

## In scope

- `.agents/skills/gaea2-load/SKILL.md` `## Rules`: the `.passthrough.json`
  opaque/reload bullet (recommended route).
- `.agents/skills/gaea2-modify/SKILL.md` `## Handoff`
  `### Missing port-catalogue message`, step 5's port-catalogue routing bullet,
  `#### Add a node` step 4, and the `## Rules` `.passthrough.json` read-only
  bullet (only on the alternative route).

## Out of scope

- `.agents/skills/gaea2-save/SKILL.md`, `.agents/skills/gaea2-diagnose/`, and
  `.agents/skills/gaea2-shared/` references and scripts.
- Any script behavior change (`save_terrain.py`, `validate_markdown.py`,
  `load_terrain.py`, `Invoke-Gaea2*.ps1`).
- Other wording in either skill.

## Acceptance criteria

- The two skills give one consistent instruction for a missing port catalogue
  on a node added by `/gaea2-modify`, and the reload route in `gaea2-load` no
  longer covers that case (or, on the alternative route, `gaea2-modify` no
  longer tells the user to edit `.passthrough.json`).
- `/external-skill-creator` validation of the changed skill package passes.

## Notes

- Risk tier 1: instruction prose in two skill files only, no script, code, or
  format change.
- No determinism, serialization, wire, threading, or live-verification
  exposure.
