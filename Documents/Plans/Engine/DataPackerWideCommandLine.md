<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T14:51:16.640Z","dependsOn":[],"tier":2} -->
# Pass DataPacker Command-Line Directories Without ANSI Narrowing

## Context

DataPacker's directory arguments travel as narrow `char*` text in the process
code page from the process entry to `FileManager`:

- `main` (`DataPacker/Source/Main.cpp`) takes the CRT's narrow
  `char* argv[]`, which the CRT builds from the command line through the
  process code page, and hands it through `ProcessMain`, `RunCommand`,
  `RunProject`, `MainThread`, and `MaterializeData` to the `FileManager`
  constructor (`FileManager(std::span<char*> argvSpan, ...)`,
  `DataPacker/Source/FileManager.h`).
- For the zero-argument run, `RunCommand` gets the repository root as a wide
  `std::filesystem::path` from `GetRepositoryRootFromExecutable` (module file
  name), then narrows it with `path::string()` into `engineDataDirectory`,
  `projectDataDirectory`, and `outputDirectory` to build a `char*` argument
  array for `RunProject`.
- The `FileManager` constructor assigns `argvSpan[1..3]` to
  `mpInputDirectories[0]`, `mpInputDirectories[1]`, and `mOutputDirectory`
  (converting back from the process code page), and its `kDebug` `LOG` calls
  for the output, engine data, game data, and cache directories narrow those
  paths again with `.string()`.

This Plan was written when DataPacker's process code page was the ANSI code
page. There, `path::string()` converts through `__std_fs_code_page()` and
throws `std::system_error` for a character the code page cannot represent
(MSVC 14.52 `include/filesystem`, `_Check_convert_result`), so a repository
checked out under a directory whose name holds such a character (for example
`漢` under code page 1252) failed in `RunCommand` with a conversion error
before any export, and the explicit-argument form could not carry that
directory at all. Found while executing a DataPacker diagnostic encoding
change, whose scope excluded `RunCommand`'s argument strings.

`DataPacker.exe` now embeds an application manifest
(`DataPacker/Platforms/VisualStudio2026/DataPacker.manifest`) that makes its
process code page UTF-8 on Windows 10 version 1903 and later
(`DataPacker/Source/AGENTS.md` `## Architecture`). The CRT builds the narrow
`argv` from the process code page, and `__std_fs_code_page()` returns `CP_ACP`
in the C locale, so `argv`, `path::string()`, and `path(std::string)` along
this whole chain are UTF-8 and represent every character. The failure above
is therefore expected not to reproduce on those builds; earlier Windows builds
ignore the manifest and keep the ANSI code page, which that manifest change
accepted.

## Design

First re-verify the premise: confirm by code read that `DataPacker.manifest`
still declares `activeCodePage` `UTF-8` and that `DataPacker.vcxproj` still
embeds it in both configurations, and that no function between `main` and
the `FileManager` constructor converts an argument other than through the
process code page. If both hold, the author recommends treating the problem as
gone (no edit). Only if the premise no longer holds, the recommended fix
follows.

Recommended fix: make the argument chain wide end to end, mirroring today's
shape.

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

- The premise re-verification in `## Design` is recorded with its code-read
  evidence; when it shows the problem gone, no file changes and the criteria
  below do not apply.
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
was recorded, before or after the manifest; the supplied evidence records none.
Without the manifest, other DataPacker code narrows absolute paths
functionally, so such a repository could still fail later in the export after
this change; this Plan settles only the argument chain.
