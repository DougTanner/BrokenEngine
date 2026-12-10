<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T19:54:33.086Z","dependsOn":[],"tier":1} -->
# Link ModelViewer base-height rationale to data ownership

## Context

A progressive-disclosure review of `Projects/ModelViewer/AGENTS.md` found a
duplicated fact (Medium, class: duplication). In `## Application contracts`, the
flight paragraph's base-height sentence (around line 35-39) ends:

> `Source/Frame/Frame.h` supplies it for engine files
> ([Engine integration](../../../Projects/ModelViewer/AGENTS.md#engine-integration))
> at the Sandbox value, because the compiled default data set is Sandbox's.

The same file's `## Build and data ownership` section (around line 313) already
owns that fact: "BrokenEngineSandbox owns the viewer's compiled default data".
The root `AGENTS.md` progressive-disclosure directive puts each fact once at its
owning layer and references it elsewhere.

The finding was accepted and deferred at the Review and resolve correctness
wrap-up of the session that added the ModelViewer data-set drop-down; the
affected tracked path is `Projects/ModelViewer/AGENTS.md`.

## Design

Rewrite the rationale clause so it links to the owning section instead of
restating the ownership fact. Recommended wording: "... at the Sandbox value
([Build and data ownership](../../../Projects/ModelViewer/AGENTS.md#build-and-data-ownership))."
The author recommends keeping the `Frame.h` and Engine integration references
unchanged, since only the ownership clause duplicates. Rewrap only the edited
paragraph at about 80 columns.

## Critical files

- `Projects/ModelViewer/AGENTS.md`

## In scope

- The base-height sentence in the `## Application contracts` flight paragraph
  (the clause "because the compiled default data set is Sandbox's") and the
  rewrap of that paragraph.

## Out of scope

- `## Build and data ownership` and every other section or paragraph.
- Any source, data, or other `AGENTS.md` file.

## Acceptance criteria

- The flight paragraph no longer states that the compiled default data set is
  Sandbox's and instead links to `#build-and-data-ownership`.
- The static-checks runner reports no `line-length` or link failure for the
  file.

## Notes

- Risk tier 1, trigger: documentation-only rewording of an instruction file
  with unchanged behavior and no net text added.
- No determinism, serialization, wire, shader, build, or live-verification
  exposure.
