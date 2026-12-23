<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:32:08.843Z","dependsOn":[],"tier":2} -->
# Publish the just-rendered frame's windows in describe_ui

## Context

`Engine/Source/Agent/AGENTS.md` `## Architecture` says `AgentUiRegistry`
publishes after `ImGui::Render()` and that `describe_ui` reads only the
completed buffer. Its window list instead describes the frame before the
completed one.

Root cause, confirmed in the current source:

- `ImGuiManager.cpp:450-456` calls `ImGui::Render()` and then
  `AgentUiRegistry::Swap`, before the next `ImGui::NewFrame()`.
- `AgentUiRegistry::Swap` (`Engine/Source/Agent/AgentUiRegistry.cpp:185`) skips
  windows whose `WasActive` is false.
- In the pinned Dear ImGui, `NewFrame` copies `Active` into `WasActive` and
  clears `Active` (`ThirdParty/imgui/imgui.cpp:5884-5885`), and `Begin` sets
  `Active` (`:7803`). At `Swap`, `WasActive` therefore means submitted in the
  previous frame, and `Active` means submitted in the frame just rendered.
- The item table has no such lag: `HookItemAdd` fills it while the frame's items
  are submitted.

On the frame a window opens, the published buffer holds its items but not the
window; on the frame it closes, the buffer still lists the window but none of
its items. `describe_ui` (`BuildDescribeUi`,
`Engine/Source/Agent/AgentCommandsClientGeneric.cpp:655`) returns both tables
from that buffer. One reachable case is a lost connection:
`ClientSessionRuntime.cpp` sets `UiState::kModal` with no harness command
involved, so a `describe_ui` drained right after `ModalDialog` first renders
reports its `OK` item without the window. The settle frames after a `click`
usually hide the mismatch.

This was found by reading the source; no live run recorded it.

## Design

Recommended: in `AgentUiRegistry::Swap`, test `pWindow->Active` instead of
`pWindow->WasActive`. It is the flag for the frame the item table describes, and
`EndFrame` already clears it on an unused fallback `Debug##Default` window
(`ThirdParty/imgui/imgui.cpp:6216-6219`), so that window stays out of the list.

Risk trigger: Tier 2, a change to one client command's reported result. The
registry is client-only automation state: no determinism, CRC, serialization,
wire, or threading exposure, and no new allocation.

## Critical files

- `Engine/Source/Agent/AgentUiRegistry.cpp`

## In scope

- The window filter in `AgentUiRegistry::Swap`.

## Out of scope

- The item table, label resolution, the window capacity, the `focused` field,
  and the buffer swap itself.
- The `describe_ui` schema, `AgentInput` settle timing, and `ThirdParty/imgui`.

## Acceptance criteria

- `Swap` selects windows by the flag that marks submission in the frame just
  rendered; the diff settles this.
- In a live client, `describe_ui` lists an open menu window together with its
  items, lists neither after the window closes, and does not list
  `Debug##Default` when nothing draws into it. The supplied evidence records no
  setup; any menu that `click` opens and closes is enough, because this
  checks for regressions rather than reproducing the one-frame mismatch.
