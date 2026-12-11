<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T01:14:06.369Z","dependsOn":[],"tier":2} -->
# Format DataPacker Main Diagnostic Paths as UTF-8

## Context

`std::filesystem::path::string()` converts the native UTF-16 path through the
ANSI code page. DataPacker's diagnostic reporter
(`DataPacker/Source/DiagnosticReporter.cpp`, `NormalizeUtf8`) decodes every
message through `common::Utf8ToWide`, which reads the text as UTF-8 and falls
back to the ANSI code page only when the whole text is not valid UTF-8, and
`LOG` writes its text as UTF-8. So a diagnostic that narrows a path with
`.string()` shows a non-ASCII path component wrongly: on English Windows with
code page 1252 a component named `Â©` (U+00C2 U+00A9) narrows to the bytes
`C2 A9`, which are valid UTF-8 and are displayed as `©` (a read-only byte probe
confirmed both decodings, and the installed MSVC filesystem implementation
confirmed the ANSI conversion). A character the ANSI code page cannot represent
makes `.string()` throw `std::system_error` instead of producing the
diagnostic.

The pattern runs through `DataPacker/Source/Main.cpp`. Diagnostic sites that
narrow a path with `.string()`:

- `RecordPublishIdentity`: the publish-identity write-failure exception.
- `PublishManifestAndPack`: `lockedFailure` and the `pendingFailure` publish
  message.
- `DiscoverExportJobsAndAggregateDirty`: the two `kDebug` `LOG` calls (pack
  older than fingerprint, cached chunk differs).
- `SortAndCheckDuplicateExportJobs`: the duplicate-asset exception (four
  paths).
- `CheckPendingPacksUnlocked`: the `lockedPacks` list.
- `ReadTuningConstants`: the local `file` string used only in its exception
  messages.
- `GetRepositoryRootFromExecutable`: both unexpected-layout exceptions.

`std::formatter<std::filesystem::path>` (`Common/Log/LogFormatters.h`) converts
`rPath.native()` to UTF-8 in the thread's workbuffer and asserts a live
`common::gpThreadLocal`. Every site above runs on the main thread, which
`main` enters through `common::ThreadLocal::Entry(ProcessMain, ...)`, so the
formatter's thread-local requirement holds there. The Engine pack diagnostics
already format paths this way (`Engine/Source/File/PackChunks.cpp`,
`PackChunks::VerifyManifests`, `FailMissingRequiredAsset`).

## Design

Recommended: at each site above, pass the `std::filesystem::path` itself as the
`std::format`/`LOG` argument instead of its `.string()`, keeping every message's
wording byte-for-byte. In `ReadTuningConstants`, remove the local `file` string
and format `rTuningPath` in each message. Rationale: it reuses the existing path
formatter, the same fix the Engine pack diagnostics took, with no new helper.

Tier 2 trigger: one subsystem's tool behavior (DataPacker diagnostic text); no
public signature, determinism/CRC, wire, serialization, `.pack`, `kiVersion`,
replay, threading, or trust-boundary exposure. Allocation: the formatter writes
in the workbuffer; the exception messages already allocate an owning
`std::string`.

## Critical files

- `DataPacker/Source/Main.cpp`

## In scope

- The `.string()` arguments of the diagnostic messages and `LOG` calls listed in
  `## Context`, in `RecordPublishIdentity`, `PublishManifestAndPack`,
  `DiscoverExportJobsAndAggregateDirty`, `SortAndCheckDuplicateExportJobs`,
  `CheckPendingPacksUnlocked`, `ReadTuningConstants`, and
  `GetRepositoryRootFromExecutable`.

## Out of scope

- `RunCommand`'s `.string()` conversions that build the per-project argument
  strings: they are arguments, not diagnostics.
- Every other DataPacker source file, Engine, and Common.
- `common::LastErrorString` text encoding, `DiagnosticReporter.cpp`, and
  `common::Utf8ToWide`.
- Message wording, log categories, and severities.

## Acceptance criteria

- No `.string()` call remains in the diagnostic messages and `LOG` calls
  `## In scope` names (diff check).
- Every changed message and `LOG` keeps its wording, category, and severity
  (diff check).
- DataPacker builds in Debug and Release.

## Notes

No live run reproduced a non-ASCII path; the supplied evidence records none.
Found by code review of the DataPacker publish-identity write and deferred as
pre-existing.
