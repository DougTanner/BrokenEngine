<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:17:01.837Z","dependsOn":[],"tier":2} -->
# Return Windows System Error Messages as UTF-8

## Context

`common::HresultToString` and `common::LastErrorString`
(`Common/WindowsUtils.cpp`) call `FormatMessage`, which resolves to
`FormatMessageA` in this non-`UNICODE` build, and return the text in the ANSI
code page: `HresultToString` passes language `0` and `LastErrorString` passes
`MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT)`, so a non-English Windows returns
localized, non-ASCII ANSI text. The consumers read UTF-8:

- `LOG` writes its text as UTF-8; `Common/Log/LogFormatters.h` converts wide
  strings and paths to UTF-8. `LOG` callers include `common::CheckHresult`
  (`Common/ErrorUtils.cpp`), `Engine/Source/Audio/AudioManager.cpp`,
  `Engine/Source/CrashReport.cpp`, and
  `Engine/Source/Input/RawInputManager.cpp`; DataPacker's
  `DataPacker/Source/BlenderExport.cpp` puts `LastErrorString` into an
  exception message.
- `engine::ShowStartupError` (`Engine/Source/LaunchOptions.cpp`) reads its text
  through `common::Utf8ToWide`, which decodes the whole text with the ANSI code
  page only when it is not valid UTF-8. `Engine/Source/Main.cpp` appends
  `HresultToString` to the `Windows::Foundation::Initialize` failure text
  passed to it, so the dialog shows the message correctly only while the ANSI
  bytes are not valid UTF-8.

## Design

Recommended: in both functions call `FormatMessageW` into a `wchar_t` buffer,
keeping each function's language argument, and convert the result with
`common::ToString` (`Common/StringUtils.h`, UTF-16 to UTF-8), preserving
`TrimSystemMessage`'s removal of trailing `\r`, `\n`, `.`, and space. The return
type stays `std::string`, now UTF-8; no caller changes.

Tier 2 trigger: one subsystem's runtime behavior (`Common` Windows utilities);
signatures, callers, and trust boundaries stay unchanged. No determinism/CRC,
wire, serialization, `.pack`, replay, or threading exposure. Allocation is
unchanged in kind: both functions already return an owning `std::string`.

## Critical files

- `Common/WindowsUtils.cpp`

## In scope

- `common::HresultToString`, `common::LastErrorString`, and
  `TrimSystemMessage` in `Common/WindowsUtils.cpp`.

## Out of scope

- Callers of either function, `engine::ShowStartupError`, and
  `common::Utf8ToWide`.
- `std::filesystem::path::string()` diagnostic conversions.

## Acceptance criteria

- Both functions call `FormatMessageW` and return the `common::ToString`
  conversion of its trimmed text (diff check).
- English Windows output is byte-identical to today's for an ASCII message (for
  example `HresultToString(E_FAIL)`), including the trimmed tail.
- Client, server, and DataPacker build.

## Notes

No live `/agent-harness` run reproduced a localized message; the supplied
evidence records none.
