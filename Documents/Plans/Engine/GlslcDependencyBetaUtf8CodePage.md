<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T01:15:28.845Z","dependsOn":[],"tier":2} -->
# Match glslc's UTF-8 Dependency Code Page Under the Windows Beta UTF-8 Option

## Context

`DataPacker.exe` embeds an application manifest
(`DataPacker/Platforms/VisualStudio2026/DataPacker.manifest`,
`DataPacker/Source/AGENTS.md` `## Architecture`) setting
`<activeCodePage>UTF-8</activeCodePage>`, while the Vulkan SDK tools it
launches (`%VK_SDK_PATH%\Bin\glslc.exe`, Vulkan SDK `1.4.363.0`,
`shaderc v2026.4`) have no `activeCodePage` manifest.

To parse `glslc -MD` dependency files,
`DataPacker/Source/ExportJobs/ExportShader.cpp` encodes input-root prefixes in
`EncodeSystemAnsi` (`:496-504`) and decodes dependency paths in
`DecodeSystemAnsiPath` (`:506-521`) using the code page returned by
`common::GetSystemAnsiCodePage()` (`Common/StringUtils.cpp:19-28`), which calls
`GetLocaleInfoEx(LOCALE_NAME_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE |
LOCALE_RETURN_NUMBER, ...)`.

Proven root cause (same-boot measurements captured at commit
`e2ccd34c763d2356ba4890268fb9aa54f5e09840` on a Windows host with "Beta: Use
Unicode UTF-8 for worldwide language support" enabled and no tracked file
edited):

- Registry `HKLM:\SYSTEM\CurrentControlSet\Control\Nls\CodePage` value `ACP` is
  `65001`.
- `GetACP()` in an unmanifested process
  (`WindowsPowerShell\v1.0\powershell.exe`, `activeCodePage` absent from PE
  bytes) returns `65001`.
- `GetLocaleInfoEx(LOCALE_NAME_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE |
  LOCALE_RETURN_NUMBER)` returns `1252` (`ret=2`) in both `powershell.exe` and
  `pwsh.exe`.
- `common::GetSystemAnsiCodePage()` inside live
  `DataPacker/Platforms/VisualStudio2026/Output/DataPacker.exe`
  (`activeCodePage` present in PE bytes) returns `1252` (observed directly on
  static local `siCodePage` via `DataPacker.pdb` and `dbghelp.dll` under
  `CreateProcessW(..., DEBUG_ONLY_THIS_PROCESS)`: `0` before call, `1252` at
  process exit).
- Running `%VK_SDK_PATH%\Bin\glslc.exe -O -E -Werror -MD -MF <dep.d> -I
  <shaders> -o <pre> <frag>` (`shaderc v2026.4`, `activeCodePage` absent from
  PE bytes) on `FixtureTest.frag` under a directory named `BetaUtf8 é Fixture`
  that `#include`s `helper_é.glsl` exits `0` and writes a `304`-byte `.d` file
  encoding `é` as UTF-8 (`0xC3 0xA9`) in both the directory name and
  `helper_é.glsl`.

Observed DataPacker failure (same boot, fresh cache
`%LOCALAPPDATA%\BrokenEngine\DataPackerCache\BetaUtf8Fixture` absent before the
run, fixture root containing `BetaUtf8 é Fixture` with non-ASCII `é` and
spaces, run with `BT_DATAPACKER_NONINTERACTIVE=1`,
`BT_DATAPACKER_FORBID_GAEA_EXPORT=1`, and
`BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1`):

- `RunVulkanTool` (`ExportShader.cpp:95`) runs `glslc.exe` for
  `FixtureTest.frag` and produces the exact same `304`-byte `.d` file holding
  UTF-8 `0xC3 0xA9`.
- `BuildDependencyRootPrefixes` (`ExportShader.cpp:523-545`) calls
  `EncodeSystemAnsi` (`:496-504`) with code page `1252`, encoding `é` as `0xE9`
  instead of `0xC3 0xA9`.
- `FindMatchingDependencyRoot` (`ExportShader.cpp:547-559`) fails to match at
  offset 0, so `ParseDependencyFile` (`:608-621`) falls back to
  `ParseWhitespaceDependencies` (`:590-606`), which splits on spaces and
  decodes the UTF-8 bytes via `DecodeSystemAnsiPath` (`:506-521`) under code
  page `1252`.
- `IsDependencyInInputRoot` rejects the decoded path and
  `ParseWhitespaceDependencies` throws at `ExportShader.cpp:601`
  (`ParseWhitespaceDependencies` `:601` <- `ParseDependencyFile` `:620` <-
  `ExportShader::CaptureDependencies` `:659` <-
  `ExportShader::PreprocessShader` `:158`), exiting `1` (`Failed: 1`) with:
  `Shader dependency file "<cache>\Shaders\FixtureTest.frag.d" cannot
  unambiguously delimit "<fixture>\Engine\Data\Shaders\FixtureTest.frag
  <fixture>\Engine\Data\Shaders/helper_é.glsl" using DataPacker input roots`.
- Confirmed without spaces as well (`BetaUtf8ÁFixture`, `U+00C1` = UTF-8
  `0xC3 0x81`): because `MultiByteToWideChar(1252, MB_ERR_INVALID_CHARS, ...)`
  accepts all 256 byte values, CP1252 decoding of UTF-8 bytes produces mojibake
  instead of throwing at `:516` and still fails `IsDependencyInInputRoot` at
  `:601`.

This is pre-existing behavior from when `EncodeSystemAnsi` and
`DecodeSystemAnsiPath` used `common::GetSystemAnsiCodePage()`, which reads
`LOCALE_IDEFAULTANSICODEPAGE` rather than the unmanifested system active code
page when Windows' beta UTF-8 option is enabled.

## Design

Recommended approach: confine the repair to `EncodeSystemAnsi`,
`DecodeSystemAnsiPath`, and the comment above them in
`DataPacker/Source/ExportJobs/ExportShader.cpp:494-521`, leaving
`common::GetSystemAnsiCodePage` and `common::Utf8ToWide`
(`Common/StringUtils.cpp:19-48`, also used for diagnostic display by
`Engine/Source/LaunchOptions.cpp:196-197`) unchanged.

- Add a file-local `static` helper beside `EncodeSystemAnsi` (for example
  `GetGlslcDependencyCodePage()`) that resolves and caches once (via a
  function-local `static`) the code page an unmanifested `glslc.exe` runs
  under:
  - Query `HKLM\SYSTEM\CurrentControlSet\Control\Nls\CodePage` value `ACP` via
    `RegGetValueW(..., RRF_RT_REG_SZ, ...)`. When the value reads as `65001`
    (`CP_UTF8`), return `CP_UTF8`; otherwise (including when the registry read
    fails or returns any other code page), return
    `common::GetSystemAnsiCodePage()`.
  - Rationale: inside manifested `DataPacker.exe`, `GetACP()` always returns
    `65001` regardless of the system-wide beta UTF-8 setting, while
    `GetLocaleInfoEx(..., LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER)`
    still returns `1252` when beta UTF-8 is on. Checking `Nls\CodePage\ACP` for
    `65001` matches what unmanifested `glslc.exe` actually uses under beta
    UTF-8 while preserving `common::GetSystemAnsiCodePage()` for all
    non-beta-UTF-8 hosts.
- Have both `EncodeSystemAnsi` (`:496-504`) and `DecodeSystemAnsiPath`
  (`:506-521`) use that helper instead of calling
  `common::GetSystemAnsiCodePage()` directly. Both
  `WideCharToMultiByte(CP_UTF8, 0, ...)` and
  `MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ...)` accept `CP_UTF8`
  with their existing flags, keeping root-prefix encoding and dependency
  decoding symmetric and fail-closed on invalid byte sequences.
- Update the comment above `EncodeSystemAnsi` (`:494-495`) to state that
  unmanifested Vulkan SDK tools run in the system active code page (`CP_UTF8`
  when Windows' beta UTF-8 option is enabled, otherwise the system default
  locale's ANSI code page).

Exposure and invariants:

- **Tier 2 trigger**: one subsystem's tool behavior (DataPacker shader
  dependency parsing under Windows' beta UTF-8 option).
- **Determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, affinity,
  allocation, shader**: none. `CaptureDependencies` records the same
  input-root index, root-relative path, and SHA-256 fingerprint in `.deps.meta`
  (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shader Dependencies`); shader
  chunk bytes, content keys, manifest CRCs, and `ExportShader::kiVersion` are
  unchanged.
- **Threading**: `ExportShader` runs on `std::async` worker threads
  (`DataPacker/Source/AGENTS.md` `## Design Patterns`); caching the resolved
  code page in a C++ function-local `static` matches
  `common::GetSystemAnsiCodePage` (`Common/StringUtils.cpp:21`) and is
  thread-safe.
- **Trust boundaries**: unchanged. `ReadAndValidateDependencyFile`,
  `MultiByteToWideChar(..., MB_ERR_INVALID_CHARS, ...)`, and
  `IsDependencyInInputRoot` retain their existing fail-closed checks.
- **Build and verification**: build `DataPacker` (`Release|x64`) through
  `/compile` and verify with live `DataPacker.exe` fixture runs; no engine
  client/server `/agent-harness` run is needed.

## Critical files

- `DataPacker/Source/ExportJobs/ExportShader.cpp`: `EncodeSystemAnsi`,
  `DecodeSystemAnsiPath`, and the comment above them (`:494-521`).

## In scope

- `EncodeSystemAnsi`, `DecodeSystemAnsiPath`, a file-local `static` code-page
  helper beside them, and the comment above them in
  `DataPacker/Source/ExportJobs/ExportShader.cpp:494-521`.

## Out of scope

- `common::GetSystemAnsiCodePage`, `common::Utf8ToWide`, and their comments in
  `Common/StringUtils.h` and `Common/StringUtils.cpp:19-48` (and callers such
  as `Engine/Source/LaunchOptions.cpp:196-197`).
- `DataPacker/Platforms/VisualStudio2026/DataPacker.manifest` and DataPacker's
  own process code page.
- `ExportShader::PreprocessShader`, `RunVulkanTool`, and paths outside
  `glslc.exe`'s active code page
  (`Documents/Plans/Engine/GlslcSystemCodePagePaths.md` owns
  unrepresentable-path handling on non-UTF-8 hosts).
- `BuildDependencyRootPrefixes`, `FindMatchingDependencyRoot`,
  `ParseRootDelimitedDependencies`, `ParseWhitespaceDependencies`,
  `ParseDependencyFile`, the `.deps.meta` and `.pack` formats, and
  `ExportShader::kiVersion`.

## Acceptance criteria

For fixture criteria 1-3 on a Windows host with beta UTF-8 enabled
(`HKLM:\SYSTEM\CurrentControlSet\Control\Nls\CodePage` `ACP = 65001` and
unmanifested `GetACP() = 65001`), build a fresh minimal fixture tree `<F>`
under the executing session worktree's `Temp/` and remove `<F>` and
`%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<P>` by exact literal paths
afterward: empty `<F>/ThirdParty` (`DataPacker/Source/FileManager.cpp:337-338`),
`<F>/Engine/Data/Shaders/` holding copies of `ShaderLayoutsBase.h`,
`ShaderGlobalLayout.h`, `ShaderMainLayout.h`, and `ShaderWaterLayout.h`
(`DataPacker/Source/Main.cpp:509-525`) plus a minimal fragment shader
`FixtureTest.frag` that `#include`s a non-`.h` file with a non-ASCII name
(`helper_é.glsl`), empty `<F>/Projects/<P>/Data/Shaders/`
(`ExportShader.cpp:170`), and `<F>/Projects/<P>/Data/TuningConstants.json`
copied from `Projects/BrokenEngineSandbox/Data/TuningConstants.json`
(`Main.cpp:1153`). Run
`DataPacker/Platforms/VisualStudio2026/Output/DataPacker.exe` with
`"<F>/Engine/Data"` `"<F>/Projects/<P>/Data"`
`"<F>/Projects/<P>/Platforms/VisualStudio2026/Output/Data"` and
`BT_DATAPACKER_NONINTERACTIVE=1`, `BT_DATAPACKER_FORBID_GAEA_EXPORT=1`,
`BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1`.

1. **Beta UTF-8 fresh export with non-ASCII and space path**: With `<F>` =
   `Temp/BetaUtf8 é Fixture` and a fresh cache project `<P>` (cache directory
   absent before the run), the changed `DataPacker.exe` exits `0` with
   `Exported: 1` and a `Time:` line ending `(Success)`, logs `RunVulkanTool`
   running `glslc.exe` for `FixtureTest.frag`, publishes `Shader.manifest` and
   `Shader.pack`, and writes the `.deps.meta` sidecar.
2. **Dependency-change dirty detection**: On the same fixture and warm cache
   from criterion 1, an immediate second run exits `0` with no `Exported:` or
   `Failed:` line. After modifying the content of `helper_é.glsl` (not a `.h`
   file, so `ExportShader::GetInputFingerprint` at `:165-186` stays unchanged
   and `ExportShader::CheckDirty` at `:623-654` detects the change), rerunning
   logs `Shader dependency changed` naming `helper_é.glsl`
   (`ExportShader.cpp:647`) and exits `0` with `Exported: 1`.
3. **Beta UTF-8 fresh export without spaces**: With `<F>` =
   `Temp/BetaUtf8ÁFixture` (no spaces, `Á` = UTF-8 `0xC3 0x81`) and a fresh
   cache project, the changed `DataPacker.exe` exits `0` with `Exported: 1` and
   a `Time:` line ending `(Success)`.
4. **All-ASCII regression check and non-beta-UTF-8 fallback**:
   - The zero-argument `DataPacker.exe` run from the session worktree on a warm
     cache exits `0` and logs no `Exported:` or `Failed:` line.
   - Code inspection confirms that when `Nls\CodePage\ACP` is not `65001` (or
     cannot be read), both `EncodeSystemAnsi` and `DecodeSystemAnsiPath` fall
     back to `common::GetSystemAnsiCodePage()`, preserving behavior when beta
     UTF-8 is off, and `Common/StringUtils.cpp:19-48` is unchanged.

## Notes

- `DataPacker/Source/ExportJobs/AGENTS.md` `## Shader Dependencies` owns the
  dependency-record contract this Plan preserves.
- `Documents/Plans/Engine/GlslcSystemCodePagePaths.md` independently covers
  paths holding characters outside `glslc.exe`'s active code page on non-UTF-8
  hosts (`ExportShader::PreprocessShader`) and explicitly excludes beta-UTF-8
  `-MD` code-page selection.
