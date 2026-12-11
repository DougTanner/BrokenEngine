<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T14:51:24.034Z","dependsOn":[],"tier":3} -->
# Choose and Apply One Text Encoding for DataPacker Path Identity

## Context

Outside diagnostics, DataPacker narrows paths to the ANSI code page with
`path::string()` where the text becomes an identity, key, name, or comparison
operand (all under `DataPacker/Source/`):

- Chunk identity: `ExportJob::ExportJob` builds `mRelativeFile` from
  `mRelativeDirectory.string() + mInputPath.filename().string()` and hashes it
  into `mCrc`; `ExportJob::RunExport` hashes `relativeFile.string()` into
  `pChunkHeader->crc`, yet builds `relativeFileString` from
  `common::ToString(relativeFile.native())` (UTF-8) a few lines later.
  `Main.cpp` generates `k<Name>Crc` symbols from `mRelativeFile` through
  `common::PathToCppVariable`, which drops every non-ASCII byte
  (`Common/StringUtils.cpp`).
- Header CRCs: `ExportIsland::Export` (`ambientOcclusionCrc`, `colorsCrc`,
  `normalsCrc`, `masksCrc`), `ExportScene::MainExport` (`pTextureCrcs`), and
  `ExportScene`'s `modelCrc` over `mRelativeFile + ".MODEL"`.
- JSON keys: `ExportScene::GetPreExportFingerprint` uses
  `modelPath.filename().string()` as a key of a `nlohmann::json` that it
  `dump()`s, and `InputFingerprintCache::PathKey` lowercases
  `absolute(rPath).lexically_normal().string()` into the key of the persisted
  fingerprint cache (`kiFingerprintCacheVersion`). nlohmann's `dump()` with its
  default strict error handler throws `type_error` 316 on text that is not
  valid UTF-8, so an ANSI non-ASCII byte such as `é` (`E9` under code page
  1252) fails the fingerprint or the cache save.
- Names and comparisons: `SelectLicenseFiles` and `BuildPendingCopies`
  (`Attribution.cpp`), `ExportAudio::Export`, `ReconcileIblOutputs`
  (`ExportCubemapIbl.cpp`), `IsAssimpScene`, `IsBlenderSource`,
  `ExportScene::GetPreExportFingerprint`, and `ExportScene::ProcessTextures`
  (`ExportScene.cpp`), `ExportShader::RunVulkanTool` and
  `BuildDependencyRootPrefixes` (`ExportShader.cpp`), `ExportTexture::Handles`
  and `ExportTexture::Export`, `RemoveNonRouteSubFolders`
  (`Island/BakeIslandIntermediates.cpp`), `RemoveOrphanedLeafFolders` and
  `RunGaeaExport`'s `variablesFile` name (`Island/BakeRoute.cpp`),
  `NumericLeaves` (`Island/PublishedIslandBake.cpp`),
  `IntermediateFormatFromExtension`
  (`Texture/MigrateLegacyIntermediates.cpp`), and `mProjectName` in
  `FileManager::FileManager`, which names the cache directory and the linked
  worktree identity.

`path::string()` throws `std::system_error` for a character the ANSI code page
cannot represent (MSVC 14.52 `include/filesystem`, `_Check_convert_result`), so
an asset, island, or project name holding one (for example `漢` under code page
1252) fails its export; a representable non-ASCII character exports but hashes
ANSI bytes while the same job's `relativeFileString` is UTF-8, and fails at
the JSON sites above. Found while executing a DataPacker diagnostic encoding
change, whose scope excluded every DataPacker file other than `Main.cpp`.

## Design

The executing session first takes the `## Unresolved decisions` answer, then
applies it at every site `## In scope` names. Under the recommended option,
each site builds its text with `common::ToString(<path>.native())` (UTF-8) in
place of `.string()`; a comparison against an ASCII literal or extension may
instead compare paths (`path::extension() == ".dae"` as
`AssimpSceneDecoder::AssimpSceneDecoder` already does) where that is simpler.
For an all-ASCII path every produced byte, CRC, key, and generated symbol is
unchanged.

Tier 3 trigger: chunk and header CRC inputs and persisted fingerprint-cache
keys change for non-ASCII names (determinism/CRC and serialization surfaces),
and the change spans the export job base, several export jobs, Attribution,
and the input fingerprint cache. No wire, replay, or threading exposure.

## Unresolved decisions

1. Identity text for non-ASCII path components.
   - (a) UTF-8 everywhere (recommended): one encoding, matching
     `relativeFileString`, Common's formatters, and nlohmann's requirement;
     ASCII names keep their bytes, so no current pack or cache changes. A
     non-ASCII name changes CRC once; under the root `AGENTS.md`
     no-backward-compatibility directive, decide whether that warrants bumping
     `kiFingerprintCacheVersion` and each affected export job version, or
     whether no shipped data holds such a name.
   - (b) Reject non-ASCII asset-relative paths with a clear export failure in
     `ExportJob::ExportJob`, and use UTF-8 only for absolute-path keys
     (`PathKey`) and names outside the asset tree: generated `k<Name>Crc`
     symbols stay meaningful (today `PathToCppVariable` drops non-ASCII
     bytes), at the cost of refusing such assets.
2. Whether `PathToCppVariable` collisions from dropped non-ASCII bytes need a
   change under (a); today `Main.cpp` reports a duplicate symbol as an error.

## Critical files

- `DataPacker/Source/ExportJobs/ExportJob.cpp`
- `DataPacker/Source/ExportJobs/ExportJob.h`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.cpp`
- `DataPacker/Source/InputFingerprint.cpp`
- `DataPacker/Source/FileManager.cpp`
- The other files `## Context` names.

## In scope

- Before the answer: no edit.
- After the answer: the `.string()` narrowings in the functions `## Context`
  lists whose result is an identity, CRC input, JSON or cache key, generated
  name, file or folder name, or comparison operand; `mRelativeFile`'s
  construction; and, under option (b), the rejection check in
  `ExportJob::ExportJob`, or under option (a), any version bumps the answer
  selects.

## Out of scope

- Diagnostic-only `.string()` narrowings, `FileManager::FileManager`'s
  directory arguments and `LOG` calls, and the Assimp and tinygltf file-open
  arguments.
- `common::Crc`, `common::PathToCppVariable`, and Engine runtime lookups.

## Acceptance criteria

- No `.string()` remains at the sites `## In scope` names (Grep and code
  read).
- A Local DataPacker export of the current data produces byte-identical packs,
  manifests, and generated headers (all current names are ASCII).
- Under (b), a copied asset with a non-ASCII file name fails its export with
  the new message; under (a), it exports, and its fingerprint and cache save
  succeed.
- DataPacker builds `Release|x64` through `/compile`.

## Notes

No export of a non-ASCII asset, island, or project name was recorded; the
supplied evidence records none.
