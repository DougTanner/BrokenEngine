<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T16:19:20.547Z","dependsOn":[],"tier":2} -->
# Log Shader Tool Output as UTF-8 in ExportShader::RunVulkanTool

## Context

`ExportShader::RunVulkanTool` (`DataPacker/Source/ExportJobs/ExportShader.cpp`)
ends a successful `glslangValidator.exe` or `spirv-opt.exe` run (the
`bThrowOnAnyOutput` `false` callers `CompileShader` and `OptimizeShader`) with

`LOG(kDefault, kWarning, "{} output: {}", toolName, optionalResult->output);`

whenever the tool wrote anything. `optionalResult->output` is the child's
whole captured stream (`common::RunExecutable`, `Common/WindowsUtils.cpp`), as
raw bytes. The standard `std::string` formatter copies those bytes unchanged
into the UTF-8 log.

`glslangValidator` prints each input file's path to stdout on a successful
compile, in the ANSI code page. Observed on this machine (ANSI code page 1252,
Vulkan SDK 1.4.363.0): `glslangValidator.exe -g0 -V --target-env vulkan1.2 -o
<dir>\t.spv <dir>\t.frag` over a trivial fragment shader in a directory named
`GlslangProbeÂ©` (U+00C2 U+00A9) exited 0 and wrote one line holding the path,
where the bytes after `GlslangProbe` are `C2 A9 5C`: the code-page-1252 bytes
of `Â©`, not its UTF-8 `C3 82 C2 A9`. `CompileShader` passes the preprocessed
file under `gpFileManager->mCacheDirectory`, which `FileManager::FileManager`
builds from `FOLDERID_LocalAppData`, so on every dirty shader compile this
warning carries the user-profile path. A Windows user name holding a non-ASCII
character the ANSI code page represents (for example `é`, `E9` under code page
1252) therefore writes non-UTF-8 bytes into the log.

The two `"{} error: {}"` throws in the same function also carry raw output,
but they reach `diagnostic::Report`, whose `NormalizeUtf8`
(`DataPacker/Source/DiagnosticReporter.cpp`) converts a whole message that is
not valid UTF-8 from the ANSI code page; the `LOG` line has no such step.

Found while reviewing a DataPacker diagnostic encoding change, whose scope
covered only messages that narrowed a path with `path::string()`; this message
formats no path, so it stayed outside.

## Design

Recommended: pass the output as
`common::ToString(common::Utf8ToWide(optionalResult->output))`, the owning
UTF-8 `std::string` form `BlenderExport.cpp` already uses for Blender's
appended process output. `common::Utf8ToWide` (`Common/StringUtils.cpp`) keeps
valid UTF-8 and converts other text from the ANSI code page, so ASCII output is
byte-identical. The wide-string formatter is not used here because it formats
through the thread workbuffer, and child output has no length bound
(`Common/Workbuffer.cpp`, `Common/StableVector.h` growth assert); the owning
`std::string` goes through the standard formatter into the log buffer as
today.

Known limit, shared with every `Utf8ToWide` call site: ANSI text that happens
to be valid UTF-8 (`Â©` as `C2 A9` decodes as `©`) still displays wrong.

Tier 2 trigger: one subsystem's tool behavior (DataPacker diagnostic log
text). No determinism/CRC, `.pack`, manifest, cache key, `kiVersion`, wire,
replay, or threading change; `RunVulkanTool` runs on an export-job thread under
`common::ThreadLocal::Entry`, and DataPacker has no allocation tracker.

## Critical files

- `DataPacker/Source/ExportJobs/ExportShader.cpp`

## In scope

- The `"{} output: {}"` `LOG` in `ExportShader::RunVulkanTool`: its
  `optionalResult->output` argument only.

## Out of scope

- The two `"{} error: {}"` throws in `RunVulkanTool`, `toolName`, and the
  command line built for each tool.
- Message wording, log category, and severity.
- `common::Utf8ToWide`, `common::ToString`, `common::RunExecutable`, the Common
  formatters, and `DiagnosticReporter`'s `NormalizeUtf8`.
- Whether the per-compile `glslangValidator` path line should warn at all.

## Acceptance criteria

- The `LOG` formats `common::ToString(common::Utf8ToWide(optionalResult->output))`
  with the same literal, `kDefault` category, and `kWarning` level (diff
  check); ASCII output produces byte-identical text.
- DataPacker builds `Release|x64` through `/compile`.

## Notes

No DataPacker run under a non-ASCII user profile was recorded; the supplied
evidence is the standalone `glslangValidator` run in `## Context`.
