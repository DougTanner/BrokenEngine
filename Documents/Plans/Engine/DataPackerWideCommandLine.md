<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T14:51:16.640Z","dependsOn":[],"tier":2} -->
# Pass DataPacker Command-Line Directories Without ANSI Narrowing

## Context

DataPacker's directory arguments travel as ANSI `char*` text from the process
entry to `FileManager`:

- `main` (`DataPacker/Source/Main.cpp`) takes the CRT's narrow `char* argv[]`,
  which the CRT builds from the command line through the ANSI code page, and
  hands it through `ProcessMain`, `RunCommand`, `RunProject`, `MainThread`, and
  `MaterializeData` to the `FileManager` constructor
  (`FileManager(std::span<char*> argvSpan, ...)`,
  `DataPacker/Source/FileManager.h`).
- For the zero-argument run, `RunCommand` gets the repository root as a wide
  `std::filesystem::path` from `GetRepositoryRootFromExecutable` (module file
  name), then narrows it with `path::string()` into `engineDataDirectory`,
  `projectDataDirectory`, and `outputDirectory` to build a `char*` argument
  array for `RunProject`.
- The `FileManager` constructor assigns `argvSpan[1..3]` to
  `mpInputDirectories[0]`, `mpInputDirectories[1]`, and `mOutputDirectory`
  (converting back from ANSI), and its `kDebug` `LOG` calls for the output,
  engine data, game data, and cache directories narrow those paths again with
  `.string()`.

`path::string()` converts through `__std_fs_code_page()` (the ANSI code page;
DataPacker builds with `CharacterSet` MultiByte and sets no UTF-8 locale or
`activeCodePage`) and throws `std::system_error` for a character the code page
cannot represent (MSVC 14.52 `include/filesystem`, `_Check_convert_result`). A
repository checked out under a directory whose name holds such a character (for
example `漢` under code page 1252) therefore fails in `RunCommand` with a
conversion error before any export, and the explicit-argument form cannot carry
that directory at all. This is functional, not diagnostic: the bytes become the
paths DataPacker reads and writes. Found while executing a DataPacker diagnostic
encoding change, whose scope excluded `RunCommand`'s argument strings.

## Design

Recommended: make the argument chain wide end to end, mirroring today's shape.

- Replace `main(int, char*[])` with `wmain(int, wchar_t*[])`; the MSVC linker
  selects the wide CRT entry for a console program that defines `wmain`. Pass
  `wchar_t*` arrays through `ProcessMain`, `RunCommandWithExceptionHandling`,
  `RunCommand`, `RunProject`, `MainThread`, and `MaterializeData`.
- In `RunCommand`, build `engineDataDirectory`, `projectDataDirectory`, and
  `outputDirectory` as `std::wstring` from each path's `.native()` instead of
  `.string()`, and compare `--materialize-data` against a wide literal.
- Change the `FileManager` constructor parameter to `std::span<wchar_t*>`; the
  path assignments from `argvSpan` then take UTF-16 directly.
- In `FileManager::FileManager`, pass each path itself to the `kDebug` `LOG`
  calls instead of `.string()`, so Common's
  `std::formatter<std::filesystem::path>` (`Common/Log/LogFormatters.h`)
  writes UTF-8; the constructor runs on the main thread inside
  `common::ThreadLocal::Entry` (`main` in `Main.cpp`), the formatter's
  precondition.

Alternative: keep `main` and read `CommandLineToArgvW(GetCommandLineW())` as
`Engine/Source/LaunchOptions.cpp` does; it needs an extra `LocalFree` owner
for the same result, so `wmain` is the recommendation.

Tier 2 trigger: one subsystem's tool behavior (DataPacker's command-line
handling). The accepted arguments, their count check, and the
`--materialize-data` trust check are unchanged; no determinism/CRC, wire,
`.pack`, `kiVersion`, replay, or threading exposure. Every argument path stays
on the main thread.

## Critical files

- `DataPacker/Source/Main.cpp`
- `DataPacker/Source/FileManager.h`
- `DataPacker/Source/FileManager.cpp`

## In scope

- `main`, `ProcessMain`, `RunCommandWithExceptionHandling`, `RunCommand`,
  `RunProject`, `MainThread`, and `MaterializeData` in
  `DataPacker/Source/Main.cpp`: the argument array's element type and
  `RunCommand`'s three directory strings and `--materialize-data` comparison.
- The `FileManager` constructor declaration (`FileManager.h`) and definition
  (`FileManager.cpp`): its parameter type and every `.string()` in its body
  except `mProjectName`'s.

## Out of scope

- `mProjectName` (`FileManager.cpp`, built from
  `mpInputDirectories[1].parent_path().filename().string()`) and every other
  functional path narrowing in DataPacker (asset identity, file-name
  comparisons, third-party file opens).
- Diagnostic `.string()` narrowings outside `FileManager::FileManager`.
- Argument count and value validation beyond the element type change.
- `GetRepositoryRootFromExecutable`'s module-name lookup.

## Acceptance criteria

- No `.string()` remains in `RunCommand`, and none in
  `FileManager::FileManager` except `mProjectName`'s (Grep).
- `main` is replaced by `wmain`, and no function between it and the
  `FileManager` constructor converts an argument to narrow text (code read).
- An all-ASCII run produces the same `kDebug` lines as before (diff check of
  the formatted arguments: each path argument replaces its `.string()`).
- DataPacker builds `Release|x64` through `/compile`, and a zero-argument
  DataPacker run from the repository exports as before.

## Notes

No run from a repository path holding a character outside the ANSI code page
was recorded; the supplied evidence records none. Other DataPacker code narrows
absolute paths functionally, so such a repository may still fail later in the
export after this change; this Plan settles only the argument chain.
