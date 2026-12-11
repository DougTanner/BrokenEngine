<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T14:51:21.652Z","dependsOn":[],"tier":2} -->
# Pass UTF-8 Paths to Assimp and tinygltf File Opens in DataPacker

## Context

DataPacker hands Assimp and tinygltf file names narrowed to the process code
page with `path::string()`, and on Windows both libraries decode a `char` file
name as UTF-8:

- Assimp: `AssimpSceneDecoder::AssimpSceneDecoder`
  (`DataPacker/Source/ExportJobs/Scene/AssimpSceneDecoder.cpp`) calls
  `importer.ReadFile(rPath.string(), uiFlags)`. Its `SceneIOSystem` forwards
  every open to `Assimp::DefaultIOSystem::Open`, which under `_WIN32` converts
  the name with `MultiByteToWideChar(CP_UTF8, ...)` and opens it with
  `_wfopen` (`ThirdParty/assimp/code/Common/DefaultIOSystem.cpp`, `Open` and
  its `Utf8ToWide` helper). `SceneIOSystem::Open` also records each dependency
  as `std::filesystem::weakly_canonical(pcFile)`, which constructs the path
  from the `char*` through the process code page, and keeps `mFailedRead` as the
  raw `char*` text for its error message.
- tinygltf: `LoadGltfModel`
  (`DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`) passes
  `rPath.string()` to `LoadBinaryFromFile` or `LoadASCIIFromFile`, and
  `LoadMesherMesh` (`DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`)
  passes `meshGltfFile.string()` to `LoadASCIIFromFile`. tinygltf, included as
  `tinygltf/attic/tiny_gltf.h` (`Common/ExternalHeaders.h`), opens files under
  `_MSC_VER` through `UTF8ToWchar` with `_wfopen_s`, `_wopen`, or a wide
  `std::ifstream` (`ThirdParty/tinygltf/attic/tiny_gltf.h`, its default
  file-exists and read-whole-file callbacks).

This Plan was written when DataPacker's process code page was the ANSI code
page. There, any non-ASCII character in a source path, even one the ANSI code
page represents (for example `é` under code page 1252, byte `E9`, not valid
UTF-8), made the library open fail, and a character the code page cannot
represent made `path::string()` throw `std::system_error` first. The source
path is absolute, so a non-ASCII character anywhere in the repository path
failed every scene export and every Gaea mesher load. Found while executing a
DataPacker diagnostic encoding change, whose scope excluded every DataPacker
file other than `Main.cpp`.

`DataPacker.exe` now embeds an application manifest
(`DataPacker/Platforms/VisualStudio2026/DataPacker.manifest`) that makes its
process code page UTF-8 on Windows 10 version 1903 and later
(`DataPacker/Source/AGENTS.md` `## Architecture`). `__std_fs_code_page()`
returns `CP_ACP` in the C locale, so `path::string()` now yields the UTF-8 both
libraries decode, and `SceneIOSystem::Open`'s `path(char*)` decodes that UTF-8
name correctly. The failure above is therefore expected not to reproduce on
those builds; earlier Windows builds ignore the manifest and keep the ANSI code
page, which that manifest change accepted.

## Design

First re-verify the premise: confirm by code read that `DataPacker.manifest`
still declares `activeCodePage` `UTF-8` and that `DataPacker.vcxproj` still
embeds it in both configurations, then export a byte copy of
`Engine/Data/Models/DualGeodesicIcosahedron/DualGeodesicIcosahedron.gltf`
named with one character inside code page 1252 and one outside it (for example
`é` and `漢`) through a Local `/compile` BrokenEngineSandbox Client
`Release|x64` build with `-ForbidExpensiveExport`, and delete the copy and its
generated `.MODEL` and `.PreExport` files by exact path afterwards. If the
manifest holds and the export succeeds with no `Failed to load GLTF model`
line, the author recommends treating the problem as gone (no edit). Only if
either fails, the recommended fix follows.

Recommended fix:

- Pass `common::ToString(<path>.native())` (`Common/StringUtils.h`, UTF-16 to
  UTF-8) to `importer.ReadFile`, `LoadBinaryFromFile`, and `LoadASCIIFromFile`
  instead of `.string()`. In `LoadGltfModel`, the `filename` local becomes that
  UTF-8 string, so the two failure messages that format it carry UTF-8, as
  tinygltf's `error` and `warning` text built from the same name does.
- In `SceneIOSystem::Open`, build the dependency path from the UTF-8 name with
  `std::filesystem::path(common::Utf8ToWide(pcFile))` before
  `weakly_canonical`; `mFailedRead` already holds the UTF-8 name.
- In `GltfSceneDecoder::GltfSceneDecoder`, initialize `mSourcePath` from
  `common::ToString(rPath.native())`; it is message and log text for the
  decoder's own diagnostics.

Tier 2 trigger: one subsystem's tool behavior (DataPacker scene and mesher
input loading). For an all-ASCII path the bytes passed to each library are
unchanged; no determinism/CRC, wire, `.pack`, `kiVersion`, replay, or threading
change. Recorded dependency paths are the same files, so input fingerprints and
cache keys for existing data are unchanged.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/AssimpSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`

## In scope

- `AssimpSceneDecoder::AssimpSceneDecoder`'s `importer.ReadFile` argument and
  the two import-failure messages that format `rPath` there, formatting the
  path itself.
- `SceneIOSystem::Open`'s dependency path construction.
- `LoadGltfModel`'s `filename` local and `GltfSceneDecoder`'s `mSourcePath`
  initializer in `GltfSceneDecoder.cpp`.
- `LoadMesherMesh`'s `LoadASCIIFromFile` argument and its parse-failure
  message's path argument in `BakeRoute.cpp`.

## Out of scope

- Other `.string()` narrowings in these files and the rest of DataPacker.
- Third-party library sources under `ThirdParty/`.
- The `SceneIOSystem` methods other than `Open`.

## Acceptance criteria

- The premise re-verification in `## Design` is recorded with its code-read
  and export-run evidence; when it shows the problem gone, no file changes and
  the criteria below do not apply.
- No `.string()` reaches `importer.ReadFile`, `LoadBinaryFromFile`, or
  `LoadASCIIFromFile`, and `SceneIOSystem::Open` builds no path from its
  `char*` through the ANSI code page (Grep and code read).
- DataPacker builds `Release|x64` through `/compile`.
- A Local DataPacker export of the current data produces the same scene and
  island output as before (all source paths are ASCII today).

## Notes

No export from a non-ASCII source path was recorded for the Assimp or Gaea
mesher paths; the supplied evidence records none. The re-verification export
exercises only the tinygltf scene path; the Assimp and mesher opens rest on the
same code-page argument.
