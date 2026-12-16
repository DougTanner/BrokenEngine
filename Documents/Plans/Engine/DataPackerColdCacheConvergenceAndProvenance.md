<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T23:12:48.032Z","dependsOn":[],"tier":3} -->
# DataPacker Cold-Cache Convergence and C++ Cache Provenance

## Context

The primary AgentTools bootstrap (`.agents/scripts/Bootstrap-AgentTools.ps1`)
brackets each game's Shared-data `DataPacker.exe` run with a Win32 overlapped
`ReadDirectoryChangesW` watcher (`BrokenEngine.DataInputWatcher`) and runs
`Clear-BootstrapDataPackerCache`
(`.agents/scripts/Bootstrap-AgentTools.ps1:314-393`) whenever a post-export
check fails. During review of that bootstrap guard, an attempt to keep
`ExportScene` chunks warm via PowerShell targeted-leaf cache invalidation was
cleanly backed out to broad-only non-`Gaea` cache invalidation (with zero
targeted-leaf, scene-URI, or staging logic remaining in
`Bootstrap-AgentTools.ps1`), deferring two coupled capabilities to DataPacker
C++:

1. **Cold-cache and post-failure bootstrap convergence without manual warm-up**:
   Because `Clear-BootstrapDataPackerCache` removes `InputFingerprints.cache`
   and all non-`Gaea` `.chunk` and `.meta` entries on any post-export check
   failure, a brand-new cold cache or a refresh following broad invalidation
   enters `ExportJob::CheckDirty`
   (`DataPacker/Source/ExportJobs/ExportJob.cpp:151-156`) with
   `<scene>.v*.chunk` absent. `ExportScene::CheckDirty`
   (`DataPacker/Source/ExportJobs/ExportScene.cpp:58,74-79`) then
   unconditionally sets `mbNeedsPreExport = true`, forcing `PreExport()`
   (`ExportScene.cpp:502,508-528`) to re-run `ProcessTextures()`
   (`ExportScene.cpp:530-632`, staging `.TextureStage.<id>.<idx>.tmp` via
   `ExportScene::GetTextureIntermediateStagePath` at `ExportScene.cpp:453-459`
   and `.TextureSaveStage.<seq>.tmp` via `WriteStagedIntermediate` in
   `DataPacker/Source/ExportJobs/Texture/Texture.cpp:879-903`), rewrite
   `<scene>.MODEL` in place (`ExportScene::WriteModelFile`,
   `ExportScene.cpp:780-800`), and write `<scene>.PreExport.tmp` ->
   `<scene>.PreExport` via `ExportJob::WriteMarkerFile`
   (`ExportJob.cpp:67-76`, called from `ExportScene::UpdateCacheMetadata` at
   `ExportScene.cpp:1029`). Similarly, when IBL `.meta` files are absent and
   source timestamps are newer than outputs, `ExportCubemapIbl`
   (`DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp:94-133,432-456`) rewrites
   tracked cubemap intermediates via `WriteStagedIntermediate`. Likewise, for
   tracked Blender-authored scenes such as `MolniaAnimated.fbx` (under
   `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/`) and its
   committed sibling `MolniaAnimated.fbx.glb`, `ExportScene::ExportScene`
   (`ExportScene.cpp:25-26`) maps the job to `<source>.glb` while
   `ExportScene::Handles` (`ExportScene.cpp:45-52`) suppresses standalone `.glb`
   discovery. A genuinely empty cache lacks the cache-resident `.blender` marker
   (`ExportScene::GetBlenderExportMarkerPath`, `ExportScene.cpp:352-358`), so
   `BlenderExportDirty` (`DataPacker/Source/BlenderExport.cpp:194-197`) returns
   `true` and `ExportScene::Export` (`ExportScene.cpp:463-475`) runs
   `ExportBlenderScene` before `PreExport` reuse. `ExportBlenderScene`
   (`BlenderExport.cpp:253-296`) writes `.blender-stage` and
   `.blender-dependencies` beside the tracked `.glb`, validates the stage and
   removes `<scene>.PreExport` via `rInvalidate()`, replaces the tracked `.glb`
   in place with `MoveFileExW`, and returns the marker data
   (`BlenderExport.cpp:287-296`), while its caller `ExportScene::Export`
   (`ExportScene.cpp:473-474`) writes the `.blender` marker and sets
   `mbNeedsPreExport = true`. All of those tracked
   writes under `Engine/Data/` and `Projects/<Name>/Data/` trip
   `BrokenEngine.DataInputWatcher`, leaving `SharedDataStamp.txt` unwritten and
   triggering broad invalidation again until one non-bootstrap `DataPacker.exe`
   run (such as a manual primary build or a Local worktree build sharing
   `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<Project>`) warms the cache.
2. **DataPacker C++ cache provenance and TOCTOU elimination**:
   Reconstructing DataPacker's asset dependency graph in PowerShell to preserve
   warm scene chunks proved unsound across glTF/tinygltf `dlib::urldecode`
   `'+'`-to-space decoding (`ExportScene.cpp:220`,
   `ThirdParty/tinygltf/attic/tiny_gltf.h:2462-2489`), arbitrary external
   `images[].uri` / `buffers[].uri` paths (`ExportScene.cpp:110-167,217-226`),
   committed non-glTF authored scenes such as `MolniaAnimated.fbx`, recursive
   `Shaders/**/*.h` includes
   (`DataPacker/Source/ExportJobs/ExportShader.cpp:152-186`), and symlinks.
   More fundamentally, `ExportScene` has an internal
   time-of-check-to-time-of-use (TOCTOU) window that no external filesystem
   watcher can distinguish from a benign cold-cache write:
   - `ExportScene::Export` (`ExportScene.cpp:502-505`) runs `PreExport()` ->
     `WriteModelFile()` (`ExportScene.cpp:526,780-800`), closes `<scene>.MODEL`
     on disk (`ExportScene.cpp:799`), and then calls `MainExport()`
     (`ExportScene.cpp:505`).
   - `MainExport()` re-opens `<scene>.MODEL` (`ExportScene.cpp:807-818,861`)
     and `ReadMaterialInfosFromModel()` (`ExportScene.cpp:886-913`) copies
     `puiIndexStarts` (`ExportScene.cpp:835,861,906`) and `rMaterialInfos`
     (`ExportScene.cpp:859-861,910`, also copied into animation payloads in
     `WriteAnimationSection` at `ExportScene.cpp:993`) directly into
     `mHeaderAndData`.
   - `ExportJob::RunExport()` writes `mHeaderAndData` to
     `<scene>.v<ver>.<key>.chunk` (`ExportJob.cpp:273-278`) and only afterward
     calls `UpdateCacheMetadata()` (`ExportJob.cpp:280` ->
     `ExportScene.cpp:1023-1031`), which hashes `<scene>.MODEL` into
     `<scene>.PreExport` and `.meta.pre-export`, then writes `.meta` with the
     pre-export `inputFingerprint` captured at `ExportJob.cpp:246` (which hashes
     only the glTF and external URIs, `ExportScene.cpp:215-227`).
   - A concurrent edit to `<scene>.MODEL` between `WriteModelFile` (`line 799`)
     and `MainExport` (`line 906`) reverted before `UpdateCacheMetadata`
     (`line 1023`) therefore writes a poisoned `<scene>.v*.chunk` alongside
     clean `.meta`, `.PreExport`, `.meta.pre-export`, and Git `HEAD` bytes,
     while emitting the exact same `ReadDirectoryChangesW` path set as a benign
     cold-cache `PreExport()` run.
   - The same fingerprint-before-consume pattern also exists across
     `ExportJob::RunExport()` (`ExportJob.cpp:246-249,281`), which captures
     `GetInputFingerprint()` before virtual `Export()` dispatch while concrete
     jobs and helpers independently open and read source files:
     `ExportRaw::Export`
     (`DataPacker/Source/ExportJobs/ExportRaw.cpp:21-48`),
     `ExportAudio::Export` (`ExportAudio.cpp:10-17`), `ExportModel::Export`
     (`ExportModel.cpp:75-160`), `ExportTexture::Export`
     (`ExportTexture.cpp:82,164-380`, using `Texture/Texture.cpp:125,741`),
     `ExportIsland` (`ExportIsland.cpp:943-959` fingerprinting before
     `ReadProcessedMesh` at `:531`, `DecodeIslandTextureMip2` at `:656`,
     `ExportIslandData`/`Export` at `:750-820,1083-1100`, and
     `Island/BakeIslandIntermediates.cpp:303-307` parsing
     `BakedDimensions.json`), `ExportScene` decoders
     (`Scene/GltfSceneDecoder.cpp:169`, `Scene/AssimpSceneDecoder.cpp:23-35`
     and `LoadAssimpImage` calling `stbi_load` at `:103-107`),
     `ExportShader::GetInputFingerprint()` (`ExportShader.cpp:164-202`) before
     `ExportShader::PreprocessShader()` (`ExportShader.cpp:135-157`),
     `ExportCubemapIbl.cpp:87,333,432-456` (`GetCubemapFingerprint` before
     `LoadCubemapSourceImage`, where `cmft::imageLoadStb` independently opens
     PNG/JPEG cubemap faces), and `BlenderExport.cpp:251-296` (`BlenderRecipe`
     around external Blender execution). `InputFingerprintCache::GetFile()`
     (`DataPacker/Source/InputFingerprint.cpp:235-249`) likewise takes
     `Snapshot` (`line 238`) before `HashFileContents` (`line 245`).

This Plan records the cleanly backed-out cold-cache `ExportScene` convergence
and targeted-leaf preservation capability (originally scoped as the cold-cache
clause of the bootstrap cache-invalidation invariant and targeted-leaf check)
and moves the solution to its owning C++ subsystem in DataPacker.

## Design

Solve cold-cache convergence and consumed-input cache provenance inside
DataPacker C++ rather than adding dependency-graph heuristics back to
`.agents/scripts/Bootstrap-AgentTools.ps1`. The architectural choices are
pre-staged in `## Unresolved decisions`; the author's recommended design pairs
decision 1(a) with decision 2(a):

1. **Avoid spurious `Data/` writes on cold-cache or post-invalidation runs**:
   - In `ExportScene` and `BlenderExport`, keep generated tracked outputs in
     `Data/` untouched when they are already valid and byte-identical for the
     current source inputs. When `<scene>.v*.chunk` or the cache-resident
     `.blender` marker is absent (cold or invalidated cache), allow
     `ExportScene::CheckDirty` and `BlenderExportDirty` to verify whether
     tracked `<source>.glb` (such as `MolniaAnimated.fbx.glb`),
     `<scene>.MODEL`, `<scene>.Texture*.BCn`, and `<scene>.PreExport` already
     match the source inputs (by extending `.PreExport` / adding a tracked
     source-and-output-bound freshness digest), skipping `ExportBlenderScene()`
     and `PreExport()` when they match. Whenever `ExportBlenderScene()`,
     `PreExport()`, `WriteMarkerFile()`, or `ExportCubemapIbl` does generate
     bytes, stage `.blender-stage`, `.blender-dependencies`, texture/model
     stages, and marker bytes into memory or
     `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<Project>` and skip writing
     into `Engine/Data/` or `Projects/<Name>/Data/` (and skip invalidating
     tracked `.PreExport`) when the target file already holds identical bytes.
     When decision 1(a) is chosen, perform a one-time tracked marker migration
     under `Engine/Data/` and `Projects/<Name>/Data/` (updating tracked
     `*.PreExport` markers such as `MolniaAnimated.fbx.glb.PreExport`, which
     currently record only output hashes and `version`, to carry source-bound
     freshness evidence) before running cold/empty-cache convergence checks.
   - Because clean cold-cache and post-invalidation refreshes then produce zero
     filesystem mutations under tracked `Data/`, `BrokenEngine.DataInputWatcher`
     reports zero paths and the bootstrap stamps `SharedDataStamp.txt` without
     needing a manual non-bootstrap `DataPacker.exe` warm-up run.
2. **Eliminate `.MODEL` re-read poisoning and close TOCTOU cache-keying
   windows in DataPacker C++**:
   - In `ExportScene::Export` / `PreExport` / `MainExport`, pass
     `materialIndexPositions` and `materialInfos` directly in memory from
     `PreExport()` to `MainExport()` whenever `PreExport()` ran (and when
     `MainExport()` reads an existing `<scene>.MODEL` on a main-only export,
     bind the `.MODEL` bytes read into the scene chunk to the content digest
     recorded in `.PreExport` / `.meta`).
   - Close the fingerprint-before-consume TOCTOU windows across `ExportJob`,
     all file readers across `DataPacker/Source/ExportJobs/` (including helpers
     under `ExportJobs/Island/`, `ExportJobs/Scene/`, and
     `ExportJobs/Texture/`), `ExportCubemapIbl`, `BlenderExport`, and
     `InputFingerprintCache::GetFile` through an enforceable shared
     consumed-byte reader/hashing path in `ExportJob` / `SourceReadValidation` /
     `InputFingerprint`: route `ExportRaw::Export`, `ExportAudio::Export`,
     `ExportModel::Export`, `ExportTexture::Export` (and `Texture` image/KTX
     loaders), `ExportIsland` (`ReadProcessedMesh`, `DecodeIslandTextureMip2`,
     `ExportIslandData`, and `Island/BakeIslandIntermediates.cpp`),
     `ExportScene` (`GltfSceneDecoder` and `AssimpSceneDecoder`, including
     `LoadAssimpImage`), `ExportShader`, `ExportCubemapIbl` (including
     `LoadCubemapSourceImage`), and `BlenderExport` through read-once buffer
     hashing, hash-as-read, or verified immutable staged inputs (for external
     decoders/tools such as `cmft`, `glslc`, and Blender) so
     `ExportJob::RunExport` and pre-passes commit `.meta` provenance derived
     from or verified against the exact bytes actually consumed (never
     post-consumption re-reads), bind `InputFingerprintCache::GetFile` entries
     to a snapshot verified across the hashed read, and refuse to commit `.meta`
     or `InputFingerprints.cache` entries on mismatch.
3. **Sync bootstrap documentation and warnings**:
   - Once DataPacker C++ delivers cold-cache convergence (and, under decision
     2(a), consumed-input cache provenance), update the cold-cache / warm-up
     guidance in `.agents/skills/compile/references/runtime-data-mode.md` and
     the post-export warning text (and broad invalidation scope if warranted
     under decision 2) in `.agents/scripts/Bootstrap-AgentTools.ps1`, keeping
     `DataPacker/Source/ExportJobs/AGENTS.md` and `DataPacker/Source/AGENTS.md`
     aligned with the new cache-provenance contract.

## Unresolved decisions

1. **Cold-cache convergence strategy for tracked intermediates**:
   - **(a) Source-aware `.PreExport` and Blender conversion reuse +
     skip-if-identical-bytes staging**:
     Bind `.PreExport` (and a tracked Blender conversion freshness digest for
     `<source>.glb`) to both source inputs and generated outputs so a cold
     cache with intact tracked `<source>.glb`, `.MODEL`, and texture
     intermediates skips both `ExportBlenderScene()` and `PreExport()`
     entirely, and stage `.blender-stage`, `.blender-dependencies`, and any
     generated intermediate or marker bytes outside `Data/` (or in memory) so
     identical outputs perform zero writes in `Data/`.
     - *Pros*: Fast cold-cache refresh (no redundant Blender launch, BCn
       texture re-encoding, or mesh optimization), zero `Data/` filesystem
       notifications when tracked intermediates and converted `.glb` files are
       current, and no PowerShell dependency-graph code.
     - *Cons*: Changes `.PreExport` / tracked conversion freshness marker
       content/version and requires a one-time migration of tracked
       `*.PreExport` markers under `Engine/Data/` and `Projects/<Name>/Data/`
       (such as `MolniaAnimated.fbx.glb.PreExport`) before empty-cache
       convergence checks run (plus warm-cache metadata seeding per
       `DataPacker/Source/AGENTS.md`).
   - **(b) Keep cold-cache `ExportBlenderScene()` and `PreExport()` runs, but
     stage outside `Data/` and skip publishing byte-identical files**:
     Re-run `ExportBlenderScene()` when the `.blender` marker is absent and
     `PreExport()` when `<scene>.v*.chunk` is absent, write `.blender-stage`,
     `.blender-dependencies`, and candidate outputs into memory or the cache
     directory, and touch tracked `Data/` (including `.PreExport` invalidation)
     only when bytes differ from the existing file on disk.
     - *Pros*: Keeps `.PreExport` marker semantics unchanged and still
       eliminates spurious `Data/` writes when regenerated bytes are identical.
     - *Cons*: Launches Blender and re-encodes BCn textures and optimizes
       meshes on every cold cache or post-invalidation refresh, making recovery
       slow; requires Blender GLB re-emission to be byte-identical to avoid
       spurious rewrites; cross-volume moves from `%LOCALAPPDATA%` to the repo
       still require a same-volume stage when bytes genuinely differ.
   - **Recommendation**: (a), because reusing current converted `.glb` and
     scene intermediates with skip-if-identical-bytes writes avoids launching
     Blender or rewriting tracked scene intermediates so the refresh can
     converge with zero spurious `Data/` churn and no manual warm-up, while
     missing chunks across asset types still regenerate on a cold cache.
2. **Scope of C++ consumed-input TOCTOU cache provenance**:
   - **(a) Full DataPacker C++ provenance across all export jobs,
     `BlenderExport`, `ExportCubemapIbl`, and `InputFingerprintCache`**:
     Pass `.MODEL` material tables in memory from `PreExport()` to
     `MainExport()`, route every file reader across
     `DataPacker/Source/ExportJobs/` (`ExportRaw`, `ExportAudio`, `ExportModel`,
     `ExportTexture` + `ExportJobs/Texture/` loaders, `ExportIsland` +
     `ExportJobs/Island/` helpers such as `ReadProcessedMesh`,
     `DecodeIslandTextureMip2`, and `BakeIslandIntermediates.cpp`,
     `ExportScene` + `ExportJobs/Scene/` decoders including `LoadAssimpImage`,
     `ExportShader`, and `ExportCubemapIbl` including `LoadCubemapSourceImage`)
     and `BlenderExport` through a shared read-once / hash-as-read consumed-byte
     provenance path or verified immutable staged inputs enforced by
     `ExportJob::RunExport` and pre-passes (never a post-consumption re-read
     digest), validate `InputFingerprintCache::GetFile` snapshots across the
     hashed read, and fail or refuse to cache any job whose consumed bytes
     disagree with its recorded fingerprint.
     - *Pros*: Removes cache-poisoning TOCTOU root causes for every DataPacker
       caller (bootstrap, Local worktree, and manual primary runs), and removes
       the need for script-side cache workarounds.
     - *Cons*: Larger C++ surface across `ExportJob`, all concrete export-job
       readers, `BlenderExport`, `ExportCubemapIbl`, and
       `InputFingerprintCache`.
   - **(b) Narrow fix: `ExportScene` `.MODEL` in-memory handoff + cold-cache
     convergence only**:
     Keep `Bootstrap-AgentTools.ps1`'s broad non-`Gaea` cache invalidation as
     the sole guard against concurrent edit-and-revert TOCTOU poisoning for
     other jobs, and modify only `ExportScene`, `BlenderExport`, and
     intermediate writers as needed for cold-cache convergence.
     - *Pros*: Smaller C++ diff.
     - *Cons*: Leaves fingerprint-before-consume TOCTOU windows open across
       `ExportJob`, independent export-job source readers, `BlenderExport`,
       `ExportCubemapIbl`, `ExportShader`, and `InputFingerprintCache` for
       non-bootstrap runs and keeps broad non-`Gaea` invalidation necessary
       after any bootstrap failure.
   - **Recommendation**: (a), because removing the root cause inside DataPacker
     C++ protects every build mode uniformly without retaining coarse
     script-side invalidation heuristics.

## Critical files

- `DataPacker/Source/BlenderExport.h`
- `DataPacker/Source/BlenderExport.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.h`
- `DataPacker/Source/ExportJobs/ExportScene.cpp`
- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/Scene/AssimpSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/ExportJob.h`
- `DataPacker/Source/ExportJobs/ExportJob.cpp`
- `DataPacker/Source/ExportJobs/SourceReadValidation.h`
- `DataPacker/Source/ExportJobs/ExportRaw.cpp`
- `DataPacker/Source/ExportJobs/ExportAudio.cpp`
- `DataPacker/Source/ExportJobs/ExportModel.cpp`
- `DataPacker/Source/ExportJobs/ExportTexture.cpp`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp`
- `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`
- `DataPacker/Source/ExportJobs/ExportShader.cpp`
- `DataPacker/Source/ExportJobs/Texture/Texture.cpp`
- `DataPacker/Source/InputFingerprint.h`
- `DataPacker/Source/InputFingerprint.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- `DataPacker/Source/AGENTS.md`
- `.agents/scripts/Bootstrap-AgentTools.ps1`
- `.agents/skills/compile/references/runtime-data-mode.md`
- Tracked `*.PreExport` markers under `Engine/Data/` and `Projects/<Name>/Data/`
  (e.g., `MolniaAnimated.fbx.glb.PreExport` under
  `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/`, under decision
  1(a) one-time migration)

## In scope

- `DataPacker/Source/BlenderExport.{h,cpp}`: `BlenderExportDirty`
  (`lines 190-247`), `ExportBlenderScene` (`lines 249-305`), `BlenderRecipe`,
  and `BlenderDependency` for cold-cache conversion freshness checks,
  non-`Data/` `.blender-stage` / `.blender-dependencies` staging,
  skip-if-identical `<source>.glb` publication, and consumed-input provenance
  (under decision 2(a)).
- `DataPacker/Source/ExportJobs/ExportScene.{h,cpp}`: `CheckDirty`
  (`lines 56-90`, including the Blender freshness gate at `lines 61-66`),
  `GetBlenderExportMarkerPath` (`lines 352-358`), `Export` (including the
  Blender conversion gate at `lines 463-475`), `PreExport`, `ProcessTextures`,
  `WriteModelFile`, `MainExport`, `ReadMaterialInfosFromModel`,
  `GetPreExportFingerprint`, `UpdateCacheMetadata`, and non-`Data/` staging /
  skip-if-identical behavior for tracked scene intermediates and `.PreExport`,
  plus consumed-byte reader wiring in
  `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp` (`line 169`),
  `DataPacker/Source/ExportJobs/Scene/AssimpSceneDecoder.cpp`
  (`SceneIOSystem::Open` at `lines 23-35` and `LoadAssimpImage` calling
  `stbi_load` at `lines 103-107`), and any other scene file-reading helper under
  `DataPacker/Source/ExportJobs/Scene/` (under decision 2(a)).
- Tracked marker migration under `Engine/Data/` and `Projects/<Name>/Data/`
  (under decision 1(a)): one-time update of tracked `*.PreExport` markers (such
  as `MolniaAnimated.fbx.glb.PreExport` under
  `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/`) and any tracked
  conversion freshness markers so they carry source-bound freshness evidence
  before running the cold/empty-cache acceptance checks.
- `DataPacker/Source/ExportJobs/ExportJob.{h,cpp}` and
  `DataPacker/Source/ExportJobs/SourceReadValidation.h`: `WriteMarkerFile`,
  a shared consumed-byte reader / hash-as-read provenance contract, and
  `RunExport` (`lines 246-282`) consumed-input provenance enforcement (under
  decision 2(a)).
- All file readers across `DataPacker/Source/ExportJobs/` (including helpers
  under `ExportJobs/Island/`, `ExportJobs/Scene/`, and `ExportJobs/Texture/`)
  and `DataPacker/Source/BlenderExport.{h,cpp}` wired to the shared
  consumed-byte provenance path (read-once consumed-byte loading, hash-as-read,
  or verified immutable staged inputs, under decision 2(a)):
  - `DataPacker/Source/ExportJobs/ExportRaw.cpp`: `ExportRaw::Export`
    (`lines 21-48`).
  - `DataPacker/Source/ExportJobs/ExportAudio.cpp`: `ExportAudio::Export`
    (`lines 10-17`).
  - `DataPacker/Source/ExportJobs/ExportModel.cpp`: `ExportModel::Export`
    (`lines 75-160`).
  - `DataPacker/Source/ExportJobs/ExportTexture.cpp` and
    `DataPacker/Source/ExportJobs/Texture/`: `ExportTexture::Export`
    (`line 82`) and its `ProcessKtxCubemap`, `ProcessRawTexture`,
    `ProcessLiveCubemap`, `ProcessArrayTexture`, and `ProcessRegularTexture`
    readers (`lines 164-380`), plus image/KTX loaders (`lines 125, 741`) in
    `Texture/Texture.cpp` and any other texture file-reading helper under
    `ExportJobs/Texture/`.
  - `DataPacker/Source/ExportJobs/ExportIsland.cpp` and
    `DataPacker/Source/ExportJobs/Island/`: `ExportIsland::Export`
    (`line 1083`), `ExportIslandData` (`lines 750-820, 1100`),
    `ReadProcessedMesh` (`line 531`), `DecodeIslandTextureMip2` (`line 656`),
    `ExportIsland::GetInputFingerprint` (`lines 943-959`),
    `Island/BakeIslandIntermediates.cpp` (`ReadBakedDimensions`,
    `lines 303-307`), and any other island file-reading helper under
    `ExportJobs/Island/`.
- `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`: `GetCubemapFingerprint`
  (`line 87`), `IsOutputCurrent`, `LoadCubemapSourceImage` (`lines 300-343`,
  including `cmft::imageLoadStb` opening PNG/JPEG cubemap faces at `line 333`,
  via read-once consumed-byte loading or verified immutable staged inputs), and
  `RunIblCubemapPass` (`line 388`, loop body at `lines 432-456`) for cold-cache
  unchanged-byte handling and consumed-input provenance (under decision 2(a)).
- `DataPacker/Source/ExportJobs/ExportShader.cpp`: `PreprocessShader` /
  `GetInputFingerprint` consumed-input provenance verification (under
  decision 2(a)).
- `DataPacker/Source/ExportJobs/Texture/Texture.cpp`: `WriteStagedIntermediate`
  (`lines 879-903`) skip-if-identical / non-`Data/` staging support when bytes
  are unchanged.
- `DataPacker/Source/InputFingerprint.{h,cpp}`: `InputFingerprintCache::GetFile`
  (`lines 235-249`) post-hash snapshot validation and consumed-byte hashing
  support so a mid-read edit cannot bind stale metadata to new hashes (under
  decision 2(a)).
- `.agents/scripts/Bootstrap-AgentTools.ps1`: update post-export warning text
  and `Clear-BootstrapDataPackerCache` only as needed to match the resolved
  decisions (without reintroducing PowerShell asset-dependency parsing).
- `DataPacker/Source/ExportJobs/AGENTS.md`, `DataPacker/Source/AGENTS.md`, and
  `.agents/skills/compile/references/runtime-data-mode.md`: document the
  updated cold-cache convergence and cache-provenance contract.

## Out of scope

- Reintroducing PowerShell glTF/Assimp/Blender/shader dependency-graph parsing
  into `.agents/scripts/Bootstrap-AgentTools.ps1`.
- Changing packed runtime chunk/payload formats, `Common/DataFile.h`,
  `SharedDataStamp.txt` format, `SharedDataPublish.txt`, or `Gaea/` baking.
- Changing `BrokenEngine.DataInputWatcher` Win32 `ReadDirectoryChangesW`
  collection, pre-export dirty-skip, or `ModelViewer` prebuild gating.
- Transient discovery-fingerprint keying in `ExportJob::RunExport` (tracked
  separately).

## Risk triggers and invariants

- **Tier 3**:
  1. Changes span independently owned subsystems (`DataPacker/Source/` C++
     pipeline and `.agents/scripts/Bootstrap-AgentTools.ps1` +
     `runtime-data-mode.md` bootstrap coordination).
  2. Build/bootstrap coordination that can block other sessions (touches
     `Bootstrap-AgentTools.ps1` under `AgentToolsBootstrap` ->
     `BrokenEngineDataPacker` mutex ordering and shared `%LOCALAPPDATA%`
     DataPacker cache metadata).
  3. Serialization/cache-metadata layout and multi-threaded export workers
     (`std::async` jobs sharing `InputFingerprintCache` under `mMutex` and
     `Texture::sEncodeMutex`).
- **Invariants**:
  - Packed `.pack`/`.manifest` bytes and runtime chunk headers stay identical
    for unchanged inputs; no determinism/CRC, wire, save/replay, or shader
    runtime format changes.
  - On a cold cache (all non-`Gaea` `.chunk`, `.meta`, `.blender` markers, and
    `InputFingerprints.cache` absent) with clean tracked `Engine/Data/` and
    `Projects/<Name>/Data/`, a `DataPacker.exe` export performs zero writes,
    renames, or `.tmp` / `.blender-stage` / `.blender-dependencies` staging
    creates inside tracked `Data/` directories when tracked converted `.glb`
    files and intermediates are already current.
  - `ExportScene::MainExport` never ships chunk bytes derived from a
    `<scene>.MODEL` mutation that disagrees with the recorded `.PreExport` /
    `.meta` provenance.
  - `<CacheDirectory>\Gaea\` is never modified or deleted by cache invalidation
    or provenance checks.
  - Under decision 2(a), every committed `.meta` entry from `ExportJob` across
    all file readers under `DataPacker/Source/ExportJobs/` (`ExportRaw`,
    `ExportAudio`, `ExportModel`, `ExportTexture` + `ExportJobs/Texture/`,
    `ExportIsland` + `ExportJobs/Island/`, `ExportScene` + `ExportJobs/Scene/`
    including `LoadAssimpImage`, `ExportShader`, and `ExportCubemapIbl`
    including `LoadCubemapSourceImage`) and `BlenderExport` is derived from or
    verified against a hash of the exact bytes actually consumed (read-once
    buffer hashing, hash-as-read, or verified immutable staged inputs, never a
    post-consumption re-read digest), and `InputFingerprintCache::GetFile` never
    commits a cache entry whose hashed read disagrees with its recorded
    snapshot.
  - If any cache-metadata or marker format changes, bump its owning format
    version (keeping zero backward-compatibility parsing) and follow
    `DataPacker/Source/AGENTS.md` regarding warm-cache verification without
    triggering unnecessary full re-exports.

## Acceptance criteria

1. `DataPacker` (`Release|x64`) builds cleanly via `/compile`, and
   `Invoke-StaticChecks.ps1` exits `0`.
2. **Cold-cache and post-invalidation convergence**: After completing any
   one-time tracked marker migration under `Engine/Data/` and
   `Projects/<Name>/Data/` required by decision 1(a), with a clean tracked asset
   tree and an isolated temporary DataPacker cache containing no non-`Gaea`
   `.chunk`/`.meta`/`.blender` files or `InputFingerprints.cache` (preserving
   `Gaea\`), running `DataPacker.exe` under `BrokenEngine.DataInputWatcher`
   produces zero watched-path events under `Engine/Data/` and
   `Projects/<Name>/Data/`, so a post-failure or cold-cache bootstrap refresh
   converges and stamps `SharedDataStamp.txt` without requiring a manual
   non-bootstrap warm-up run.
3. **Genuinely empty-cache FBX/Blender convergence**: After completing the
   one-time tracked marker migration under decision 1(a) (so tracked
   `*.PreExport` markers such as `MolniaAnimated.fbx.glb.PreExport` carry
   source-bound freshness evidence), with a clean tracked
   `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/` holding
   `MolniaAnimated.fbx`, its committed `MolniaAnimated.fbx.glb`, and its
   tracked `.MODEL`, `.Texture*.BCn`, and migrated `.PreExport` intermediates,
   running `DataPacker.exe` against a genuinely empty cache directory (no
   `.blender` marker, no `.chunk`/`.meta`, no `InputFingerprints.cache`) under
   `BrokenEngine.DataInputWatcher` produces zero watched-path events under
   `Projects/BrokenEngineSandbox/Data/Models/MolniaFbx/source/` (no
   `.blender-stage`, `.blender-dependencies`, `.glb` replacement, or
   `.PreExport` deletion/rewrite) and packs the scene cleanly.
4. **True intermediate and Blender conversion regeneration still works**: When
   a source scene (including `MolniaAnimated.fbx`) or IBL input is genuinely
   modified (or a tracked converted `.glb` or intermediate is missing or
   stale), `DataPacker.exe` still converts/regenerates and publishes the
   updated tracked output(s) and packs updated chunks cleanly.
5. **`.MODEL` and consumed-input provenance**: Code inspection (and build)
   verifies that `ExportScene::MainExport` uses in-memory `PreExport` material
   tables (or hashes the consumed `.MODEL` bytes against recorded provenance),
   closing the `.MODEL` edit-and-revert poisoning window; under decision 2(a),
   code inspection also verifies that `ExportJob::RunExport`, all file readers
   across `DataPacker/Source/ExportJobs/` (`ExportRaw`, `ExportAudio`,
   `ExportModel`, `ExportTexture` + `ExportJobs/Texture/` loaders,
   `ExportIsland` including `ReadProcessedMesh`, `DecodeIslandTextureMip2`,
   `ExportIslandData`, and `Island/BakeIslandIntermediates.cpp`, `ExportScene` +
   `ExportJobs/Scene/` decoders including `LoadAssimpImage`, `ExportShader`, and
   `ExportCubemapIbl` including `LoadCubemapSourceImage`), `BlenderExport`, and
   `InputFingerprintCache::GetFile` tie committed provenance to the exact
   consumed bytes (read-once, hash-as-read, or verified immutable staged inputs)
   and refuse to cache mid-read mutated inputs.
6. **Documentation alignment**: `DataPacker/Source/ExportJobs/AGENTS.md`,
   `DataPacker/Source/AGENTS.md`, and
   `.agents/skills/compile/references/runtime-data-mode.md` match the
   implemented behavior.

## Notes

- Records the deferred cold-cache `ExportScene` convergence and cache-provenance
  capability cleanly backed out from `.agents/scripts/Bootstrap-AgentTools.ps1`
  during Review and resolve correctness so the primary bootstrap Shared-data
  refresh guard could land with broad-only non-`Gaea` cache invalidation.
- No runtime `.pack` or `Common/DataFile.h` layout change is expected; bump
  only the owning cache-metadata or `.PreExport` format version if decision
  1(a) or 2(a) alters its format.
