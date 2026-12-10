<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T17:31:27.384Z","dependsOn":[],"tier":3} -->
# Remove the unread island peak texel

## Context

The island export stores, beside each leaf's peak height, the heightmap texel
of that peak: `common::IslandHeader::uiPeakTexelX` and `uiPeakTexelY`
(`Common/DataFile.h`), written by `ExportIsland`
(`DataPacker/Source/ExportJobs/ExportIsland.cpp`, the peak search after the
island-scale loop and the header fill in the chunk write) and copied at startup
into `engine::IslandTemplate::iPeakTexelX` and `iPeakTexelY`
(`Engine/Source/Frame/IslandTerrain.h`) by the `IslandTerrain` constructor's
island loop (`Engine/Source/Frame/IslandTerrain.cpp`), which also asserts both
lie inside the heightmap.

The only reader of the texel was the client-only former island-peak placement
helper on `IslandTerrain`. The ModelViewer base-height flight change replaced
it with the island-local-to-cell placement helper, which takes an island-local
point and no longer reads the template's peak texel. After that change no code
reads `iPeakTexelX`, `iPeakTexelY`, `uiPeakTexelX`, or `uiPeakTexelY` except
the constructor copy and its two bounds asserts, and the exporter's own range
check, error messages, and two `IslandHeader` assignments in the chunk write
(`pHeader->islandHeader.uiPeakTexelX`/`uiPeakTexelY` in `ExportIsland.cpp`).
That change deliberately left the fields in place because removing them
touches the `.pack` island header layout, a data-layout surface outside its
scope.

`fPeakHeightMeters` stays read: ModelViewer picks its tallest island template
by it (`Projects/ModelViewer/Source/ModelViewerApplication.cpp`), and the
`CellCoordinateProbe` agent command reports it
(`Engine/Source/Agent/Commands/CellCoordinateProbe.cpp`).

## Design

Recommended: delete the texel end to end and keep the header size.

- `common::IslandHeader`: replace `uiPeakTexelX` and `uiPeakTexelY` with one
  explicit zero-initialized `uint32_t` pad member. `IslandHeader` is 8-byte
  aligned (`common::crc_t` is `uint64_t`), so dropping the two `uint16_t`
  fields alone leaves a compiler-inserted 4-byte tail gap that
  `Common/AGENTS.md` `## Shared Data Contracts` forbids in a chunk-written
  struct; the pad keeps `sizeof(IslandHeader)` at its current asserted value.
  Add the `offsetof` `static_assert` on the pad member that the same
  `Common/AGENTS.md` bullet requires to lock the layout the pad establishes.
  Rewrite the field comment above `fPeakHeightMeters` so it describes only the
  height.
- Because the size does not change, `sizeof(ChunkHeader)` does not change and
  nothing bumps a version automatically. Follow the `IslandHeader` layout
  `static_assert` message in `Common/DataFile.h`: bump the
  `DataHeader::kiVersion` base literal and the Island job version's
  `Version(...)` argument in the `ExportIsland` constructor
  (`DataPacker/Source/ExportJobs/ExportIsland.h`;
  `DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning`), choosing
  raw values no unlanded or reverted build used
  (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`). Older packs
  and manifests are then rejected; no backward compatibility is kept.
- `ExportIsland.cpp`: drop the exported struct's `iPeakTexelX`/`iPeakTexelY`,
  the texel computation from the peak index, the 16-bit range check, the texel
  from the non-finite-peak error message, and the two header assignments. Keep
  `fPeakHeightMeters` and its finiteness check.
- `IslandTemplate`: drop `iPeakTexelX`/`iPeakTexelY`, update the member
  comment to name only the peak height, and drop the constructor copy and the
  two texel bounds asserts, keeping the `fPeakHeightMeters` copy and its
  finiteness assert.
- `DataPacker/Source/ExportJobs/Island/AGENTS.md`: the sentence saying
  `IslandHeader` carries the leaf's peak height and texel names only the peak
  height.

Exposure:

- Serialization / `.pack`: the island chunk header layout changes
  semantically at the same size, so both versions above bump and every
  checkout's island pack re-exports; tracked island textures and
  `BakedIsland.json` are unaffected. `DataHeader::kiVersion` is the shared base
  manifest version: `ExpectedManifestVersion` in `DataPacker/Source/Main.cpp`
  uses it directly for most asset types and, for Islands and Shaders, the
  contract versions `common::ExpectedIslandManifestVersion` and
  `ExpectedShaderManifestVersion` (`Common/DataFile.h`) fold from it. Its bump
  therefore dirties and republishes every type's pack and manifest, not only
  Islands; other types republish from their clean cached chunks without
  re-exporting sources.
- Determinism / CRC, saves, replays, wire: none. The texel never fed
  placement, elevation, navigation, simulation, or any network payload, and
  the island set `GenerateIslandChain` picks from does not change, so
  `game::Frame::kiVersion` does not bump.
- Build: Engine (client and server) and DataPacker compile the changed headers;
  run DataPacker so the island pack republishes under the new versions.

## Critical files

- `Common/DataFile.h`
- `DataPacker/Source/ExportJobs/ExportIsland.h`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `Engine/Source/Frame/IslandTerrain.h`
- `Engine/Source/Frame/IslandTerrain.cpp`
- `DataPacker/Source/ExportJobs/Island/AGENTS.md`

## In scope

- `common::IslandHeader`: `uiPeakTexelX`, `uiPeakTexelY`, their replacement
  pad member and its `offsetof` `static_assert`, and the peak field comment.
- `common::DataHeader::kiVersion` base literal.
- The Island job version's `Version(...)` argument in the `ExportIsland`
  constructor.
- `ExportIsland.cpp`: the exported struct's `iPeakTexelX`/`iPeakTexelY`, the
  peak-texel computation, the 16-bit texel range check, the texel in the
  non-finite-peak message, and the `uiPeakTexelX`/`uiPeakTexelY` header
  assignments.
- `engine::IslandTemplate::iPeakTexelX`/`iPeakTexelY` and their member comment,
  and the `IslandTerrain` constructor's texel copy and two texel bounds asserts.
- The peak sentence in `DataPacker/Source/ExportJobs/Island/AGENTS.md`.

## Out of scope

- `fPeakHeightMeters` in `IslandHeader`, the exporter, and `IslandTemplate`, and
  every reader of it (ModelViewer, `CellCoordinateProbe`).
- The island-local-to-cell placement helper and every other `IslandTerrain`
  function.
- Any other `IslandHeader` field, chunk payload layout, or export job version.
- Island source data, Gaea bakes, tracked island textures, and
  `BakedIsland.json`.

## Acceptance criteria

- No source, header, or AGENTS.md under the repository names
  `PeakTexel` (searched case-sensitively outside `ThirdParty/` and `Temp/`).
- `sizeof(common::IslandHeader)` is unchanged and its `static_assert` holds,
  with the freed bytes held by an explicit zero-initialized pad member whose
  offset an `offsetof` `static_assert` locks.
- `DataHeader::kiVersion` and the `ExportIsland` constructor's `Version(...)`
  argument are both bumped.
- DataPacker, the BrokenEngineSandbox client and server, and ModelViewer build;
  DataPacker republishes the island pack, and ModelViewer and the Sandbox
  client both start and load islands from it.

## Notes

- Tier 3: the trigger is a serialization/data-layout change to the `.pack`
  island chunk header (`.agents/references/risk-tiers.md`).
- No live `/agent-harness` setup reproduces this; the evidence is the absence
  of any reader of the texel fields in current source.
