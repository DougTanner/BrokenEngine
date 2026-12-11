<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T02:22:50.166Z","dependsOn":[],"tier":3} -->
# Publish the Shared data publish identity by rename

## Context

DataPacker records a publish identity in `SharedDataPublish.txt` beside a
project's `Output\Data` (`GetPublishIdentityPath` in
`DataPacker/Source/Main.cpp`). Two readers compare it against a saved identity:

- `Get-AgentSharedDataStamp` in `.agents/scripts/AgentScriptCommon.psm1` opens
  the file with `[IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete`.
- The `PrepareModelViewerData` target in
  `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` reads it
  with the property function `$([System.IO.File]::ReadAllText(...))` into
  `CurrentSharedDataPublishIdentity`. `File.ReadAllText` opens with read sharing
  only, and an MSBuild property function cannot choose a share mode.

`RecordPublishIdentity` writes the identity in place: `CreateFileW` with
`CREATE_ALWAYS` (truncate) on `SharedDataPublish.txt`, then one `WriteFile`.
Two defensive pieces exist only because of that in-place write:

1. A sharing-violation retry loop around the open, with the constants
   `kiSharingViolationRetries` and `kSharingViolationRetryInterval`. Its comment
   states the cause: ModelViewer's build holds a share-read-only handle, so the
   truncating write open fails with `ERROR_SHARING_VIOLATION` meanwhile.
2. In `MainThread`, the guard that calls `RecordPublishIdentity` when the
   identity is absent also treats a zero-length file as absent
   (`std::filesystem::file_size(identityPath) == 0`). Its comment states the
   cause: an interrupted write leaves an empty file.

The same in-place write is why the `Get-AgentSharedDataStamp` comment says a
read during the write "may still fail or see a truncated token", and why
`.agents/skills/compile/references/runtime-data-mode.md`
`## Generated Data directory inventory` says ModelViewer's precompile check
fails "with an MSBuild evaluation error when the file cannot be read, such as
during a DataPacker write".

Root cause, from code reading of the current source: the identity is published
by truncating and rewriting the live file, so a reader can observe a missing,
empty, or partial token, and a share-read-only reader blocks the writer.
DataPacker already publishes packs with a POSIX replace-if-exists rename that
succeeds while delete-sharing readers hold the old file
(`PublishManifestAndPack`, `FILE_RENAME_FLAG_POSIX_SEMANTICS |
FILE_RENAME_FLAG_REPLACE_IF_EXISTS` through `SetFileInformationByHandle`). Only
one DataPacker runs per Windows session (the `BrokenEngineDataPacker` mutex in
`ProcessMain`), and no actor runs DataPacker from another Windows session, so a
fixed temporary name has one writer.

## Design

Author's recommendation, with rationale:

1. `RecordPublishIdentity` writes the token to a temporary file beside
   `SharedDataPublish.txt` (recommended name `SharedDataPublish.txt.tmp`;
   `CREATE_ALWAYS`, so a temporary left by an interrupted run is overwritten),
   then renames it onto `SharedDataPublish.txt` with the same POSIX
   replace-if-exists rename the pack swap uses. Readers then see either the old
   complete token or the new one, never an empty or partial file. When building
   the `FILE_RENAME_INFO` would duplicate `PublishManifestAndPack`'s
   construction, extract that construction into one static helper both call.
   A rename failure throws the existing write-failure exception, so the run
   still fails before any output write.
2. Remove the sharing-violation retry loop and its two constants: the writer
   opens only its own temporary file, so no reader can block the open.
3. In `MainThread`, drop the `file_size == 0` arm and keep the absence test: an
   interrupted write now leaves the previous file or none, never an empty one.
4. Make every reader share delete, so the rename succeeds while a reader holds
   the file. The scripts' reader already shares `ReadWrite | Delete`. Replace
   the `ModelViewer.vcxproj` property-function read with a reader that opens a
   `FileStream` with `FileShare.ReadWrite | FileShare.Delete`, recommended as a
   `RoslynCodeTaskFactory` inline task declared in `ModelViewer.vcxproj` and
   invoked inside `PrepareModelViewerData` under the same conditions as the
   current read, outputting the trimmed text to
   `CurrentSharedDataPublishIdentity`. Rationale: it needs no extra process and
   keeps the share mode explicit and parallel to the scripts' reader; an `Exec`
   of `pwsh` is the alternative, at one process launch per build.
5. Update the text that becomes false: the `Get-AgentSharedDataStamp` comment,
   the `runtime-data-mode.md` sentence on the MSBuild evaluation error during a
   DataPacker write, and the `DataPacker/Source/AGENTS.md`
   `## Output Structure` sentences on writing the identity when the file is
   absent or empty.

Tier 3 trigger: the change spans independently owned subsystems (DataPacker's
publish and ModelViewer's MSBuild precompile check) and changes a cross-process
file-sharing contract between them. No determinism/CRC, wire, `.pack`,
`kiVersion`, replay, or allocation exposure; the identity's content and
meaning are unchanged.

## Critical files

- `DataPacker/Source/Main.cpp`
- `DataPacker/Source/AGENTS.md`
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/compile/references/runtime-data-mode.md`

## In scope

- `DataPacker/Source/Main.cpp`: `RecordPublishIdentity` (temporary write and
  rename; removal of the retry loop and `kiSharingViolationRetries` /
  `kSharingViolationRetryInterval`), the identity guard and its comment in
  `MainThread`, and `PublishManifestAndPack` only as far as extracting a shared
  rename-info helper.
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`: the
  `CurrentSharedDataPublishIdentity` read in `PrepareModelViewerData` and the
  inline task declaration it needs.
- Any other reader of `SharedDataPublish.txt` present when this Plan executes
  that does not share delete (see `## Coordination`).
- `.agents/scripts/AgentScriptCommon.psm1`: the comment above
  `Get-AgentSharedDataStamp` only.
- `.agents/skills/compile/references/runtime-data-mode.md`
  `## Generated Data directory inventory`: the sentence on ModelViewer's
  identity check failure modes.
- `DataPacker/Source/AGENTS.md` `## Output Structure`: the publish-identity
  paragraph.

## Out of scope

- The identity's content, its generation, `BT_DATAPACKER_PUBLISH_IDENTITY`, and
  when a run records an identity.
- The data stamp format, `Resolve-CompileContext.ps1` mode selection, and the
  scripts' treatment of an empty or unreadable identity as unavailable.
- The `PrepareModelViewerData` identity comparison and its `Error` text, and
  every other part of `ModelViewer.vcxproj`.
- Pack, manifest, and header publication behavior.

## Coordination

`Documents/Plans/ChangeWorkflow/LinkedWorktreeGameBuildPublishIdentityCheck.md`
adds an MSBuild identity check for game builds and may add a reader of
`SharedDataPublish.txt` in `Engine.props`. Whichever of the two lands second
makes that reader share delete as this Plan's reader does: a share-read-only
reader would make this Plan's rename fail while it holds the file.

## Acceptance criteria

- `RecordPublishIdentity` publishes by temporary write and POSIX rename, no
  sharing-violation retry or its constants remain, and the `MainThread` guard
  tests only absence (diff check).
- Every reader of `SharedDataPublish.txt` opens it sharing read, write, and
  delete (diff check plus a repository search for the file name).
- DataPacker builds in Debug and Release, and a `/compile` ModelViewer build in
  a linked worktree under Shared data mode succeeds while the identity is
  unchanged. The mismatch failure path may be settled by code reading; say so.
- A DataPacker run that records an identity leaves a nonempty
  `SharedDataPublish.txt` and no temporary file. While a PowerShell `FileStream`
  holds `SharedDataPublish.txt` open sharing `ReadWrite | Delete`, the rename
  still succeeds. When the verifying session cannot run DataPacker against an
  output it owns, settle this by code reading and say so. The supplied evidence
  records no harness setup.

## Notes

- Found by over-engineering review of the publish-identity write; both
  simplifications were accepted as follow-ups rather than applied in that
  change.
- `RecordPublishIdentity`'s write-failure exception formats `identityPath` and
  its `common::LastErrorString()` text as UTF-8.
