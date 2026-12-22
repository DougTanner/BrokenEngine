<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T19:02:56.269Z","dependsOn":[],"tier":2} -->
# Keep comment blocks trimmed by a pure deletion in comment review

## Context

`/comment-review` reviews the comment ranges a session changed. When a session
only deletes lines from a comment block, the surviving block is never kept for
review, although its text changed. A shortened comment can be left incomplete or
false, and no reviewer reads it.

The root cause is confirmed in the current source:

- `Get-RegionTable` in `.agents/scripts/SessionChangeInventory.psm1`
  (`:645-646`) gives a hunk with no new lines null `startLine` and `endLine`,
  and records nothing else that says where in the new file the deletion sits.
- `Get-RegionIndex` in
  `.agents/skills/comment-review/scripts/Find-CommentBlocks.ps1` (`:131`) skips
  regions with null lines, so `Test-BlockOverlapsRegion` never sees them and the
  block gets `overlapsRegion` false.
- `.agents/skills/comment-review/references/worker.md` step 2 keeps only blocks
  with `overlapsRegion` true in session scope.

Observed: a `Session` scan with baseline
`e1325575f9120416694741c610ddec3769ed0b45` and `-PathPrefix`
`Projects/BrokenEngineSandbox/Source/Fleet.h`. Since that baseline the
two-line comment above `struct FleetGuidTag` lost its second line, a pure
deletion (`@@ -7 +8,0 @@`). The scan reports the surviving block, line 8, with
`overlapsRegion` false. Other commits trimmed blocks the same way, for example
`6067e2b0c`, which removed one numbered item from a list in
`Engine/Source/Graphics/Render/WaterMainUniforms.cpp`. No false comment that
reached primary through this gap has been identified.

## Design

Recommended, because the parser already holds the position and the scanner
already owns the overlap decision:

1. In `Get-RegionTable`, add one region field holding the new-file line the
   deletion follows: `$newStart` when `$newCount` is 0, else null. Leave
   `startLine` and `endLine` null for deletions, because
   `Find-SessionCandidates.ps1` `Get-NewSideLine` reads them as added lines.
   Raise the `broken-engine-session-change-inventory` version in both places
   that write it.
2. In `Find-CommentBlocks.ps1`, index deleted regions too, and treat a block as
   overlapping when the deletion lies inside it or touches its first or last
   line: the field's value is from `startLine - 1` through `endLine`.

The touching case is needed because trimming a block's first or last line leaves
the deletion at its edge, as in `Fleet.h`. It also keeps an unedited comment
directly beside deleted code. The author recommends accepting that: the regions
do not say whether the deleted lines were comments, and the reviewer still
judges each kept block.

Risk trigger: Tier 2, scoped behavior of the review tooling. No build, runtime,
determinism, serialization, or wire exposure.

## Critical files

- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/Get-SessionChangeInventory.ps1`
- `.agents/skills/comment-review/scripts/Find-CommentBlocks.ps1`

## In scope

- The region object `Get-RegionTable` builds, and the inventory
  `schemaVersion` string in `SessionChangeInventory.psm1` and
  `Get-SessionChangeInventory.ps1`.
- `Get-RegionIndex` and `Test-BlockOverlapsRegion` in `Find-CommentBlocks.ps1`.

## Out of scope

- Existing region fields and their values, and `Find-SessionCandidates.ps1`.
- The scanner's block grammar, kinds, caps, result shape, and `WholeFile` mode.
- Unedited comments beside added or modified lines, which stay outside session
  scope.
- `/comment-review` Markdown and the comment classes.

## Acceptance criteria

- The `Fleet.h` scan in `## Context` reports the block above
  `struct FleetGuidTag` with `overlapsRegion` true. If the file has changed
  since, use any baseline whose diff trims a surviving comment block by a pure
  deletion.
- In a session diff, a block with a line deleted from its middle reports
  `overlapsRegion` true, and a block separated from every changed line and
  deletion point by at least one unchanged line reports false.
- `Get-SessionChangeInventory.ps1 -Regions` still reports null `startLine` and
  `endLine` for a pure deletion.

## Notes

- The observing command, from the worktree root, was
  `Find-CommentBlocks.ps1 -RepositoryRoot '<worktree root>' -Baseline
  e1325575f9120416694741c610ddec3769ed0b45 -PathPrefix
  Projects/BrokenEngineSandbox/Source/Fleet.h`.
