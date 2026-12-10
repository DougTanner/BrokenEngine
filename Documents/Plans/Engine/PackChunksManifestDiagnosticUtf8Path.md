<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T16:08:58.224Z","dependsOn":[],"tier":2} -->
# Format the PackChunks diagnostic paths as UTF-8

## Context

`PackChunks::VerifyManifests` (`Engine/Source/File/PackChunks.cpp:120-140`)
builds its failure diagnostic at `PackChunks.cpp:134` with
`manifestPath.string()`, and `FailMissingRequiredAsset`
(`PackChunks.cpp:186-197`) calls `rAssetPath.string()` twice: in its `LOG` at
line 188 and when appending the path to the exception message at line 191. On
MSVC, `std::filesystem::path::string()` narrows the native UTF-16 path through
the filesystem code page (`__std_fs_code_page()`, microsoft/STL
`stl/inc/filesystem`), which is the non-UTF-8 ANSI code page (`CP_ACP`) unless
the machine's ANSI code page is UTF-8. A path holding a character that code page
cannot represent makes `string()` throw `std::system_error` instead of returning
the diagnostic.

Observed reach:

- ModelViewer's `AddDataSet` (`Projects/ModelViewer/Source/Main.cpp`) calls
  `VerifyManifests` for each `Projects/<Name>/Platforms/VisualStudio2026/Output/Data`
  directory it scans. For a project directory whose name the ANSI code page
  cannot represent and whose manifest fails validation, the throw escapes
  `AddDataSet`, is caught by the `std::runtime_error` handler in `FindDataSets`,
  and ends the rest of the scan, so later project data sets are never listed and
  the logged reason is the conversion failure instead of the manifest problem.
- The engine's `--verify-data` path (`Engine/Source/Main.cpp`, the
  `LaunchOptionFlags::kVerifyData` branch of `ProcessMain`) calls the same
  function on the resolved data directory, so a `--data-directory` with such a
  name and a failing manifest throws instead of printing the diagnostic and
  returning 1.
- `FailMissingRequiredAsset` runs during `FileManager` construction and on the
  eager-load task. ModelViewer lists a data set whose manifests pass and whose
  packs exist, so a truncated lazy pack with a valid manifest is listed and,
  once selected, reaches the `ValidateChunkLocation` size rejection at
  `PackChunks.cpp:361-363`. With such a pack path, line 188 throws
  `std::system_error` before the asset error is assembled; ModelViewer's
  `FileManager` construction catch (`Projects/ModelViewer/Source/Main.cpp`, the
  `catch (const std::system_error&)` that rethrows ahead of the
  `std::runtime_error` handler) sends it to the crash handler instead of the
  logged and dialog-shown startup error. A data-set switch still exits without
  remembering the pick, but the asset diagnostic is lost. The engine's
  `ProcessMain` (`Engine/Source/Main.cpp`) has the same rethrow-first catch
  around `FileManager` construction, so a game launch with such a
  `--data-directory` loses the diagnostic the same way.

Root cause: the narrowing conversion in `path::string()`. The repository
already formats paths as UTF-8 through `std::formatter<std::filesystem::path>`
(`Common/Log/LogFormatters.h:72-84`, appending `path::native()` to the thread
workbuffer) and converts UTF-16 with `common::ToString(std::wstring_view)`
(`Common/StringUtils.h:26`).

Every consumer of `rError` treats it as UTF-8 text: ModelViewer's `AddDataSet`
logs it through `LOG`, and `--verify-data` logs it and writes it to stderr. The
`FailMissingRequiredAsset` exception text is logged as UTF-8 by its callers and
also passed to `engine::ShowStartupError` (`Engine/Source/LaunchOptions.cpp`),
which hands it to `MessageBox` with a `const char*`, the ANSI `MessageBoxA`
that reads the bytes in the ANSI code page.

## Design

Recommended: at `PackChunks.cpp:134`, pass `manifestPath` itself to
`std::format` instead of `manifestPath.string()`, so the repository's path
formatter writes it as UTF-8. Both callers run on a thread with a live
`ThreadLocal`, which that formatter requires: the engine's `ProcessMain` runs
inside `ThreadLocal::Entry`, and ModelViewer's `AddDataSet` already formats
paths through `LOG` before reaching this call. The formatter reaches this
translation unit through `Common/Common.h`, which the PCH includes. This reuses
the existing path formatting rather than adding a conversion call.

Recommended for `FailMissingRequiredAsset`: pass `rAssetPath` itself to the
line-188 `LOG`, and build the exception message with `std::format` passing
`rAssetPath`, so both use the same path formatter. Both of its threads carry a
live `ThreadLocal`: construction runs on the main thread inside
`ThreadLocal::Entry`, and the eager-load task is launched through
`common::ThreadLocal::Entry` (`PackChunks.cpp:422`). The message's dialog
encoding is pre-staged in `## Unresolved decisions`.

No format, version, determinism/CRC, wire, replay, threading, or allocation
policy changes: this is a startup and tool-time diagnostic string, and the
manifest trust check itself is unchanged.

## Critical files

- `Engine/Source/File/PackChunks.cpp`
- `Engine/Source/LaunchOptions.cpp` (option B only)

## In scope

- `PackChunks::VerifyManifests` in `Engine/Source/File/PackChunks.cpp`: the
  `std::format` call that builds `rError` (line 134) — replace the
  `manifestPath.string()` argument with a UTF-8 path conversion.
- `FailMissingRequiredAsset` in `Engine/Source/File/PackChunks.cpp`: its `LOG`
  (line 188) and the exception-message assembly (lines 190-194) — replace both
  `rAssetPath.string()` uses with a UTF-8 path conversion.
- `engine::ShowStartupError` in `Engine/Source/LaunchOptions.cpp` only if the
  user picks option B in `## Unresolved decisions`, limited to that option's
  change.

## Unresolved decisions

- Startup-error dialog encoding. After the fix the `FailMissingRequiredAsset`
  message is UTF-8, and `ShowStartupError` shows it through `MessageBoxA`, so a
  non-ASCII path character displays as mismatched characters in the dialog
  while the log keeps the correct path.
  - Option A (recommended): leave `ShowStartupError` unchanged. The dialog still
    shows the reason and the reinstall advice, the log holds the exact path, and
    the change stays inside `PackChunks.cpp`.
  - Option B: have `ShowStartupError` convert its UTF-8 text to UTF-16 and call
    `MessageBoxW`. The path then displays correctly, but every
    `ShowStartupError` caller (`Engine/Source/Main.cpp`,
    `Engine/Source/Graphics/Managers/InstanceManager.cpp`,
    `Projects/ModelViewer/Source/Main.cpp`) changes interpretation, and Common
    has no UTF-8-to-UTF-16 helper today, so one would be written.

## Out of scope

- The `.string()` calls in `FileManager.cpp`, `FileManager.h`, and
  `DifferenceStreamWriter.cpp`: same pattern, but not shown reachable with a
  non-representable path by this Plan's evidence.
- `engine::ShowStartupError` under option A, and its other callers under either
  option.
- ModelViewer's data-set scan (`FindDataSets`, `AddDataSet`): its exception
  handling stays as is.
- `VerifyManifests`'s signature and its callers.

## Acceptance criteria

- `PackChunks::VerifyManifests` no longer calls `path::string()`, and the
  `rError` text names the manifest path in UTF-8.
- `FailMissingRequiredAsset` no longer calls `path::string()`; its log line and
  exception message name the asset path in UTF-8.
- The ModelViewer and BrokenEngineSandbox client and server builds compile.
- Optional live check (the supplied evidence records no reproduction run): in a
  checkout, create `Projects/<name>/Platforms/VisualStudio2026/Output/Data` for a
  `<name>` holding a character outside the machine's ANSI code page (for
  example CJK on a Windows-1252 machine), holding every `<type>.pack` and at
  least one corrupt `.manifest`; launch ModelViewer and confirm the log shows a
  `ModelViewer data set "..." not listed: Required asset "..." is missing or corrupt`
  warning for it rather than `ModelViewer data set scan of the executable checkout failed`.

## Notes

- Risk tier 2: trigger is a scoped runtime behavior change in one subsystem
  (File) — diagnostics no longer throw — with no change to what the manifest
  or pack checks trust. Option B adds a startup-dialog text conversion;
  reclassify if the user picks it.
- Found by adversarial review of the ModelViewer data-set drop-down change,
  which added the `AddDataSet` call into `VerifyManifests` and listed project
  data sets that reach `FailMissingRequiredAsset` on selection;
  `PackChunks.cpp` was outside that change's approved scope.
