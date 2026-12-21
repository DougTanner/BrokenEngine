<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T17:47:18.831Z","dependsOn":[],"tier":2} -->
# Remove ModelViewer's hand-written copy of the data-type list

## Context

`kpDataTypes` in `DataPacker/Source/Main.cpp` (about lines 30-44) is the source
of truth for the data types: its comment says so, and `GenerateDataTypesHeader`
and `GenerateDataHeader` in the same file emit the generated `DataTypes.h`
(`data::kpcDataTypeNames`) and `Data.h` (one `#include` per type header) from
it. Adding a data type is meant to need only a new `kpDataTypes` row plus its
export job.

One hand-written copy of that list remains in build code:
`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` line 382,
target `PrepareModelViewerData`:

- line 382 sets the `ViewerDataType` items to the eight names `Audio`,
  `Scene`, `Islands`, `Model`, `Shader`, `Texture`, `Raw`, and `HitShape`;
- line 383 expands each name to `$(GameDataDirectory)\<Type>.h`, `.pack`, and
  `.manifest` as `RequiredViewerData` items, and line 385 fails the build with
  "ModelViewer required data input is missing" for any absent one.
- line 381 separately requires `Data.h`, `DataTypes.h`, and
  `TuningConstants.h`.

Observed behavior: the commit that added the `HitShape` data type had to append
`HitShape` to line 382 by hand (`git log -L382,382` on the vcxproj shows it as
the only change since ModelViewer moved). A future type added without that edit
leaves the build check silently not covering the new type's three files. No
other hand-written copy of the list exists in tracked source: the runtime reads
`data::kpcDataTypeNames` and `data::kDataTypeCount` (for example
`AddDataSet` in `Projects/ModelViewer/Source/Main.cpp` about line 384, which
refuses to list a data set missing any type's `.pack`, then runs
`engine::PackChunks::VerifyManifests`).

Root cause of the copy is not confirmed: it is unverified whether the build
check needs its own per-type list or whether it can derive or drop it. This
Plan's `## Unresolved decisions` stages that choice.

Origin: a residual of the change that removed documentation copies of
code-owned facts, including a doc copy of this same list; the build-file copy
was outside that change's scope.

## Design

Recommended route: option B in `## Unresolved decisions` (drop the per-type
list), because every failure it guards is already caught from the generated
list: a missing type header fails compilation through `Data.h`'s includes
(`GenerateDataHeader`), and a missing `.pack` or failing manifest is refused at
launch by `AddDataSet` and `VerifyManifests`. The cost is that a missing
`.pack` or `.manifest` is reported at launch rather than at build. Option A
keeps the build-time report but makes the vcxproj parse the text layout of a
generated header.

The executing session first confirms, by reading `PrepareModelViewerData`,
`AddDataSet`, and the compiled-default startup path in
`Projects/ModelViewer/Source/Main.cpp`, that the chosen option leaves no data
type's missing file undetected, then asks the user to pick the option, then
makes the edit inside `PrepareModelViewerData` only. A fix that needs a change
outside that target (for example a new file DataPacker emits for MSBuild) is
surfaced for re-planning instead.

Exposure: build only (ModelViewer's MSBuild prebuild check). No runtime code,
determinism/CRC, serialization, `.pack` format, wire, replay, or shader change.
It does not touch the shared build or bootstrap coordination; only ModelViewer
builds run the target.

Risk tier: Tier 2, trigger "one subsystem's tool behavior" (the ModelViewer
build check's failure behavior changes) in `.agents/references/risk-tiers.md`.

## Unresolved decisions

1. How the ModelViewer build check stops carrying its own list.
   - A. Derive it in MSBuild: read the already-required
     `$(GameDataDirectory)\DataTypes.h` with `ReadLinesFromFile` and take the
     quoted names of the `kpcDataTypeNames` initializer as the
     `ViewerDataType` items. Keeps the build-time missing-file error for every
     type; couples the vcxproj to the text layout `GenerateDataTypesHeader`
     writes, so a layout change there silently empties the list unless the
     target also fails on zero items.
   - B. Delete line 382 and line 383, keeping line 381's `Data.h`,
     `DataTypes.h`, and `TuningConstants.h` check. Smallest change; a missing
     type header still fails the build through `Data.h`, while a missing
     `.pack` or `.manifest` moves from a build error to the launch-time refusal
     in `AddDataSet`.
   - C. Keep the copy. Rejects this Plan; only worth choosing if the user wants
     the build-time error and rejects A's coupling.
   - Recommendation: B, for the reasons in `## Design`.

## Critical files

- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`
  (target `PrepareModelViewerData`, lines 380-385)
- `DataPacker/Source/Main.cpp` (`kpDataTypes`, `GenerateDataTypesHeader`,
  `GenerateDataHeader`; read only)
- `Projects/ModelViewer/Source/Main.cpp` (`AddDataSet`; read only)

## In scope

- The `ViewerDataType` and per-type `RequiredViewerData` items in
  `PrepareModelViewerData` in `ModelViewer.vcxproj`, changed per the user's
  answer to `## Unresolved decisions`.
- If the answer is C, no file change; record the decision and complete the
  Plan.

## Out of scope

- Any change to `kpDataTypes`, the generated headers, or what DataPacker emits.
- ModelViewer runtime data-set listing (`AddDataSet`) and startup behavior.
- The other `PrepareModelViewerData` steps (Shared data publish identity check,
  `ModelViewerDataRoot.h` generation) and `ValidateDataBuildProperties`.
- `Projects/ModelViewer/AGENTS.md` unless the edit makes a statement there
  false.

## Acceptance criteria

1. `ModelViewer.vcxproj` holds no hand-written list of data-type names
   (options A or B).
2. `/compile -Target ModelViewer` succeeds against current data in both Debug
   and Release.
3. With one type's `.pack` temporarily renamed in a scratch copy of the data
   directory, the failure the chosen option promises appears: a build error
   naming the file (A), or the `AddDataSet` "not listed" warning at launch (B).

## Notes

- `Projects/ModelViewer/AGENTS.md` `## Build and data ownership` describes the
  data properties `/compile` writes; it does not list the data types, so it is
  expected to need no edit.
