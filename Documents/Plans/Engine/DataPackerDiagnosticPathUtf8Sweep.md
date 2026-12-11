<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T14:51:19.198Z","dependsOn":[],"tier":2} -->
# Format DataPacker Diagnostic Paths as UTF-8 Outside Main.cpp

## Context

`DataPacker/Source/Main.cpp` formats the paths in its diagnostic messages and
`LOG` calls through Common's `std::formatter<std::filesystem::path>`
(`Common/Log/LogFormatters.h`), which writes `rPath.native()` as UTF-8, and
passes Windows error text appended beside a path as `common::Utf8ToWide(...)`,
which `std::formatter<std::wstring>` writes as UTF-8. The rest of DataPacker
still narrows paths with `path::string()` inside messages, about 190 lines
across these files (Grep `\.string\(\)` on lines holding `LOG(`,
`std::format(`, `_error(`, `Fail(`, or `exception`):
`Attribution.cpp`, `BlenderExport.cpp`, `DiagnosticReporter.cpp`,
`FileManager.cpp`, `InputFingerprint.cpp`, and under `ExportJobs/`:
`ExportCubemapIbl.cpp`, `ExportIsland.cpp`, `ExportJob.cpp`, `ExportScene.cpp`,
`ExportShader.cpp`, `ExportTexture.cpp`, `Island/BakeIslandIntermediates.cpp`,
`Island/BakeRoute.cpp`, `Island/GaeaArchetype.cpp`,
`Island/ProcessBakedRegion.cpp`, `Island/PublishedIslandBake.cpp`,
`Island/SubdivideBeachBand.cpp`, `Scene/AssimpSceneDecoder.cpp`,
`Texture/MigrateLegacyIntermediates.cpp`, and `Texture/Texture.cpp` (all under
`DataPacker/Source/`).

`path::string()` converts through the ANSI code page (DataPacker builds with
`CharacterSet` MultiByte and sets no UTF-8 locale) and throws
`std::system_error` for a character the code page cannot represent (MSVC 14.52
`include/filesystem`, `_Check_convert_result`), replacing the real error with a
conversion error. For a representable non-ASCII character the ANSI bytes reach
`diagnostic::Report`, whose `NormalizeUtf8`
(`DataPacker/Source/DiagnosticReporter.cpp`) decodes the whole message through
`common::Utf8ToWide`, falling back to the ANSI code page only when the whole
text is not valid UTF-8 (`Common/StringUtils.cpp`); ANSI bytes that happen to
be valid UTF-8 (`Â©` under code page 1252 is `C2 A9`, UTF-8 for `©`) display
wrong, and `LOG` writes the ANSI bytes into UTF-8 output.

Two messages build their text through a standard exception whose `what()` adds
ANSI text the caller does not format:

- `PublishManifestAndPack` (`Main.cpp`) throws
  `std::filesystem::filesystem_error("Failed to publish manifest",
  rTemporaryManifestFile, rManifestFile, renameError)`. MSVC builds its
  `what()` from the `system_category` message and both paths narrowed through
  the ANSI code page, replacing unrepresentable characters
  (`include/filesystem`, `filesystem_error::_Pretty_message`), and the
  top-level catch in `RunCommandWithExceptionHandling` reports that text.
- `InputFingerprint.cpp`'s open and inspect failures throw `std::system_error`
  with a formatted path message, to which `what()` appends the ANSI
  `system_category` message; formatting the path as UTF-8 there alone would mix
  encodings in one message.

Found while executing the `Main.cpp` diagnostic change, whose scope excluded
every other DataPacker file and the `filesystem_error` in
`PublishManifestAndPack`.

## Design

Recommended, per message:

- Pass the `std::filesystem::path` (or the `.filename()`, `.stem()`,
  `.extension()`, or `.parent_path()` path) itself as the `std::format` or `LOG`
  argument instead of its `.string()`. A `"..." + path.string()` concatenation
  becomes one `std::format` over the same text, keeping the wording
  byte-for-byte.
- When the same message appends runtime text that is not UTF-8 by
  construction — `rException.what()`, `common::LastErrorString()`, a
  `system_category` message, or child-process output — pass it as
  `common::Utf8ToWide(<text>)`, which keeps valid UTF-8 unchanged and converts
  ANSI text, so the message stays in one encoding. This is correct before and
  after `Documents/Plans/Engine/WindowsSystemMessageUtf8.md` lands.
- Replace the `filesystem_error` in `PublishManifestAndPack` with a
  `std::runtime_error` over the same `what()` shape,
  `Failed to publish manifest: <system message>: "<from>", "<to>"`, formatting
  both paths and `common::Utf8ToWide(renameError.message())`; nothing in
  DataPacker catches `filesystem_error` by type.
- Replace the two `std::system_error` throws in `InputFingerprint.cpp` with
  `std::runtime_error` over the same `what()` shape,
  `<message>: <system message>`, capturing `GetLastError()` before formatting;
  nothing in DataPacker catches `system_error` by type.

The path and wide-string formatters assert a live `common::gpThreadLocal`.
Export jobs run under `common::ThreadLocal::Entry` (the `std::async` launch in
`Main.cpp`'s `RunDirtyExport`); confirm per site that its thread holds one,
from the thread's creation or other path formatting on it.

Tier 2 trigger: one subsystem's tool behavior (DataPacker diagnostic text).
The changed text reaches only `LOG`, `diagnostic::Report`, export-failure
messages, and exception messages, never a pack, manifest, header, cache key,
identity, or child-process command line; no determinism/CRC, wire, `.pack`,
`kiVersion`, replay, or threading change.

## Critical files

- `DataPacker/Source/Main.cpp`
- `DataPacker/Source/InputFingerprint.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- The other files `## Context` lists.

## In scope

- In the files `## Context` lists: every `.string()` on a path whose result is
  used only as an argument of a `LOG` call, a `std::format` that builds a
  `LOG`, exception, `diagnostic::Record`, or export-failure message, or a string
  concatenation that builds an exception message; and the appended runtime text
  in those same messages.
- `PublishManifestAndPack`'s manifest-rename `filesystem_error` in
  `DataPacker/Source/Main.cpp`.
- The two `std::system_error` throws in `InputFingerprint.cpp`.

## Out of scope

- Every `.string()` whose result becomes a path, file name, cache or
  fingerprint key, CRC input, JSON key, generated name, comparison operand,
  third-party API argument, or child-process command line (for example
  `ExportJob.cpp`'s `mRelativeFile` and chunk CRC, `BakeRoute.cpp`'s
  `variablesFile` name, `InputFingerprintCache::PathKey`).
- `FileManager::FileManager`, `LoadGltfModel` and the `GltfSceneDecoder`
  constructor in `Scene/GltfSceneDecoder.cpp`, the `AssimpSceneDecoder`
  constructor in `Scene/AssimpSceneDecoder.cpp`, and `LoadMesherMesh` in
  `Island/BakeRoute.cpp`.
- Messages that format `mRelativeFile` or another existing `std::string`.
- `common::LastErrorString`'s implementation, `DiagnosticReporter`'s
  `NormalizeUtf8`, `common::Utf8ToWide`, and the Common formatters.
- Message wording, log categories, and severities.

## Acceptance criteria

- Grep `\.string\(\)` in the `## Context` files returns no line where the result
  feeds only a message as `## In scope` defines (code read of each remaining
  match).
- Every changed message keeps its wording, `LOG` category, and severity; for an
  all-ASCII path and ASCII appended text its produced text is byte-identical to
  today's (diff check; the `filesystem_error` and `system_error` replacements
  keep their `what()` shape).
- No changed message mixes a UTF-8 path with ANSI appended text (code read of
  each appended argument).
- Each changed site's thread holds a live `common::gpThreadLocal` (code read
  recorded per function).
- DataPacker builds `Release|x64` through `/compile`.

## Notes

No run with a path outside the ANSI code page was recorded for these sites; the
supplied evidence records none. Standard-library calls such as
`std::filesystem::remove` and `create_directories` still throw
`filesystem_error` with ANSI `what()` text; they are not in this Plan.
