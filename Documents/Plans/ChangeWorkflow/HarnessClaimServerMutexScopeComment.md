<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T15:28:20.047Z","dependsOn":[],"tier":1} -->
# Correct the server mutex scope in the harness claim header comment

## Context

The header comment of
`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1` (line 4) says a project server started without `--agent-port` "holds the
machine-wide single-instance mutex, so no harness server can start beside it".
`Engine/Source/Main.cpp` (around line 966, shared by the client and server
targets) creates that mutex with
`CreateMutex(nullptr, TRUE, game::kGameName.data())`, an unprefixed name with
no `Global\` prefix. Microsoft Learn's kernel object namespaces page
(<https://learn.microsoft.com/en-us/windows/win32/termserv/kernel-object-namespaces>)
states that for processes started under a client session the system uses the
client session namespace by default, so the mutex blocks a second instance only
within one Windows logon session, not across the PC.

`Engine/Source/AGENTS.md` already describes the same native single-instance
mutex as permitting one client per game name "in the Windows session", and the
server takes the same `CreateMutex` path under its own game name. The harness
comment is therefore the one source that disagrees. DataPacker's unprefixed
`"BrokenEngineDataPacker"` mutex is documented as per Windows session too.

## Design

Replace "machine-wide" in that header comment with wording that states the
mutex is per Windows session, keeping the rest of the sentence (a server
holding it in this session still prevents a harness server from starting
beside it). No code change.

## Unresolved decisions

- Is the server mutex's per-Windows-session scope intended?
  - Option A (recommended): yes; correct the comment as `## Design` states.
    Rationale: it matches `Engine/Source/AGENTS.md`, the code, and the
    DataPacker precedent, and no harness or agent flow launches a server from
    another logon session.
  - Option B: no; the mutex should be PC-global. That needs a `Global\` prefix
    in `Engine/Source/Main.cpp` and a matching `Engine/Source/AGENTS.md`
    update, which lie outside this Plan's scope; surface it for re-planning
    instead of widening this change.

## Critical files

- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`

## In scope

- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`: the
  "machine-wide single-instance mutex" phrase in the header comment, under
  Option A.

## Out of scope

- `Engine/Source/Main.cpp`, the mutex name, and any engine source.
- `Engine/Source/AGENTS.md` (already states the per-session scope).
- The other harness scripts' single-instance mutex messages, which state no
  scope.
- Any change to the claim logic.

## Risk triggers and invariants

- Tier 1: a comment-only change with no behavior or invariant exposure (under
  Option A).

## Notes

- Found while reviewing comments that describe unprefixed named mutexes.
