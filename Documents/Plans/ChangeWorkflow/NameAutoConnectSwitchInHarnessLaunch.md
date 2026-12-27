<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T19:07:33.703Z","dependsOn":[],"tier":2} -->
# Tell harness runs that each game chooses auto-connect

## Context

`.agents/skills/agent-harness/references/launch.md` is the launch recipe every
game project shares. Its `## Launch` section says that the Debug and Profile
clients auto-connect, that clicking `LOCAL SERVER` there fails, and that only a
Release client stays on the main menu. An earlier paragraph of the section also
refers to "Debug/Profile UI auto-connect".

The build configuration does not decide this. Each game project sets
`kbAutoConnect` per configuration in its own `Source/Pch.h`, and
`ClientSessionRuntime::GetStandardMenuState`
(`Engine/Source/Network/Client/ClientSessionRuntime.cpp:1051`) passes it to the
main menu. The recipe describes the values in
`Projects/TestGame/Source/Pch.h`. For a game that sets `kbAutoConnect` false in
Debug, a run that follows the recipe waits on the main menu for a connection
that never starts.

## Design

Reword the two places so the behavior follows the selected project's
`kbAutoConnect` for the launched configuration, in
`Projects/<Project>/Source/Pch.h`: when true, the client enters gameplay by
itself; when false, it stays on the main menu and needs
`click "LOCAL SERVER"`. Keep the rest of the paragraph's guidance. Naming the
switch is recommended over listing each project's value, because the code owns
that value.

## Critical files

- `.agents/skills/agent-harness/references/launch.md`

## In scope

- In `## Launch`, the sentence that introduces the `window_state` restore call,
  and the paragraph that starts "Keep the client visible for the scenario."

## Out of scope

- Any project's `kbAutoConnect` value, and `MainMenuScreen` auto-connect.
- The launch scripts and the harness hub documents.

## Risk triggers and invariants

Tier 2: it changes what an agent does from a file covered by root `AGENTS.md`
"Instruction changes". No code changes. The new text replaces the old text
rather than adding a second rule beside it.

## Acceptance criteria

1. `launch.md` no longer ties auto-connect to a build configuration, and names
   `kbAutoConnect` and the file that sets it.
2. It still says that `LOCAL SERVER` can be clicked only after discovery
   replaces the disabled `SCANNING...` button.
