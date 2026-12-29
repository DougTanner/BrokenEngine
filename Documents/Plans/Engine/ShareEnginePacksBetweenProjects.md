<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T00:48:40.644Z","dependsOn":["Documents/Plans/ChangeWorkflow/ShareOneDataSetBetweenProjects.md"],"tier":3} -->
# Share engine packs between projects

## Context

Every game project's `Output\Data` holds its own packed copy of the engine's
assets. The user raised this as possible follow-up work, because the engine has
a lot of large data such as island textures, and chose no design. The gap
predates the change it was raised in and is outside that change's scope. Line
numbers below are at engine commit 120dede62.

Root cause, confirmed in source:

- DataPacker takes one engine root, one project root, and one output directory
  (`Engine/Platforms/VisualStudio2026/Engine.props:73`). Its zero-argument run
  passes the same `Engine/Data` for every project and gives each its own output
  directory (`DataPacker/Source/Main.cpp:1299-1307`).
- `DiscoverExportJobsAndAggregateDirty` collects the jobs of both roots into one
  list (`DataPacker/Source/Main.cpp:346`). `RunExportJobs` derives one manifest,
  pack, and header path per asset type (`:644-665`), and `RunDirtyExport` writes
  that list to one manifest and pack (`:603`, through
  `WriteTemporaryExportFiles`) and one header (`:624`). Engine and project
  chunks therefore mix inside a pack.
- The runtime reads one data directory: `FileManager::ResolveDataDirectory`
  gives `PackChunks` one path (`Engine/Source/File/FileManager.cpp:71-81`), and
  `PackChunks::LoadPackFiles` opens one manifest and pack per type in it.

Measured on 2026-12-28 by comparing the packs of two exported game projects. All
sizes are TestGame's:

| Packs | Result |
|---|---|
| Islands (210880976 bytes), Raw (8439392), Shader (1081088) | Byte-identical, 220401456 bytes together |
| Texture (1571459056 bytes) | Differs; engine share unmeasured |
| Audio, HitShape, Model, Scene | Differ; engine share unmeasured |

TestGame's directory totals 2060906755 bytes, so at least 10.7% of it is the
same engine data. The full benefit is not known until the engine share of the
differing packs is measured.

What is saved is disk space and the copying of packs, including the copy a Local
generation build makes in a worktree. Export time may be saved too: the chunk
cache directory is named for the project
(`DataPacker/Source/FileManager.cpp:489`, with the name from `:453`), so
projects do not reuse each other's exported chunks and each exports the engine's
assets into its own cache. That time is unmeasured, so do not count it as saved
without measuring it.

Two known ways a project reaches engine-sourced output:

- `kfIslandScale` in the project's `Data/TuningConstants.json` sets the scale of
  the Islands export and joins its manifest version
  (`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning`). Two projects
  with different scales cannot share one Islands pack.
- A shader's fingerprint covers the `.h` files of both roots' `Shaders`
  directories, and an engine shader may include a project header
  (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shader Dependencies`).

## Design

1. Measure first, read-only, on existing exports of two game projects. For each
   asset type, sum the chunk sizes in each manifest by the root the chunk came
   from, using the path in its chunk header. Report the engine bytes per type
   and in total, and whether the engine chunks shared by both projects have
   equal content CRCs. Any engine chunk that differs shows another way a project
   reaches engine output; find its cause before going on.
2. Present the measurement and `## Unresolved decisions` to the user. Edit no
   tracked file before the user answers.
3. Implement the chosen option within `## In scope`, or complete this Plan with
   no change when the user decides the saving is not worth it.

## Unresolved decisions

### Which design, if any

- **Two data directories.** DataPacker writes engine packs to one engine
  directory and project packs to the project's own; the runtime opens both.
  Removes all the duplication that does not depend on the project. It touches
  the most: DataPacker's roots and headers, runtime loading, build properties,
  the stamp, and every tool that takes one data directory.
- **Share only whole packs that hold no project input.** Pack contents stay as
  they are, and an all-engine pack is stored once. Much smaller, but it saves
  only what the table above calls byte-identical, and a project that adds one
  asset of that type loses the sharing.
- **No change.** Costs nothing and keeps the duplication.

Recommendation: two data directories if the measurement shows that a large part
of Texture.pack is engine data; otherwise no change, because the proven saving
alone is small beside the cost of either design.

### Where project-dependent engine output goes

- Keep Islands and Shader output with the project. Simple and always correct,
  but it leaves the island data duplicated.
- Store the engine copy per distinct input, such as one Islands pack per
  `kfIslandScale`. Shares more, and adds a key that every reader must resolve.

Recommendation: keep Shader output with the project, since it is small. Decide
Islands from the scales the projects use at that time.

### What the engine packs' stamp records

If engine packs become a separate directory, they depend on engine inputs only,
so their data stamp could name only the engine commit, and a project data change
would then need a Local copy of just the project's packs. The alternative is one
stamp for both directories, which is simpler but keeps the engine packs tied to
each project's refresh. Recommendation: a separate engine stamp, provided step 1
finds no other project input in those packs.

## Critical files

- `DataPacker/Source/Main.cpp`
- `DataPacker/Source/FileManager.cpp` and `FileManager.h`
- `Engine/Source/File/FileManager.cpp`
- `Engine/Source/File/PackChunks.cpp` and `PackChunks.h`
- `Engine/Platforms/VisualStudio2026/Engine.props`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/scripts/Bootstrap-AgentTools.ps1`
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1` and
  `Invoke-CompileBuild.ps1`
- `.agents/skills/compile/references/runtime-data-mode.md`

## In scope

Before the user answers: the measurement only, with no tracked edit. After the
answer, only what the chosen option needs from this list:

- DataPacker: `DiscoverExportJobsAndAggregateDirty`,
  `SortAndCheckDuplicateExportJobs`, `RunExportJobs`, `WriteCrcHeader`,
  `GenerateDataHeader`, `GetPublishIdentityPath`, `MaterializeData`, the
  zero-argument run in `RunCommand`, and `FileManager`'s input and output
  directory setup with its linked-worktree output check.
- Runtime: `FileManager::ResolveDataDirectory`, `PackChunks::LoadPackFiles`,
  `PackChunks::GetDataFilePath`, `PackChunks::VerifyManifests`, and their
  callers, ModelViewer's project switch included.
- The data directory properties and generated-header include paths in
  `Engine.props` and the project files that list generated headers.
- The Shared-data stamp, publish identity, change check, refresh, and build
  records, and the `/compile` and `/agent-harness` code that passes or checks one
  data directory.
- The `AGENTS.md` and skill text that states where packed data is.

## Out of scope

- One project using another project's whole data set, which the prerequisite
  Plan owns.
- A project replacing or overriding an engine asset. Relative paths stay unique
  across both roots, as `SortAndCheckDuplicateExportJobs` requires today.
- Changing which assets are packed, or their encoding, compression, or payload
  layout.
- The chunk cache and the Gaea bake.
- Reading data directories in the old arrangement.

## Risk triggers and invariants

Tier 3: build and bootstrap coordination that can block other sessions, and,
depending on the option, packed data arrangement and the handshake's pack
integrity token.

- Every chunk keeps its path CRC and content, so generated constants keep their
  names and values.
- Chunk CRCs stay unique across everything one process loads, and generated
  header names stay unique per project.
- Client and server derive the pack integrity token the same way. It folds the
  Islands, Model, and HitShape chunk tables
  (`Engine/Source/File/PackChunks.cpp` `PackChunks::LoadPackFiles`), so
  splitting a table changes the token; client and server must change together.
- Packs from different DataPacker runs can name a chunk that is absent, and
  nothing checks this when they open (`Engine/Source/File/AGENTS.md`
  `## Packed Assets`). Engine and project packs published separately must not be
  combined when they do not match.
- A build never compiles against one set of packs and runs with another, and
  never uses Shared data when one of its data inputs differs from the stamp.
- Simulation results, saves, and replays do not change.

## Acceptance criteria

1. The engine share of every pack is reported for two game projects, and the
   user's answer to each unresolved decision is recorded before any edit.
2. If the user chooses no change, no tracked file other than this Plan changes.

If the user chooses a design:

3. After exporting two game projects, each engine chunk the chosen design shares
   exists in one pack on disk, and the measured saving matches step 1.
4. For each project, the set of chunk path CRCs and content CRCs it loads equals
   the set before the change.
5. TestGame client and server and ModelViewer build in Shared and Local mode
   through `/compile`; the client connects to the server and passes the
   handshake.
6. Changing only a project's data does not rewrite the shared engine packs, and
   changing an engine asset updates them for every project.
7. Two projects with different `kfIslandScale` values each load islands exported
   at their own scale.

## Notes

- The prerequisite Plan changes how a project's data directory is found, at many
  of the same sites. Read the landed form before designing.
- A private game project may serve as the second project for measurement. Keep
  its name, sizes, and contents out of this Plan and the engine commit.
