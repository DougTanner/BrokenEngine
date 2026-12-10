<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T20:49:46.140Z","dependsOn":[],"tier":1} -->
# Limit the Island Job Version Bump Rule to Changes the Fingerprint Misses

## Context

`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning` says the Island
job version, which the `ExportIsland` constructor computes
(`DataPacker/Source/ExportJobs/ExportIsland.h`,
`common::FoldContractVersion(Version(...), common::IslandBakeContractHash(...))`),
covers the `common::IslandHeader` chunk payload and layout, and that "a payload
change bumps that constructor's `Version(...)`". Read as written, that covers
any change to the chunk payload's contents, including one caused by an ordinary
edit to a leaf's island assets.

Those edits already invalidate the chunk without a bump.
`ExportJob::CheckDirty` keys every job from `GetInputFingerprint`
(`DataPacker/Source/ExportJobs/AGENTS.md`), and
`ExportIsland::GetInputFingerprint`
(`DataPacker/Source/ExportJobs/ExportIsland.cpp`) fingerprints the leaf's `BakedDimensions.json`, `Elevation.r32`, and
`MeshProcessed.bin`, plus Color and AO for a published leaf and
`GetBeachPassFingerprint()`. A manual `Version(...)` bump is needed only when
the payload layout or the exporter's behavior changes in a way those
fingerprints do not cover.

Origin: accepted Medium coherence-review finding (CR-F-017) on the
tuning-constants change, deferred as separable. The sentence was reworded by
that change when it replaced `ExportIsland::kiVersion` with the
constructor-computed version; the over-broad trigger was carried over.

## Design

Recommended (author's recommendation; the claiming session's plan review may
revise it): reword only that clause so the manual `Version(...)` bump applies
to a change in the `IslandHeader` payload layout or in exporter behavior that
the input fingerprint does not cover, and state that edits to the
fingerprinted leaf inputs dirty the chunk with no bump. Keep the existing
"may also require the shared data-format version" clause for layout changes.
Rewrap only the edited paragraph.

Exposure: documentation only. No code, `.pack`, version, determinism, CRC,
replay, wire, or build change.

## Critical files

- `DataPacker/Source/ExportJobs/Island/AGENTS.md` — `## Versioning`

## In scope

- The Island job version sentence in `## Versioning` of
  `DataPacker/Source/ExportJobs/Island/AGENTS.md`, from "the Island job
  version" through the shared data-format version clause.

## Out of scope

- Any code, version value, or fingerprint change.
- The `kiTextureVersion`, scale, placement, and `BeachPass` sentences of the
  same section.
- Other `AGENTS.md` files.

## Acceptance criteria

1. The sentence limits the manual `Version(...)` bump to payload layout or
   exporter behavior changes the input fingerprint does not cover, and every
   input it names as covered appears in `ExportIsland::GetInputFingerprint`.
2. The static-checks runner passes for the edited Markdown.

## Notes

- Tier 1: the trigger is a documentation-only change
  (`.agents/references/risk-tiers.md`).
- No live `/agent-harness` setup applies; the evidence is the fingerprint list
  in current source.
