<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T18:06:02.561Z","dependsOn":[]} -->
# Tighten Cell Preparation AGENTS.md Documentation

## Context

Three documentation inaccuracies and duplications remain in the engine
`AGENTS.md` guides covering `CellStaticDataPreparer` background preparation
(originating from Change Workflow Step 6 Review and resolve correctness Round 7
wrap-up findings `R7-1`, `PD008`, and `ADV005`):

1. **Once-only navigation install rule overstated (`R7-1`)** —
   `Engine/Source/Frame/AGENTS.md:280-282` (`## Terrain and Navigation`) states
   that a cell installs built navigation data once, reading as though it applies
   to both client and server builds. In code,
   `Engine/Source/Frame/CellStaticData.h:37-43` documents client navigation
   refreshes when the network resends static data, and
   `Engine/Source/Network/Client/ClientSessionRuntime.cpp:249-260` installs
   received navigation onto an existing cell without checking
   `CellStaticDataFlags::kNavigationDataBuilt`. Only the server preparation
   adoption path in
   `Engine/Source/Network/Server/ServerSessionRuntime.cpp:434-437` checks
   `kNavigationDataBuilt` and preserves already-built live navigation data.
2. **Repeated client preparer output list (`PD008`)** —
   `Engine/Source/Network/Client/AGENTS.md:105-107` (`## Live Terrain
   Preparation`) repeats that `CellStaticDataPreparer` builds elevation and
   render queries, duplicating the owning declaration comment at
   `Engine/Source/Frame/CellStaticData.h:77`.
3. **Live server deferral rule overstated for origin (`ADV005`)** —
   `Engine/Source/Network/Server/AGENTS.md:106-112` (`## Session Invariants`)
   states that newly subscribed absent cells stay out of the active set during
   off-thread preparation. However, an origin subscription queued before a
   terminal replay tick (`Engine/Source/Network/Server/Server.cpp:889-936`)
   survives a failed replay loop reload
   (`Engine/Source/File/Replay.cpp:439,829`), and live recovery in
   `Engine/Source/GameBase.cpp:511-521` calls
   `ServerSessionRuntime::ComputeActiveSet`, which unconditionally adds
   `kOriginCoordinate` (`ServerSessionRuntime.cpp:420-423`) and recreates the
   origin cell synchronously in `SyncActiveCells`
   (`ServerSessionRuntime.cpp:366,440`) before `StartCellPreparation` runs.

## Design

Apply three narrow documentation-only edits to align the guides with the
confirmed code behavior and progressive-disclosure rules:

1. In `Engine/Source/Frame/AGENTS.md` (`## Terrain and Navigation`), scope the
   once-only navigation installation sentence to server preparation results,
   matching `ServerSessionRuntime::ComputeActiveSet`'s `kNavigationDataBuilt`
   guard while leaving client navigation refreshes accurate.
2. In `Engine/Source/Network/Client/AGENTS.md` (`## Live Terrain Preparation`),
   keep the main-thread ownership rule and the reference to
   `CellStaticDataPreparer`, and remove the repeated elevation and render-query
   output list already owned by `CellStaticData.h`.
3. In `Engine/Source/Network/Server/AGENTS.md` (`## Session Invariants`),
   qualify the live-play off-thread preparation deferral rule so it applies to
   non-origin newly subscribed absent cells, reflecting that origin is always
   added to `mActiveCoordinates` and created synchronously when absent.

## Critical files

- `Engine/Source/Frame/AGENTS.md` — `## Terrain and Navigation` (lines 280-282)
- `Engine/Source/Network/Client/AGENTS.md` — `## Live Terrain Preparation`
  (lines 105-107)
- `Engine/Source/Network/Server/AGENTS.md` — `## Session Invariants`
  (lines 106-112)

## In scope

- Reword the once-only navigation installation sentence in
  `Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation` to scope it to
  server preparation results.
- Remove the duplicated `CellStaticDataPreparer` output list in
  `Engine/Source/Network/Client/AGENTS.md` `## Live Terrain Preparation` while
  keeping main-thread ownership and the `CellStaticDataPreparer` reference.
- Limit the live-play deferral sentence in
  `Engine/Source/Network/Server/AGENTS.md` `## Session Invariants` to
  non-origin newly subscribed absent cells.
- Rewrap only the edited paragraphs at ~80 columns.

## Out of scope

- Any C++ source, header, shader, or project-file edits.
- Rewording unrelated paragraphs in those three `AGENTS.md` files, including
  pre-existing duplication of the client publication gate between
  `## Receive Paths` and `## Live Terrain Preparation` in
  `Engine/Source/Network/Client/AGENTS.md`.
- Changing server or client preparation behavior.

## Acceptance criteria

- `Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation` scopes once-only
  navigation installation to server preparation results.
- `Engine/Source/Network/Client/AGENTS.md` `## Live Terrain Preparation`
  retains main-thread ownership and the `CellStaticDataPreparer` reference
  without repeating the preparer's output list.
- `Engine/Source/Network/Server/AGENTS.md` `## Session Invariants` limits the
  live-play deferral rule for newly subscribed absent cells to non-origin cells.
- `Invoke-StaticChecks.ps1` passes with zero failures on the changed files.

## Notes

- **Change Workflow Tier**: Tier 1 (mechanical — documentation-only edits to
  three `AGENTS.md` files; no code, public signature, determinism/CRC, wire,
  serialization, save/replay, threading, or trust-boundary exposure).
- **Build / live verification**: None required (documentation-only change).
