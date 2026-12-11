<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T21:02:25.693Z","dependsOn":[],"tier":2} -->
# Handle Shader Paths glslc's Narrow Command Line Cannot Carry

## Context

DataPacker.exe runs under a UTF-8 `activeCodePage` manifest
(`DataPacker/Source/AGENTS.md` `## Architecture`), but the Vulkan SDK tools it
launches do not. `DataPacker/Source/ExportJobs/ExportShader.cpp` already
handles the code-page split for the `-MD` dependency file:
`EncodeSystemAnsi` (`:496-504`) encodes the input-root prefixes and
`DecodeSystemAnsiPath` (`:506-521`) decodes each dependency name in the code
page `common::GetSystemAnsiCodePage` returns (`Common/StringUtils.cpp:19-28`),
so a checkout path holding a non-ASCII character that the system ANSI code
page represents (for example `é` under 1252) exports shaders. The comment
above them (`:494-495`) records what stays open, the only gap this Plan
covers:

- `ExportShader::PreprocessShader` (`:134-160`) starts `glslc.exe` through
  `common::RunExecutable` (`Common/WindowsUtils.cpp:129`, `CreateProcessW` at
  `:200`) with a wide command line holding absolute paths: `-MF` the
  dependency file, `-I <input root>/Shaders` for both input roots, `-o` the
  preprocessed file, and the shader source (`:151-155`). The `-MF` and `-o`
  paths sit under `gpFileManager->mCacheDirectory`
  (`%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<project>`,
  `DataPacker/Source/FileManager.cpp:376`).
- `glslc.exe` (Vulkan SDK 1.4.363.0, shaderc v2026.4) builds its `argv` from
  the narrow command line, with no wide entry point and no `activeCodePage`
  manifest, so each argument arrives converted to the system ANSI code page.
  A character that code page cannot represent (for example U+6F22 `漢` under
  1252) arrives as a replacement character, and glslc cannot open that path.
- The job then fails through `RunVulkanTool`'s `bThrowOnAnyOutput` throw
  (`:107-113`), whose message is glslc's own open-failure text naming the
  replaced path, not the real one. `glslangValidator` and `spirv-opt`
  (`CompileShader`, `OptimizeShader`, `:214-252`) take only cache-directory
  paths, which glslc's `-o` and `-MF` reach first.

Observed failure (derived from the source above; the supplied evidence records
no live run that reproduced it): a checkout, explicit input root, or
`%LOCALAPPDATA%` path holding a character outside the system ANSI code page
fails every dirty or uncached shader job, so the Shader type is not published.
Clean shader jobs launch no glslc (`ExportShader::CheckDirty`, `:623-654`), so
only an edited or uncached shader reaches it. This is pre-existing primary
behavior since commit `f85a8b0f9`, which let such a checkout get as far as
glslc instead of failing earlier while narrowing the repository root.

## Unresolved decisions

1. How the unrepresentable path is handled.
   - (a) Recommended: before launching glslc, check that every path on its
     command line converts to the system ANSI code page without a default
     character (`WideCharToMultiByte`'s `lpUsedDefaultChar`), and fail the
     shader job with a diagnostic naming the first unrepresentable path and the
     code page. Such paths stay unsupported, as the `:494-495` comment already
     states, but the failure names the real path.
   - (b) Make such paths reachable by giving glslc a form its narrow `argv`
     can carry: 8.3 short names (`GetShortPathNameW`), or paths relative to a
     child working directory that `common::RunExecutable` would then take.
     Short names depend on the volume's 8.3 generation and exist only for
     existing paths, so the not-yet-written `-o` and `-MF` files need a short
     parent plus a representable file name. A working directory adds a
     parameter to `common::RunExecutable` for all of its DataPacker callers
     (`BlenderExport.cpp:263`, `ExportShader.cpp:97`, `FileManager.cpp:55` and
     `:173`) and cannot cover the cache directory and both input roots when
     they share no representable relative ancestor. The fix session confirms
     which form works before choosing it.
   - Recommendation: (a). It stays inside `PreprocessShader`, and a checkout or
     profile path outside the system ANSI code page is rare and already
     outside what the unmanifested Vulkan SDK tools support.

## Design

- Under (a): in `PreprocessShader`, before `RunVulkanTool`, test each path
  `:151-155` places on the command line with `WideCharToMultiByte` in
  `common::GetSystemAnsiCodePage()` and its `lpUsedDefaultChar` output, and
  throw `std::runtime_error` naming the path and code page on the first that
  needs the default character. The job fails through the existing
  failed-job path, as today, with a different message. A small `static`
  helper beside `EncodeSystemAnsi` may share its conversion; no new
  `common::` function.
- Under (b): convert each rejected path to the chosen form in
  `PreprocessShader` (and `common::RunExecutable`'s new parameter for a
  working directory), and rewrite the `:494-495` comment to drop the
  limitation it states.
- Either way, the `-MD` parsing (`EncodeSystemAnsi`, `DecodeSystemAnsiPath`,
  `ParseDependencyFile`) and the dependency metadata format are unchanged: for
  representable paths, glslc writes the same `.d` bytes and `CaptureDependencies`
  stores the same input-root-relative records, so no shader `kiVersion` bump.

Tier 2 trigger: one subsystem's tool behavior (DataPacker shader export from a
path outside the system ANSI code page). No determinism/CRC, wire, replay,
threading, `.pack`, manifest, or cache-format change: chunk bytes, dependency
records, and content keys for representable paths are unchanged. Option (b)'s
working-directory form changes `common::RunExecutable`, which only DataPacker
calls, and stays Tier 2.

## Critical files

- `DataPacker/Source/ExportJobs/ExportShader.cpp`: `PreprocessShader`, and the
  comment above `EncodeSystemAnsi`.
- `Common/WindowsUtils.h` / `Common/WindowsUtils.cpp`: only under (b) with a
  working directory, `common::RunExecutable` and its callers.

## In scope

- Pending the user's answer to `## Unresolved decisions` 1: the pre-launch
  representability check and diagnostic in `PreprocessShader` (a), or the
  chosen path form in `PreprocessShader`, the `:494-495` comment, and, for a
  working directory, the new `common::RunExecutable` parameter and its call
  sites (b). No edit is predetermined before the answer.

## Out of scope

- `-MD` decoding and root-prefix matching (`EncodeSystemAnsi`,
  `DecodeSystemAnsiPath`, `BuildDependencyRootPrefixes`,
  `FindMatchingDependencyRoot`, `ParseRootDelimitedDependencies`,
  `ParseWhitespaceDependencies`, `ParseDependencyFile`).
- `common::GetSystemAnsiCodePage` and `common::Utf8ToWide`.
- The code page chosen when Windows' beta UTF-8 option is on
  (`Documents/Plans/Engine/ShaderDependencyCodePageBetaUtf8.md`).
- DataPacker's manifest and process code page.
- `RunVulkanTool`'s output decoding, log, and throw text.
- Replacing glslc with an in-process shaderc or glslang library.
- The dependency metadata format, shader export version, and content keys.
- Every other child process (Blender, Gaea, git) beyond the `RunExecutable`
  signature change option (b) may require.

## Acceptance criteria

Each run builds a minimal whole-run fixture tree `<F>` under the session
worktree's `Temp/` and removes it, and the cache directory its
`Cache directory:` line names, by exact path afterwards:
`<F>/DataPacker/Platforms/VisualStudio2026/Output/DataPacker.exe` (a copy of
the build under test), an empty `<F>/ThirdParty`, `<F>/Engine/Data/Shaders/`
holding copies of `ShaderLayoutsBase.h`, `ShaderGlobalLayout.h`,
`ShaderMainLayout.h`, and `ShaderWaterLayout.h` plus a minimal fragment shader
that `#include`s a small fixture header beside it, empty
`<F>/Projects/CodePageFixture/Platforms/VisualStudio2026/CodePageFixture.vcxproj`
and `CodePageFixtureServer.vcxproj`, an empty
`<F>/Projects/CodePageFixture/Data/Shaders/`, and
`<F>/Projects/CodePageFixture/Data/TuningConstants.json` copied from
`Projects/BrokenEngineSandbox/Data/TuningConstants.json`
(`DataPacker/Source/Main.cpp:1240-1291` zero-argument discovery,
`DataPacker/Source/FileManager.cpp:336-338` ThirdParty check). Run the copied
executable with no arguments and `BT_DATAPACKER_NONINTERACTIVE=1`,
`BT_DATAPACKER_FORBID_GAEA_EXPORT=1`, and
`BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1`, on a machine whose system ANSI code
page is not 65001 and cannot represent `漢`.

1. Control: `<F>` = `Temp/DataPackerAsciiShaderRoot` exits 0 with a `Time:`
   line ending `(Success)` and publishes `Shader.manifest` and `Shader.pack`,
   on the unedited and the changed build, proving the fixture exports.
2. `<F>` = `Temp/DataPacker漢ShaderRoot`: on the unedited build the Shader type
   fails with a `glslc.exe error:` message. On the changed build, under (a) it
   fails with the new diagnostic naming the real `<F>` path and the code page;
   under (b) the run exits 0, publishes the Shader outputs, and an immediate
   second run logs no `Exported:` or `Failed:` line.
3. The all-ASCII zero-argument run from the session worktree on a warm cache
   logs no `Exported:` or `Failed:` line before and after the change.

## Notes

- Found while DataPacker gained its UTF-8 `activeCodePage` manifest; the user
  directed this interaction to a follow-up Plan rather than widening that
  change. Commits `f85a8b0f9` and `bc13613db` then fixed the representable
  non-ASCII case and tool-output decoding, leaving only this gap.
- `ShaderDependencyCodePageBetaUtf8.md` leaves unrepresentable paths out of
  its scope as a documented limitation; this Plan is that limitation's owner.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Shader Dependencies` states the
  dependency-record contract this Plan preserves.
