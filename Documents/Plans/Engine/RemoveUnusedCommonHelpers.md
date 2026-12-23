<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:37:42.903Z","dependsOn":[],"tier":2} -->
# Remove unused Common helpers

## Context

These `Common` helpers have no caller. A search of the first-party source at
`619bb6d54` finds only their definitions, declarations, and comments:

- `ConstexprCrcArray` (`Common/Crc.h:114-132`), and `IntToString`
  (lines 24-39), which only `ConstexprCrcArray` calls.
- `FileTimeString` (`Common/WindowsUtils.h:20-21`,
  `Common/WindowsUtils.cpp:91-124`). `Common/AGENTS.md` still recommends it: its
  `WindowsUtils.h` bullet says to prefer the "file-time" helpers.
- `XmIsNan` and `XmIsInf` (`Common/ExternalHeaders.h:180-192`, with their
  comment). The header comment of `Common/Determinism.h` names them at line 13.
- The `Split` template (`Common/StringUtils.h:40-58`). The `Split` calls in
  `Engine/Source/Graphics/Render/GlobalUniforms.cpp` use a local lambda.

An analysis of `Common` found this; no active change caused it.

## Design

Delete the helpers and their comments, and remove the two mentions in
`Common/AGENTS.md` and `Common/Determinism.h`. Search for each name again first,
and keep any helper that has gained a caller.

Tier 2 trigger: removes public `common::` and global functions, which Tier 1
excludes. Behavior does not change: `Crc`, `CrcConsteval`, and their constants
stay as they are, so no CRC value and no `kiVersion` changes.

## Critical files

- `Common/Crc.h`
- `Common/WindowsUtils.h`
- `Common/WindowsUtils.cpp`
- `Common/ExternalHeaders.h`
- `Common/Determinism.h`
- `Common/StringUtils.h`
- `Common/AGENTS.md`

## In scope

- The six helpers named in `## Context`, with their comments.
- The words "file-time" in the `WindowsUtils.h` bullet of `Common/AGENTS.md`,
  and `XmIsNan/XmIsInf` in the header comment of `Common/Determinism.h`.

## Out of scope

- `XMVector3InverseRotateSafe` in `Common/ExternalHeaders.h`. It also has no
  caller, but it stays: the header poisons `XMVector3InverseRotate` and sends
  first-party code to this wrapper.
- Every other helper in these files, and any include cleanup.

## Acceptance criteria

1. No first-party source file or `AGENTS.md` names `ConstexprCrcArray`,
   `IntToString`, `FileTimeString`, `XmIsNan`, or `XmIsInf`, and
   `Common/StringUtils.h` defines no `Split`.
2. `Common/AGENTS.md` recommends no file-time helper.
3. DataPacker, ModelViewer, and the BrokenEngineSandbox client and server build.

## Notes

- The diff, the search, and the builds settle these criteria; no live
  `/agent-harness` run is needed.
