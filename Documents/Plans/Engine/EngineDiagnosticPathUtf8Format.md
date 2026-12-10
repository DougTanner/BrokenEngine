<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:16:59.725Z","dependsOn":[],"tier":3} -->
# Format Engine Diagnostic Paths as UTF-8 Instead of Narrowing Them

## Context

`std::filesystem::path::string()` converts the native UTF-16 path through the
ANSI code page and throws `std::system_error` when a character has no ANSI
mapping (for example `漢` under CP1252). The pack diagnostics in
`Engine/Source/File/PackChunks.cpp` (`PackChunks::VerifyManifests`,
`FailMissingRequiredAsset`) already pass the path itself to `std::format` and
`LOG`, where `std::formatter<std::filesystem::path>`
(`Common/Log/LogFormatters.h`) converts `rPath.native()` to UTF-8 in the
thread's workbuffer, and `engine::ShowStartupError`
(`Engine/Source/LaunchOptions.cpp`) reads its text as UTF-8 through
`common::Utf8ToWide` and `MessageBoxW`. The remaining Engine diagnostics still
narrow with `.string()`, so a path the ANSI code page cannot represent turns a
log line or error message into an exception:

- `Engine/Source/File/FileManager.cpp`: `FailCreateDirectory` (the `LOG` and
  the `message` it builds), the `FileManager` constructor's AppData and data
  directory `LOG` calls, `FileManager::OpenFile`, `FileManager::RemoveFile`,
  and `FileManager::WriteFileAtomically`'s bad-stream, rename-failure, and
  committed `LOG` calls.
- `Engine/Source/File/FileManager.h`: the `WriteFileAtomically` template's
  open-failure `LOG`.
- `Engine/Source/File/DifferenceStreamWriter.cpp`: the save-failure `LOG` in
  the save function and the `RemovePartialFile` lambda in
  `DifferenceStreamWriter::CleanupFiles`.
- `Engine/Source/Graphics/Managers/TextureCache.cpp`: the two invalid-cache
  warnings and the loaded `LOG` in the cache load function, and the saved
  `LOG` in `TextureCache::SaveTextureToCache`.
- `Engine/Source/Profile/ProfileManager.cpp`: the `kbProfilingDump` branch
  builds `%TEMP%\<game::kGameName>\ProfileDump.csv` from `GetTempPathW` and
  passes `filename.string().c_str()` to `common::DiagnosticLog`, whose
  constructor (`Common/Log/DiagnosticLog.cpp`) takes `std::string_view` and
  rebuilds a `std::filesystem::path` from it, again through the ANSI code page.
  `kbProfilingDump` is `true` in Profile builds
  (`Engine/Source/EngineSwitches.h`), so a user profile directory the ANSI code
  page cannot represent throws there.

One reachable case, found by plan audit: an existing `--app-data-directory`
whose name the ANSI code page cannot represent (for example `C:\漢`), with a
regular file occupying its `game::kGameName` child
(`FileManager::ResolveAppDataDirectory` appends that child), makes
`std::filesystem::create_directory` in the `FileManager` constructor fail, and
`FailCreateDirectory`'s own `rDirectoryPath.string()` throws
`std::system_error` before any text reaches `ShowStartupError`. Code review of
the pack-diagnostics change confirmed this as a pre-existing defect. The other
sites follow the same pattern; their reachability with such a path was not
shown individually.

## Design

Recommended: at each site above, pass the `std::filesystem::path` itself as the
`std::format`/`LOG` argument instead of its `.string()`, so the existing path
formatter writes UTF-8. In `FailCreateDirectory`, build the dialog message with
one `std::format` call over the path, keeping its wording byte-for-byte, as
`FailMissingRequiredAsset` does. In `FileManager.h`, the `"{}.tmp"` format
keeps its shape with `rFilename` as the argument.

For the profile dump, recommended: change `common::DiagnosticLog`'s constructor
parameter from `std::string_view filename` to
`const std::filesystem::path& rFilename` (its only caller is
`ProfileManager.cpp`) and pass `filename` directly, so no narrow conversion
happens. This changes a Common signature; the alternative of keeping the
`std::string_view` parameter cannot carry an unrepresentable path.

The path formatter asserts a live `common::gpThreadLocal`; `LOG` itself does
not. Each changed site's thread must already hold one; confirm it per site from
other path or wide-string formatting on the same thread or from the thread's
creation.

Tier 3 trigger: the change spans independently owned subsystems
(`Engine/Source/File`, `Engine/Source/Graphics/Managers`,
`Engine/Source/Profile`, `Common/Log`) and changes the public
`common::DiagnosticLog` constructor signature. No determinism/CRC, wire,
serialization, `.pack`, replay-format, or affinity exposure: only diagnostic
text and the profile-dump file open change. Allocation: the formatter writes in
the workbuffer, so the `LOG` sites allocate no more than today.

## Critical files

- `Engine/Source/File/FileManager.cpp`
- `Engine/Source/File/FileManager.h`
- `Engine/Source/File/DifferenceStreamWriter.cpp`
- `Engine/Source/Graphics/Managers/TextureCache.cpp`
- `Engine/Source/Profile/ProfileManager.cpp`
- `Common/Log/DiagnosticLog.h`
- `Common/Log/DiagnosticLog.cpp`

## In scope

- The `.string()` arguments in the `LOG` calls and the `FailCreateDirectory`
  message listed in `## Context`, in `FailCreateDirectory`, the `FileManager`
  constructor, `FileManager::OpenFile`, `FileManager::RemoveFile`,
  `FileManager::WriteFileAtomically` (both the `.cpp` function and the `.h`
  template), `DifferenceStreamWriter`'s save function and
  `DifferenceStreamWriter::CleanupFiles`, and `TextureCache`'s cache load
  function and `TextureCache::SaveTextureToCache`.
- `common::DiagnosticLog`'s constructor parameter and the `ProfileManager.cpp`
  call that constructs it.

## Out of scope

- `FileManager::BackupExistingFile`'s backup filename built from
  `file.stem().string()` and `file.extension().string()`: a filename, not a
  diagnostic, and its stem and extension come from engine-chosen filenames.
- `Common/Log/Log.cpp` (`EnableLogFile`'s warning) and `Common/ModelMetadata.h`
  `.string()` calls.
- `common::LastErrorString` and `common::HresultToString` text encoding.
- `engine::ShowStartupError` and `common::Utf8ToWide`.
- Message wording, log categories, and severities.

## Acceptance criteria

- No `.string()` call remains in the functions `## In scope` names, and
  `ProfileManager.cpp` passes the path to `common::DiagnosticLog` without a
  narrow conversion.
- `FailCreateDirectory`'s dialog message and every changed `LOG` keep their
  wording, category, and severity (diff check).
- Each changed site's thread holds a live `common::gpThreadLocal` (inspection
  recorded per site).
- Client and server build in Debug and Profile (Profile compiles the
  `kbProfilingDump` branch).

## Notes

No live `/agent-harness` run reproduced the `--app-data-directory` case; the
supplied evidence records none. `ShowStartupError` returns early in agent mode,
so a live check of the dialog text needs a run without `--agent-port`.
