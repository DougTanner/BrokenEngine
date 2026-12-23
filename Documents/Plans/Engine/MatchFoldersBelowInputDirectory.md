<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:09:25.779Z","dependsOn":[],"tier":2} -->
# Match DataPacker Folder Rules Only Below the Input Directory

## Context

DataPacker decides which files it packs by looking for folder names in their
paths. Two of these tests compare every component of the absolute path, so a
folder above the checkout can change what is packed:

- `ExportRaw::Handles` (`DataPacker/Source/ExportJobs/ExportRaw.cpp:10-16`)
  accepts a file when any component is `Raw`.
- `ExportScene::Handles` (`DataPacker/Source/ExportJobs/ExportScene.cpp:36-44`)
  rejects a scene when any component is `Intermediates`.

### Root cause

Found by reading the code; no run has shown it. `FileManager` makes both input
directories canonical and absolute (`DataPacker/Source/FileManager.cpp:446-447`),
and discovery passes `Handles` the entries found below them
(`DataPacker/Source/Main.cpp:374-378`). Both loops therefore also visit the
folders above the input directory:

- In a checkout below a folder named `Raw`, every regular file in both input
  directories becomes a raw asset. A file that another job type also packs then
  registers its generated constant twice, which fails the `ASSERT` in
  `RegisterGeneratedCrcNames` (`DataPacker/Source/Main.cpp:149-161`).
- In a checkout below a folder named `Intermediates`, no scene is found, so the
  scene pack and its generated constants are empty.

Neither happens in a checkout without such a parent folder.

The `Intermediates` rule also has no remaining purpose. It exists to skip Gaea's
`Mesh.gltf`, but Gaea now writes below `FileManager::mGaeaCacheDirectory` in the
user's local application data (`DataPacker/Source/FileManager.cpp:492`,
`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp:311`), outside
both input directories. No input directory holds an `Intermediates` folder.

The leftover came from the review of a change to `ExportTexture::Handles`, which
found the same mistake in a proposed `Models` folder test. Both sites here are
older than that change and were outside its scope.

## Design

These choices are the author's recommendations:

1. In `ExportScene::Handles`, delete the `Intermediates` loop and its comment.
   Limiting it to the input directory would keep a rule that matches nothing.
2. In `ExportRaw::Handles`, accept a regular file only when a folder named `Raw`
   lies between it and its input directory. Walk from the entry's
   `parent_path()` upwards, compare each `filename()` exactly, and stop at a
   folder that is one of `gpFileManager->mpInputDirectories`.
3. `ExportTexture::Handles` uses the same walk for its `Models` rule. Move the
   walk into one protected static function of `ExportJob` that takes the entry
   path and the folder name, and call it from both, because the raw rule would
   otherwise be a second copy. If `ExportTexture::Handles` has no such walk when
   this Plan is claimed, write it in `ExportRaw::Handles` and add no function.
4. In `DataPacker/Source/ExportJobs/AGENTS.md` `## Matching and Routing`, say
   that a `Raw` folder counts only below the input directory, and remove the
   sentence that scene discovery ignores `Intermediates` paths.

### Risks and invariants

Risk tier: Tier 2, scoped behavior of one tool: the change decides which assets
DataPacker packs, inside its export jobs.

- In a checkout without a `Raw` or `Intermediates` parent folder, every pack and
  manifest keeps the same entries and bytes.
- No chunk's bytes or layout change, so no `kiVersion` changes. Determinism, the
  Frame CRC, the wire format, saves, replays and shaders are not affected.
- `Handles` runs on the discovery thread; no threading changes.

## Critical files

- `DataPacker/Source/ExportJobs/ExportRaw.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.cpp`
- `DataPacker/Source/ExportJobs/ExportTexture.cpp`
- `DataPacker/Source/ExportJobs/ExportJob.h`
- `DataPacker/Source/ExportJobs/ExportJob.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `ExportRaw::Handles`: the `Raw` folder test.
- `ExportScene::Handles`: the `Intermediates` loop and its comment.
- `ExportTexture::Handles`: only replacing its folder walk with a call to the
  shared function, with the same result.
- `ExportJob`: the one shared static function.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Matching and Routing`: the words
  about `Raw` and `Intermediates`.

## Out of scope

- Which pictures `ExportTexture` accepts, and the `[C]` filename tag rule.
- The Gaea cache, the island jobs and the other parts of `ExportScene`.
- Moving, renaming or deleting any asset.
- Any `kiVersion` change.

## Acceptance criteria

1. DataPacker Release and the BrokenEngineSandbox client and server build, and
   the export succeeds.
2. After that export, the Raw, Scene and Texture manifests list the same path
   CRCs, sizes and content CRCs as an export of the unedited tree.
3. Reading the finished code shows these results. For the input directory
   `C:\Raw\BrokenEngine\Engine\Data`, `Raw\Font.otf` below it is a raw asset and
   `Textures\Ui\a.png` below it is not. For the input directory
   `C:\Intermediates\BrokenEngine\Engine\Data`, `Models\X\scene.gltf` below it
   is a scene. The unedited code gives the opposite result for the last two.
4. The edited `AGENTS.md` paragraph matches the finished code.

## Notes

- `Engine/Data/Raw` is the only `Raw` folder in the input directories. It holds
  the font file and its license text, both directly inside it.
- The old raw test also accepts a file whose own name is exactly `Raw`. The new
  test does not, and no such file exists.
