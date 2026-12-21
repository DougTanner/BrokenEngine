<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T16:58:53.613Z","dependsOn":[],"tier":1} -->
# Fix hit-shape comment wording and remove three duplicated doc lists

## Context

The change that added the `HitShape` data type and per-model outline corner
counts left six wording and duplication problems in comments and docs. A
review accepted all six and deferred them as separable: none changes behavior.

Comment wording (C++ `//` comments, `Documents/C++StyleGuide.txt` rule 64):

1. `Engine/Source/Frame/Collision.cpp`, the comment above the `pHitbox` lookup
   in the outline narrowing (about lines 654-656), says "The box clip supplies
   the Z range". "box clip" is not an identifier or repository term; the same
   comment already says "box prism", which is the term
   `Engine/Source/Frame/AGENTS.md` `## Architecture` uses for the
   `CollisionLayerFlags::kHitboxes` narrowing.
2. `DataPacker/Source/ExportJobs/ExportHitShape.cpp`, the comment above
   `JoinTrial` (about lines 50-52), says "no triangle the shrink-back trimmed
   falls outside". "shrink-back" is a coined noun.
3. `ExportHitShape.cpp`, the comment inside `ExportHitShape::Export` above the
   `iCornerCount != 0` branch (about line 432), says "A sphere bakes no
   vertices, so its .MODEL is never read." That is false:
   `ExportHitShape::GetInputFingerprint` in the same file calls
   `ExportModel::InputFingerprint` on the sibling `.MODEL` path for every
   sidecar, sphere included. Only `Export` skips reading it. The
   `DataPacker/Source/ExportJobs/AGENTS.md` `## Model Alignment` paragraph on
   the `HitShape` type repeats the claim: "`"sphere"` bakes no vertices and
   reads no `.MODEL`".

Duplicated facts in docs (root `AGENTS.md` progressive-disclosure directive:
each fact lives once at its owner and is referenced elsewhere):

4. `.agents/skills/compile/references/runtime-data-mode.md`
   `## Generated Data directory inventory` (about lines 147-149) lists the data
   types `Audio`, `Scene`, `Islands`, `Model`, `Shader`, `Texture`, `Raw`, and
   `HitShape` by name. That list is owned by `kpDataTypes` in
   `DataPacker/Source/Main.cpp` (about lines 30-43), whose comment calls it the
   source of truth for the data-type enum; the doc copy had to be edited by
   hand when `HitShape` was added.
5. `DataPacker/Source/ExportJobs/AGENTS.md` `## Model Alignment`, the
   `HitShape` paragraph (about lines 400-409), restates how the silhouette is
   built ("the outer contour of the union of its aligned top-down triangles
   with separate pieces first joined into one") and why the outward reduction
   contains it ("No reduction step removes area from the shape and none lets
   it cross itself"). Those are owned by the `ExportHitShape.cpp` comments
   above `BuildSilhouette`, `ReduceOutward`, and `ExportHitShape::Export`. The
   paragraph's export contract (what a count bakes, that the result contains
   every top-down triangle and may extend past the hull) and its failure
   conditions are not duplicated and stay.
6. `Engine/Source/File/AGENTS.md` (about lines 78-81) names the "Islands,
   Model, or HitShape chunk table" whose sorting, filtering, or re-emitting
   changes the client's handshake pack integrity token. Which manifests that
   token covers, and in what order, is owned by the `kClientHello` row of the
   contract table in `Documents/Architecture/Network.md` (about line 426). The
   bullet's file-specific warning (re-emitting the table breaks every client's
   connection with an error that misleadingly blames the data build) is not
   duplicated and stays.

## Design

Recommended edits, each a wording change in place:

1. `Collision.cpp` comment, replace the three lines with: "An outline row
   narrows the sphere hit to its box prism, then moves the contact to where the
   path is first inside the outline. The box prism supplies the Z range. The
   hitbox holds the ship's end pose, so the projectile point's path is taken
   relative to the ship's motion."
2. `JoinTrial` comment, replace with: "Grows the union outward by fAmount and
   shrinks the result back by the same amount, which fills gaps narrower than
   twice the amount, then unites it with the union so no triangle trimmed by
   the shrinking falls outside. Returns the result's outer contour when it is
   one piece."
3. `ExportHitShape::Export` comment, replace with: "A sphere bakes no
   vertices, so Export never reads its .MODEL." In the `## Model Alignment`
   `HitShape` paragraph, make the same correction: a sphere bakes no vertices
   and `ExportHitShape::Export` never reads its `.MODEL` (the fingerprint still
   hashes it, as "Its fingerprint is the model job's" already says).
4. `runtime-data-mode.md`: replace the eight type names with a reference to
   `kpDataTypes` (`DataPacker/Source/Main.cpp`), for example "one nonempty
   header, manifest, and pack for each data type in `kpDataTypes`".
5. `## Model Alignment` `HitShape` paragraph: drop the silhouette construction
   and the reduction rationale, keeping that a count N bakes a hit shape of at
   most N corners that contains every aligned top-down triangle and may extend
   past the hull, naming `ExportHitShape.cpp` as owning how, and keeping every
   failure condition (a count the reduction cannot reach, pieces the bake
   cannot join, a hit shape that crosses or touches itself, one that is not
   counter-clockwise). Edit 3's sentence lands in the same paragraph.
6. `File/AGENTS.md` bullet: replace "the ordered Islands, Model, or HitShape
   chunk table" with the chunk table of any manifest the `kClientHello` row of
   the linked Network contract table lists, keeping the rest of the warning.

Rewrap only the edited paragraphs at about 80 columns (Markdown) and keep the
C++ comments inside the file's existing comment width.

Exposure: comments and Markdown only. No code, determinism/CRC,
serialization, `.pack`, `kiVersion`, replay, wire, threading, allocation,
shader, or build change; `ExportHitShape::kiVersion` is not bumped because no
baked byte changes.

Tier 1 trigger: mechanical documentation and comment work with no public
signature or invariant exposure (`.agents/references/risk-tiers.md`). The
`runtime-data-mode.md` edit rewords an instruction file without changing agent
behavior and removes text, so it stays below Tier 2.

## Critical files

- `Engine/Source/Frame/Collision.cpp`
- `DataPacker/Source/ExportJobs/ExportHitShape.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- `.agents/skills/compile/references/runtime-data-mode.md`
- `Engine/Source/File/AGENTS.md`

## In scope

- The comment above the `pHitbox` lookup in `TestAndCollectPair`'s outline
  narrowing in `Collision.cpp`.
- The comment above `JoinTrial` and the comment above the `iCornerCount != 0`
  branch in `ExportHitShape::Export`, both in `ExportHitShape.cpp`.
- The `HitShape` paragraph of `DataPacker/Source/ExportJobs/AGENTS.md`
  `## Model Alignment`.
- The data-type list in `runtime-data-mode.md`
  `## Generated Data directory inventory`.
- The chunk-table bullet in `Engine/Source/File/AGENTS.md` that warns about
  the handshake pack integrity token.

## Out of scope

- Any code token, constant, or `kiVersion` in the listed files.
- Other comments in `ExportHitShape.cpp`, including the strip comments that
  `Documents/Plans/Engine/HitShapeStripsForEveryTriangle.md` and
  `Documents/Plans/Engine/HitShapeStripsByInflatePaths.md` rewrite.
- The `kClientHello` row in `Documents/Architecture/Network.md` and
  `kpDataTypes` in `DataPacker/Source/Main.cpp` (the owners stay as they are).
- Other paragraphs of the edited docs, and any wider reflow.

## Acceptance criteria

1. `Collision.cpp` no longer says "box clip"; `ExportHitShape.cpp` no longer
   says "shrink-back".
2. Neither `ExportHitShape.cpp` nor `DataPacker/Source/ExportJobs/AGENTS.md`
   claims a sphere's `.MODEL` is never read at all; both say `Export` does not
   read it.
3. `runtime-data-mode.md` no longer lists data-type names and points to
   `kpDataTypes`.
4. The `## Model Alignment` `HitShape` paragraph no longer describes how the
   silhouette is built or why the reduction contains it, and still states the
   containment contract and every failure condition listed in `## Context`
   item 5.
5. The `File/AGENTS.md` bullet no longer names the covered manifests, refers
   to the `kClientHello` row, and keeps the misleading-error warning.
6. The static-checks runner reports no new `line-length` failure in the edited
   Markdown.

## Notes

- `ExportHitShape.cpp` was new in the change this Plan follows; locate each
  comment by the function named above, as line positions may have moved.
- `Documents/Plans/Engine/RemoveDeadHitboxLevelBranches.md` edits code a few
  lines below the `Collision.cpp` comment; either order works.
- No live `/agent-harness` run or build is needed: the diff settles every
  criterion.
