<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T19:16:09.302Z","dependsOn":[],"tier":1} -->
# Trim ModelViewer generated-header membership

## Context

`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` lists
every DataPacker-generated header as a `$(GameDataDirectory)\*.h` `ClInclude`
in its first `ItemGroup` (`Data.h`, `DataTypes.h`, `Audio.h`, `Scene.h`,
`Islands.h`, `Model.h`, `HitShape.h`, `Shader.h`, `Texture.h`, `Raw.h`,
`TuningConstants.h`), and
`ModelViewer.vcxproj.filters` carries the matching `DataFiles` entries.

`Projects/ModelViewer/AGENTS.md` `## Build and data ownership` says a file is a
ModelViewer project member exactly when a source the project compiles needs it,
meaning the source includes the header. Observed at baseline
`5b083f483d6cf7a0353f3fac660c9dbceac3e1f2`:

- No `.h` or `.cpp` in the repository includes `Data/Data.h`. The generated
  `Data.h` only aggregates the per-type headers.
- `Data/Audio.h` and `Data/Scene.h` are included only by
  `Projects/BrokenEngineSandbox/Source/` files (for example `Game.h`,
  `Frame/Collections/Ships/ShipModels.h`), which ModelViewer does not compile.
- No source includes `Data/HitShape.h`. DataPacker emits it
  (`DataPacker/Source/Main.cpp`, the `HitShape` row of its data type table) and
  only the generated `Data.h` includes it.
- `#include "Islands.h"` in `Engine/Source/Graphics/Islands.cpp` is the local
  `Engine/Source/Graphics/Islands.h`, which ModelViewer lists by its Source path.
  No source includes the generated `Data/Islands.h`.
- The kept headers have compiled consumers: `Data/DataTypes.h` through
  `Engine/Source/File/FileManager.h`, `Data/TuningConstants.h` through
  `Projects/ModelViewer/Source/Pch.h`, `Data/Model.h`, `Data/Shader.h` and
  `Data/Texture.h` through `Engine/Source/Graphics/Managers/DynamicPipelines.cpp`
  and `PipelineManager.cpp`, and `Data/Raw.h` through
  `Engine/Source/Graphics/Managers/ImGuiManager.cpp`. ModelViewer compiles all
  of these.

So the `Data.h`, `Audio.h`, `Scene.h`, `Islands.h` and `HitShape.h` items look
like members that no compiled source needs.

An earlier reading in the session that found this gap took the same items to be
required by `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/AGENTS.md`
`## vcxproj File Inclusion Rules`, the paragraph saying DataPacker-generated
headers are property-based `$(GameDataDirectory)\*.h` items. That paragraph is
about the item form and affinity for the game client and server projects, and
it does not say that every generated header must be listed. The `/update-vcxproj`
worker's conditional-authority table
(`.agents/skills/update-vcxproj/references/worker.md`, generated
`$(GameDataDirectory)\*.h` row) sends every generated header to that Sandbox
document and does not mention ModelViewer. That could be how the extra items
were kept. This root cause is not confirmed.

Exposure: IDE Solution Explorer contents only. `ClInclude` has no build effect,
and there is no determinism, CRC, serialization, `.pack`, wire, threading,
shader or runtime exposure.

## Design

Investigation portion (`Documents/Plans/AGENTS.md` `## Plan files`):

1. Confirm the root cause first. Re-run the include search for each of the five
   generated headers over every source ModelViewer compiles, including
   transitive includes through headers ModelViewer lists. Then run
   `/update-vcxproj` in verify mode on the two project files and read its
   resolver record for each generated header. That shows which authority it
   applies to ModelViewer.
2. If `Projects/ModelViewer/AGENTS.md` `## Build and data ownership` governs
   and none of the five has a compiled includer, the recommended fix removes
   those `ClInclude` items from `ModelViewer.vcxproj` and their `DataFiles`
   entries from `ModelViewer.vcxproj.filters`. Make the removal through
   `/update-vcxproj`, which owns project and filter reconciliation. The
   rationale is the ModelViewer membership rule: an unneeded generated header
   should not be listed.
3. If the cause is outside that region, surface it for re-planning instead of
   widening scope. Examples: the `/update-vcxproj` authority table or resolver
   needs a ModelViewer row, or the Sandbox document needs clarifying. Also
   surface it if a header turns out to have a compiled includer.

Tier 1 trigger (`.agents/references/risk-tiers.md`): project membership only.

## Critical files

- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`: the
  first `ItemGroup`'s `$(GameDataDirectory)\*.h` `ClInclude` items.
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj.filters`:
  the matching `DataFiles` `ClInclude` entries.

## In scope

- The root-cause investigation in `## Design` step 1.
- Removing the `$(GameDataDirectory)\Data.h`, `Audio.h`, `Scene.h`,
  `Islands.h` and `HitShape.h` `ClInclude` items from `ModelViewer.vcxproj`
  and their entries from `ModelViewer.vcxproj.filters`, only for headers the
  investigation confirms no compiled source includes.

## Out of scope

- The `DataTypes.h`, `Model.h`, `Shader.h`, `Texture.h`, `Raw.h`,
  `TuningConstants.h` and `ModelViewerDataRoot.h` items.
- The `DataFiles` filter definition, `ClCompile` membership, and every other
  part of `ModelViewer.vcxproj` (including `PrepareModelViewerData`).
- The BrokenEngineSandbox client and server projects and their filters.
- What DataPacker emits, including the generated `Data.h`.
- Any edit to `.agents/skills/update-vcxproj/` or to an `AGENTS.md`. Surface a
  needed edit for re-planning per `## Design` step 3.

## Acceptance criteria

- The recorded symptom no longer reproduces: every `$(GameDataDirectory)\*.h`
  `ClInclude` left in `ModelViewer.vcxproj` has a ModelViewer-compiled
  includer, and `ModelViewer.vcxproj.filters` lists exactly the same generated
  items under `DataFiles`.
- `/update-vcxproj` verification of the ModelViewer project and filter pair
  passes.

## Notes

- `Documents/Plans/Engine/` is the owning area because the critical files are
  the ModelViewer engine-application project files.
