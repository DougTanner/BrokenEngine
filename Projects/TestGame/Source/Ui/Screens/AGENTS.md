# Game UI Screens

The HUD, what the game adds to the engine map screen, and the game extension of
engine TweaksScreen. The standard player-facing menus and the map screen are
engine-owned (`../../../../../Engine/Source/Ui/Screens/AGENTS.md`), which also
owns the shared authoring rules every screen follows —
`game::kfUiReferenceHeight` scaling, workbuffer-backed localized text,
opaque-rect registration, label-as-automation-API, font balance, panel fill,
hover animation, and buttons a click never moves. Visual placement and hierarchy
follow `../../../../../Documents/UserInterfaceDesign.txt`; this document owns
the runtime contracts of the screens that remain here.

## Shared Contracts

- Screen headers and bodies (including `HudScreen.h`) are whole-file
  `BT_CLIENT`-guarded and client-project-only.
- Screens gate themselves from authoritative game/UI state
  (`../../../../../Engine/Source/Ui/Screens/AGENTS.md`
  `## Standard Menu Contract`). `HudScreen` skips rendering while Observer mode
  is active (`CameraBase::ObserverState::kObserving`) and gates its right-panel
  content on `ClientOwnedEntityIdentifier()` rather than
  `HasFocusedClientEntity()` (subscription policy lives in `../../AGENTS.md`).
- Networked controls remain disabled through `NetworkUiControl` until
  authoritative state resolves the request. The fleet Fighter/Omni [x] controls
  share one pending mark, the spawn-into-fleet buttons another, and the right
  panel's Fighter or Omni squadron settings a third; each clears at the next
  fleet sync the client applies (`FleetSelection::miAppliedFleetSyncCount`) and
  resets with fleet selection.
- With a focused Fighter or Omni member of the focused fleet, the right panel
  draws its squadron's settings (`../../Network/Server/AGENTS.md`
  `## State Ownership`): for a Fighter `Patrol` and `Seek and Destroy` buttons
  and a `Same Target` checkbox, for an Omni `Escort` and `Patrol Cell` buttons
  and a `Patrol Together` checkbox, the current button disabled. Each change
  sends one request naming the focused member.
- While the server plays a replay, the HUD disables every control that sends a
  simulation-affecting request; fleet and member focus change only subscriptions
  and stay enabled. The server refuses those requests during playback
  regardless, so this gating keeps players from sending requests that do
  nothing.
- The left panel draws one box per squadron (`../../Network/Server/AGENTS.md`
  `## State Ownership`). It filters the unchanged `Fleet::members` per box,
  never sorting or copying it, so a box's rows stay in add order. A box has no
  child window or scroll flag, because the mouse-wheel gate assumes none
  (`../../../../../Engine/Source/Input/AGENTS.md`).
- The HUD is the only game UI that changes network subscription state: its fleet
  and owned-entity focus controls tell the client session which cells it wants,
  tagged with an explicit reason. A rebuilt focus button that drops that call
  leaves the client drawing a cell it never subscribed to.
- The fleet's nav-delay slider, behaviour selector, and hold button, with the
  map hold pick, share one pending mark until the server answers. The slider,
  the selector, and the pick each send the one fleet navigation request carrying
  the fleet's current values with only their own field changed, and only on a
  change, so the answering sync clears the mark. The slider spans the range the
  server admits, read from the bounds `IsNavigationDelayInRange` tests
  (`../../Frame/Collections/Ships/ShipTypes.h`). It sends on a release that
  changes the value, not once per frame; a release whose typed value falls
  outside that range reverts to the fleet's current delay instead of sending,
  because the server treats such a delay as corrupt data.
- Unless the map shows, the fleet panel opens on auto-unhide, which fires once
  the want-state has lasted `kForceOpenGracePeriod`; while
  `FleetSelection::mbRevealFleetPanel` holds (the agent `reveal_ui` request,
  `../../../Documents/AgentHarness/commands-client.md`); and, while there is a
  focused owned entity, on mouse proximity.
- The three HUD-specific layout fractions and the HUD's own composition stay
  game-local, named.
- The game adds to the engine map
  (`../../../../../Engine/Source/Ui/Screens/AGENTS.md` `## Map Screen`) through
  `Game::RenderMap` and `Game::ToggleMap`. The game Tweaks Map sliders set the
  engine's map values, which stay at their defaults outside `kbDebugInput`
  builds.
- `Game::RenderMap` draws a dot at each live fleet flagship from the server's
  latest marker list, the player's own fleets and other players' in different
  colors (`kMapOwnFleetMarkerColor`, `kMapOtherFleetMarkerColor`). The client
  session requests that list while the map is open
  (`../../Network/Client/AGENTS.md`).
- The hold button opens the map in hold pick mode for its fleet. A left click on
  a hovered cell, while no menu, Tweaks, or chat editor
  (`ChatLog::IsAnyEditorOpen`) is open and ImGui is not capturing the mouse
  (`WantCaptureMouse`), closes the map and sends that cell as the hold; the
  origin cannot be hovered during a pick (`../../Network/Server/AGENTS.md`
  `## Deterministic Tick Contracts`). Closing the map by any path cancels the
  pick.
- Game Tweaks content is a developer tool, not a player-facing screen: the
  engine Tweaks screen compiles its body in only under the `kbDebugInput`
  switch, and the engine `ImGuiManager` owns its runtime draw gate
  (`../../../../../Engine/Source/Graphics/Managers/AGENTS.md`
  `### ImGuiManager`).

## Ownership

- Screen construction, invocation, and submission are engine-owned
  (`../../../../../Engine/Source/Ui/Screens/AGENTS.md`); this directory owns
  game-state gating and interaction semantics for the HUD.
- Engine TweaksScreen owns the section registry, persistence, tables, and the
  slider widget. Game Tweaks files register their own whole sections through it
  and draw their content inside engine sections from the game functions those
  sections call by name.
- Making the agent UI snapshot visible to readers belongs to
  `../../../../../Engine/Source/Agent/AGENTS.md`; visual inspection and input
  command semantics are outside this directory.
