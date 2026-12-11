<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:53:32.672Z","dependsOn":[],"tier":1} -->
# Correct the DataPacker mutex scope in the bootstrap refresh comment

## Context

The comment above the primary data refresh in
`.agents/scripts/Bootstrap-AgentTools.ps1` (the paragraph beginning "Refresh
the primary's generated data that Shared-mode worktrees consume") says the
refresh can block "on DataPacker's own PC-global "BrokenEngineDataPacker"
mutex". `DataPacker/Source/Main.cpp` creates that mutex with
`CreateMutex(nullptr, TRUE, "BrokenEngineDataPacker")`, an unprefixed name.
Microsoft Learn's kernel object namespaces page
(<https://learn.microsoft.com/en-us/windows/win32/termserv/kernel-object-namespaces>)
states: "For processes started under a client session, the system uses the
client session namespace by default." The mutex therefore serializes
DataPacker runs within one logon session only, not across the PC. The comment
is wrong; the code is the intended behavior (no actor runs DataPacker from
another logon session).

## Design

Replace "PC-global" with wording that states the mutex is per logon session.
No code change.

## Critical files

- `.agents/scripts/Bootstrap-AgentTools.ps1`

## In scope

- `.agents/scripts/Bootstrap-AgentTools.ps1`: that one comment phrase.

## Out of scope

- `DataPacker/Source/Main.cpp` and the mutex name.
- The neighboring comment on the bootstrap mutex, which is `Global\`-prefixed
  and correctly PC-global.

## Risk triggers and invariants

- Tier 1: a comment-only change with no behavior or invariant exposure.

## Notes

- Found while adding the publish identity to the Shared data stamp.
