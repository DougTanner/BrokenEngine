# Connect the client to the hosted server from the Remote Server button

Revisit When: the user decides to host the dedicated server on Azure; then move
this document and its two siblings back to `Documents/Plans/` with fresh
metadata.

Order: `CreateAzureServerVm.md`, then `ConnectClientToHostedServer.md`, then
`DeployAndRunHostedServer.md`.

## Context

This is the fourth of five Plans that put the dedicated server on the internet.
`Documents/Features/Network/CreateAzureServerVm.md` (the prerequisite)
provisioned an Azure VM with a Standard static public IP and wrote that address
into `## Server address` below.
`Documents/Features/Network/DeployAndRunHostedServer.md` follows. It deploys
the server and proves this Plan's connection end to end.

Today the client cannot reach a server outside its LAN. Main Menu's Remote
Server entry is always drawn disabled, with the comment "displayed disabled
because no connection action is available" (the
`StandardMenuFeature::kRemoteServer` block of `MainMenuScreen::Render` in
`Engine/Source/Ui/Screens/MainMenuScreen.cpp`). The only connection actions are
the discovered loopback or LAN server (the
`StandardMenuAction::kConnectToDiscoveredServer` case of
`GameBase::ApplyStandardMenuAction` in `Engine/Source/GameBase.cpp`, and
`Game::ProcessGameMenuInput` in `Projects/TestGame/Source/Game.cpp`)
and the main-menu Return-key fallback to `127.0.0.1` (also
`Game::ProcessGameMenuInput`). No launch option or UI field takes an address
(`Engine/Source/LaunchOptions.cpp`).

User decisions (this session, binding):

- The client reaches the hosted server by the server's static public IP,
  embedded as a compile-time constant.
- The always-disabled Remote Server button becomes enabled and connects to that
  IP.

Main-session decision the user did not object to (not a user decision): the raw
IP is used instead of an Azure DNS label. The cost is the same, and a raw IP
avoids the blocking, unchecked `enet_address_set_host` name lookup (the
`Client::Client` constructor in `Engine/Source/Network/Client/Client.cpp`).

For a dotted IPv4 literal, ENet's resolver needs no name lookup. When
`gethostbyname` does not return the address, `enet_address_set_host` falls back
to its own dotted-quad parser, `enet_address_set_host_ip` (both in
`ThirdParty/enet/win32.c`).

## Server address

`kRemoteServerAddress` is the IPv4 literal on the line below.
`CreateAzureServerVm.md` writes it, and this Plan becomes claimable only after
that Plan lands. If the line still reads `none`, stop BLOCKED. Once this Plan
lands, the C++ constant is the address's single source of truth.

Recorded address: none

## Design

- `Engine/Source/GameBase.h` `StandardMenuAction`: add `kConnectToRemoteServer`
  after `kConnectToDiscoveredServer`. The engine names the action. The game owns
  the address, because which server to reach is this game's policy
  (`.agents/references/cpp-conventions.md`, code-placement bullet).
- `MainMenuScreen::Render`, in the `StandardMenuFeature::kRemoteServer` block
  (`MainMenuScreen.cpp`):
  - When `!(model.state & StandardMenuState::kClientPresent)`, draw the button
    enabled with its existing label and hover slot. A click calls
    `game::gpGame->ApplyStandardMenuAction(StandardMenuAction::kConnectToRemoteServer)`.
  - While a client is present (a connection attempt or session already exists),
    keep drawing it inside `ImGui::BeginDisabled()`/`EndDisabled()`, as today,
    so a second click cannot restart an attempt in progress.
  - Replace the old comment with one stating that rule.
  - Nothing reads the model after this action later in the same pass, so no
    reread is added.
- `Game.cpp` holds the address, and the engine's
  `GameBase::ApplyStandardMenuAction` (`Engine/Source/GameBase.cpp`) handles the
  action. How the engine gets the game's address is still open.
  - In a `BT_CLIENT` region of `Game.cpp`, add a file-scope
    `static constexpr std::string_view kRemoteServerAddress = "<Recorded address>";`.
  - In `GameBase::ApplyStandardMenuAction`, add the case
    `engine::StandardMenuAction::kConnectToRemoteServer: game::gpClientSession->mpRuntime->Connect(<game's address>, engine::kiDefaultPort); break;`.
    `<game's address>` stands for the value of `kRemoteServerAddress`, written
    however the open question above is settled; `GameBase.cpp` cannot name the
    file-scope constant in `Game.cpp`.
  - `engine::ClientSessionRuntime::Connect`
    (`Engine/Source/Network/Client/ClientSessionRuntime.cpp`), called on
    `game::gpClientSession->mpRuntime`, already clears the modal message and
    stops discovery. The caller passes the port, `engine::kiDefaultPort`. An
    unreachable address ends in the existing "Connection failed" modal (the
    `Client::ClientStateFlags::kDisconnectedEvent` branch of
    `ClientSessionRuntime::PollAndDrain`).
- `Engine/Source/Ui/Screens/AGENTS.md` `## Standard Menu Contract`: replace
  "missing `kRemoteServer` hides its disabled placeholder". The new wording:
  `kRemoteServer` shows a Remote Server entry, enabled only while no client is
  present, that routes `kConnectToRemoteServer`; missing it hides the entry.

Risk tier: Tier 2. This is client-only menu behavior through the engine-owned
standard-menu contract, with its single game implementer. The connection uses
the existing `ClientSessionRuntime::Connect` path, so no wire format, protocol,
handshake, save, determinism, threading, or trust rule changes.

Public server condition: the Remote Server button stays off until game traffic
is encrypted, because until then the open gaps in
`Documents/Architecture/Network.md` `## Login` would be reachable from the
internet.

## Critical files

- `Engine/Source/GameBase.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/Ui/Screens/MainMenuScreen.cpp`
- `Engine/Source/Ui/Screens/AGENTS.md`
- `Projects/TestGame/Source/Game.cpp`

## In scope

- `StandardMenuAction::kConnectToRemoteServer`.
- The Remote Server block of `MainMenuScreen::Render` and its comment.
- `kRemoteServerAddress` and the new `GameBase::ApplyStandardMenuAction` case.
- The `kRemoteServer` sentence in `Engine/Source/Ui/Screens/AGENTS.md`, and any
  further AGENTS.md wording `/update-claude-docs` finds stale.

## Out of scope

- The Local Server entry, discovery, auto-connect, and the Return-key loopback
  fallback (`Game::ProcessGameMenuInput` in `Game.cpp`).
- An address input field, a launch option, a settings file, or a DNS name. IPv6.
- Checking the `enet_address_set_host` result (gap G13), and any `Client`,
  `ClientSessionRuntime`, or ENet change.
- `StandardMenuFeature` values, the button label and localization (the
  `kStringRemoteServer` entry in `Engine/Source/Ui/LocalizationBase.cpp`), and
  button width measurement.
- Server deployment and the end-to-end internet connection test, which
  `DeployAndRunHostedServer.md` owns.

## Acceptance criteria

- The `kRemoteServerAddress` literal in the diff equals the `Recorded address:`
  line above.
- `/compile` builds the `TestGame` client in Debug and Release x64
  and the server in Debug, with Shared data and no new warnings. Static checks
  pass.
- With `/agent-harness`, a Debug client and a local Debug server run on the main
  menu:
  - `describe_ui` lists `REMOTE SERVER` as an enabled item while no client
    exists.
  - The Local Server entry still connects to the local server as before.
  - After returning to the main menu, clicking `REMOTE SERVER` disables the
    entry while the attempt runs. The VM is only provisioned at this point, with
    no server deployed (running or deallocated by its daily schedule)
    (`DeployAndRunHostedServer.md` deploys it), so nothing answers the address,
    and the attempt ends in the `Connection failed` modal.
