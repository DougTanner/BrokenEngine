<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-12T00:01:43.679Z","dependsOn":[],"tier":1} -->
# Reproduce the glslc Dependency Code Page Mismatch Under the Beta UTF-8 Option

## Context

`DataPacker.exe` embeds an `activeCodePage` UTF-8 manifest
(`DataPacker/Platforms/VisualStudio2026/DataPacker.manifest`,
`DataPacker/Source/AGENTS.md` `## Architecture`), so `CP_ACP` and `GetACP()`
name UTF-8 inside DataPacker. The Vulkan SDK tools it launches carry no such
manifest. To read glslc's `-MD` dependency file,
`DataPacker/Source/ExportJobs/ExportShader.cpp` therefore uses the code page
returned by `common::GetSystemAnsiCodePage` (`Common/StringUtils.cpp`), which
calls `GetLocaleInfoEx(LOCALE_NAME_SYSTEM_DEFAULT,
LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER)`, in two places:

- `EncodeSystemAnsi` encodes each input root into the byte prefixes that
  `BuildDependencyRootPrefixes` and `FindMatchingDependencyRoot` use to split
  the `.d` text, because shaderc does not escape spaces in file names.
- `DecodeSystemAnsiPath` decodes each dependency path with
  `MB_ERR_INVALID_CHARS` in that code page, and throws `Shader dependency path
  is not valid text in system ANSI code page {}` when the bytes are invalid.

Both assume that the locale query returns the same code page as the process
code page an unmanifested glslc runs under. Windows' system-wide "Beta: Use
Unicode UTF-8 for worldwide language support" option may break that
assumption:

- A published probe (https://www.sysnet.pe.kr/2/0/14073) reports that with the
  option on, `GetACP()` returns 65001 in an unmanifested process, while the
  same `LOCALE_IDEFAULTANSICODEPAGE` query returns the legacy page (1252 on
  English Windows, 949 on Korean Windows).
- Microsoft's documentation points the other way. The Microsoft Learn entry for
  `LOCALE_IUSEUTF8LEGACYACP`, and the `WinNls.h` comments next to the locale
  constants, say the `LOCALE_IDEFAULTANSICODEPAGE` value is the page the user
  configured, which may be UTF-8. No official text was found
  stating that an unmanifested process gets 65001 under the option.
- It was confirmed on a host with the option off that the manifest changes
  `GetACP()` but not the locale query, which returned 1252 there and matched
  glslc. Whether the registry `Nls\CodePage` `ACP` value could stand in for the
  query is undocumented.

If the probe is right, then on a host with the option on, glslc writes UTF-8
`.d` file names while DataPacker decodes them as 1252:

- a non-ASCII shader or include path is misread, so `IsDependencyInInputRoot`
  fails, or is rejected by the strict decode;
- when an input root's path holds a non-ASCII character, the 1252-encoded root
  prefixes do not match the UTF-8 roots, so `ParseDependencyFile` falls back
  to `ParseWhitespaceDependencies`, which cannot split a root path holding a
  space.

Either way the shader export would fail. ASCII-only paths are unaffected,
because both pages encode ASCII identically.

The symptom has not been reproduced, and no failing export has been observed.
No host with the option on was available, and the two sources disagree. This
Plan is therefore a reproduction check that makes no code change; a repair is
scoped only after a failing export is captured. This is pre-existing primary
behavior: commit `f85a8b0f9` ("Make DataPacker path text UTF-8 through an
application manifest") introduced `EncodeSystemAnsi` and
`DecodeSystemAnsiPath`. The change that found the issue only moved the locale
lookup into the shared `common::GetSystemAnsiCodePage`, a scope the user
approved, so the issue was outside its boundary. The issue was raised during
that change's plan review.

## Design

This Plan uses a `## Unresolved decisions` section with an empty realized
change (`Documents/Plans/AGENTS.md` `## Plan files`). It is not an
investigation portion, because no failing export has been reproduced.

1. On a Windows host with the beta UTF-8 option on, provided by the user (see
   `## Unresolved decisions`), record these for the same boot without editing
   a tracked file:
   - `GetACP()` in an unmanifested process;
   - the code page `common::GetSystemAnsiCodePage()` returns inside DataPacker,
     read under a debugger;
   - the raw bytes glslc writes to a `-MD` file for a shader whose include path
     holds a non-ASCII character, such as `é`.
2. On that host, run a DataPacker export whose input root's absolute path
   holds both a non-ASCII character and a space, of a shader that includes a
   file whose name holds a non-ASCII character and whose extension is not
   `.h`, such as `.glsl`. An ASCII root encodes the same in both code pages,
   so only such a root exercises the root-prefix match
   (`BuildDependencyRootPrefixes`, and `FindMatchingDependencyRoot` as
   `ParseDependencyFile` calls it), and only a space in the root makes a
   prefix mismatch fail the whitespace fallback. Name the fixture project
   directory (the parent of the project data directory, which
   `FileManager` uses as the project name) so that its
   `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<project>` directory does
   not exist before this run: the cache is shared by project name and keyed
   by content only, so a reused cache can return a clean chunk without
   running glslc. Confirm from the run that DataPacker ran glslc for the
   shader (the verbose `RunVulkanTool` log line naming `glslc.exe` and the
   shader) and that the shader's `.d` file now exists in that fresh cache
   directory.
3. If the export succeeds, change the include's content and run the export
   again against the same fixture project and cache. A timestamp-only touch
   leaves the include's content fingerprint unchanged, so
   `ExportShader::CheckDirty` keeps the cached shader clean. A `.h` include
   would not reach the dependency check: `ExportShader::GetInputFingerprint`
   folds every `.h` under the `Shaders` directories into the content key, so
   its edit dirties the job in `ExportJob::CheckDirty` before the dependency
   comparison logs anything. Confirm that the second run recompiles the
   shader: the `Shader dependency changed` debug log line names the include,
   and the run summary counts the shader job as exported. Record the evidence
   in the completion summary.
4. If the export fails, capture its diagnostic text and the `.d` bytes. Route
   the repair only when the `.d` file was written by this run (the cache was
   fresh in step 2) and the diagnostic is one that decoding or root-prefix
   matching raises: `Shader dependency path is not valid text in system ANSI
   code page`, `Shader dependency "..." is ambiguous, missing, or outside
   DataPacker input roots`, or `Shader dependency file "..." cannot
   unambiguously delimit`. Any other failure, such as glslc failing to start
   or a later compile error, is not this symptom: record it, correct the
   fixture or tool setup, and rerun step 2 with a fresh cache. Route a
   qualifying repair as a residual to `/create-follow-up-plans`. That follow-up
   Plan confines the code-page selection change to the shader exporter,
   `EncodeSystemAnsi` and `DecodeSystemAnsiPath` in
   `DataPacker/Source/ExportJobs/ExportShader.cpp` and the comment above them,
   with the page picked from the captured bytes. `common::GetSystemAnsiCodePage`
   stays unchanged, because it also feeds `common::Utf8ToWide`'s fallback
   (`Common/StringUtils.cpp`), which Engine startup errors use
   (`Engine/Source/LaunchOptions.cpp`). Decoding UTF-8 first with a fallback,
   as `common::Utf8ToWide` does, would not by itself fix prefix matching: the
   root prefixes must still be encoded in the page glslc uses.

Risk tier: Tier 1. The realized change is empty: the check reads behavior and
edits no tracked file. There is no exposure to runtime determinism/CRC, wire,
replay, serialization, or threading.

## Critical files

- `DataPacker/Source/ExportJobs/ExportShader.cpp` (exercised by the check;
  no edit)

## In scope

- Realized change: empty, using `.agents/skills/next-plan/SKILL.md`
  `## Rules`'s empty-realized-change path. The session runs the steps in
  `## Design` and records their evidence in the completion summary.
- On a captured failing export, routing the repair to
  `/create-follow-up-plans` as step 4 describes.

## Out of scope

- Every code edit, including `EncodeSystemAnsi`, `DecodeSystemAnsiPath`, and
  the rest of `ExportShader.cpp`; a repair belongs to the follow-up Plan.
- `common::GetSystemAnsiCodePage`, its header comment, and
  `common::Utf8ToWide`'s fallback behavior for diagnostic display.
- The DataPacker manifest, and DataPacker's own process code page.
- How the Vulkan tools' command line is passed (`RunVulkanTool`), and any
  path that cannot be represented in the tool's code page; this stays a
  documented limitation.
- The parsing algorithms `ParseRootDelimitedDependencies` and
  `ParseWhitespaceDependencies`, and the `.deps.meta` format.

## Acceptance criteria

- AC-1: On a host with the beta UTF-8 option on, the completion summary
  records `GetACP()` in an unmanifested process, the code page
  `common::GetSystemAnsiCodePage()` returns inside DataPacker, and the bytes
  glslc writes for a non-ASCII include path, all from the same boot.
- AC-2: On that host, the completion summary records whether the step 2
  export succeeded, from an input root whose absolute path holds a non-ASCII
  character and a space, of a shader that includes a non-`.h` file whose name
  holds a non-ASCII character, run with a fixture project cache that did not
  exist before the run, with the log showing glslc run for the shader and
  its `.d` file present in that cache.
- AC-3: If that export succeeded, after a content edit to the include, the next
  export with the same fixture project cache recompiles the shader, shown by
  the `Shader dependency changed` log line naming the include and the run
  summary counting the shader job as exported.
- AC-4: If that export failed, its diagnostic text and `.d` bytes are
  captured. Only when this run wrote the `.d` file and the diagnostic is one
  of the decoding or root-prefix messages step 4 names does a follow-up Plan
  from `/create-follow-up-plans` restate them as durable facts and confine the
  repair to the shader exporter's code-page selection in
  `DataPacker/Source/ExportJobs/ExportShader.cpp`; any other failure is
  recorded and step 2 rerun.
- AC-5: The session edits no tracked file other than that follow-up Plan.

## Unresolved decisions

- Beta-on host (user check). The check needs a Windows host with the
  "Beta: Use Unicode UTF-8 for worldwide language support" option on (Region
  settings, Administrative, Change system locale), after a reboot.
  - Procedure: the user turns the option on and reboots, or provides another
    host where it is on. The session then runs the `## Design` steps there.
  - Expected result: the three values that AC-1 records and the AC-2 export
    outcome.
  - Completion evidence: the user's observed result on that host; generic
    `/next-plan` approval does not count.
  - Options: (a) run on a beta-on host as above; (b) defer this Plan until such
    a host is available.
  - Recommendation: (a). Neither source settles the question without a
    measurement.

## Notes

- A non-ASCII path that the tool's own code page cannot represent still fails
  inside the tool. `ExportShader.cpp` documents this limitation above
  `EncodeSystemAnsi`, and it is not this Plan's symptom.
