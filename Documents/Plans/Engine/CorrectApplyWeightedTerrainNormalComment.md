<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T23:23:28.081Z","dependsOn":[],"tier":1} -->
# Correct the ApplyWeightedTerrainNormal Comment

## Context

Review and resolve correctness wrap-up follow-up. The island canopy shading
change added a canopy normal on vegetated slopes in
`Engine/Data/Shaders/Terrain/Terrain.frag`. A `/comment-review` round on that
change found one false comment (`Documents/C++StyleGuide.txt` rule 64), rated
Medium and accepted; the review loop had converged, so the finding is filed here
instead of fixed in that change. No code is wrong.

The comment above `ApplyWeightedTerrainNormal` (`Terrain.frag:50` once that
change has landed) reads "Tilts f3Normal toward a decoded detail normal at
fWeight, its Z kept positive." The canopy block in `main` (the
`fCanopyWeight > 0.001f` branch, `Terrain.frag:282`) now passes
`f3CanopyNormal`, a normal computed from `VegetationNoiseHeight` differences,
not one decoded from a normal texture. The other callers
(`ApplyTerrainDetailLayer` at `:86`, the rock block at `:231`, the beach block
at `:249`) pass texture-decoded normals, so "decoded" no longer holds for every
caller.

## Design

Replace the comment text only. Recommended wording (the authoring agent's
recommendation, from the `/comment-review` finding; the executing session may
choose equivalent wording that stays true): "Tilts f3Normal toward a detail
normal at fWeight, its Z kept positive."

Tier 1 (Change Workflow): trigger is documentation-only, one `//` comment line
in a GLSL shader, behavior-preserving with no public signature or invariant
exposure. No determinism/CRC, serialization, `.pack` layout, `kiVersion`,
replay, wire, threading, allocation, or binding change.

## Critical files

- `Engine/Data/Shaders/Terrain/Terrain.frag`

## In scope

- The one-line comment above `ApplyWeightedTerrainNormal` in `Terrain.frag`.

## Out of scope

- The body or signature of `ApplyWeightedTerrainNormal` and any caller.
- Other comments in `Terrain.frag`, and `Engine/Data/Shaders/Terrain/AGENTS.md`.

## Acceptance criteria

The diff is decisive: only the comment above `ApplyWeightedTerrainNormal`
changes, and it no longer claims the detail normal is decoded. No
`/agent-harness` or visual check applies.

## Notes

Line numbers cite `Terrain.frag` after the canopy change landed; locate each
region by the symbol named with it.
