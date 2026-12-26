<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T01:38:34.545Z","dependsOn":[],"tier":1} -->
# Name uiOutTextureSlot in Quad Shader Docs

## Context

In `Engine/Data/Shaders/Quads/AGENTS.md` (currently lines 25-27), the shared
fragment inputs bullet reads:

```text
So every location a shared fragment shader declares must exist on both
`*VisibleArea.vert` files — the texture slot at location 7 is mirrored that
way, with `QuadsVisibleArea.vert` writing a dummy `0`.
```

The owning shader code is `Engine/Data/Shaders/Quads/QuadsVisibleArea.vert`
(line 33 declares `layout (location = 7) out flat uint uiOutTextureSlot;` and
line 38 assigns `uiOutTextureSlot = 0u;`), mirrored by
`Engine/Data/Shaders/Quads/QuadsAxisAlignedVisibleArea.vert:32`.

Root cause: the documentation copies a numeric layout location and a dummy
literal value that shader code owns, rather than naming the owning identifier
`uiOutTextureSlot`. Root `AGENTS.md` (`## Directives`, Progressive disclosure)
requires docs to name the owning identifier and never copy numbers, defaults,
ranges, or tuning values owned by code.

Origin: a pre-existing, out-of-scope residual reported by
`/progressive-disclosure-review` during the lighting comments and repeated-doc
cleanup change on baseline `fcad9325345c02234c355145c0e134a3a3a9f13d`. That
baseline already contained the same clause at
`Engine/Data/Shaders/Quads/AGENTS.md:23-26`, and the active change only edited
the preceding sentence and reflowed the paragraph. No acceptance criterion of
that change depended on this clause.

## Design

Recommended edit: find the quoted clause in
`Engine/Data/Shaders/Quads/AGENTS.md` and replace the copied location number
and dummy literal with the owning identifier `uiOutTextureSlot` and a
non-numeric description of the dummy write, keeping the rest of the bullet
intact:

```text
So every location a shared fragment shader declares must exist on both
`*VisibleArea.vert` files — `uiOutTextureSlot` is mirrored that way, with
`QuadsVisibleArea.vert` writing a dummy value.
```

Reflow only the edited bullet to stay within 80 columns. This removes the
copied numeric literals while keeping the mirroring invariant clear.

## Critical files

- `Engine/Data/Shaders/Quads/AGENTS.md`

## In scope

- The `uiOutTextureSlot` mirroring clause in the shared fragment inputs bullet
  of `Engine/Data/Shaders/Quads/AGENTS.md`, plus line-wrap reflow of that
  bullet.

## Out of scope

- Other bullets in `Engine/Data/Shaders/Quads/AGENTS.md` (including the
  skipped-locations bullet, which describes absent locations with no code
  identifier).
- `Engine/Data/Shaders/Quads/QuadsVisibleArea.vert`,
  `Engine/Data/Shaders/Quads/QuadsAxisAlignedVisibleArea.vert`, and all other
  shader or C++ files.

## Notes

- Risk trigger: Tier 1 — documentation-only edit with no code, signature,
  layout, or invariant exposure. Determinism/CRC, serialization, `.pack` /
  `kiVersion`, replay, wire, affinity, threading, allocation, shader, build,
  and live-verification paths are untouched.
- The diff alone decides completion; no build or live check is needed.
