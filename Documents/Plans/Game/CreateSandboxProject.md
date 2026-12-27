<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:34:45.932Z","dependsOn":["Documents/Plans/ChangeWorkflow/ShareOneDataSetBetweenProjects.md"],"tier":3} -->
# Create the Sandbox project

## Context

The user asked for a real Sandbox project, used equally by people and agents, in
which test scenarios are set up. It is named `Sandbox`, not
`BrokenEngineSandbox`.

User decisions this Plan follows:

- Gameplay code such as the missile code is not duplicated. One project owns it
  and the other uses it. TestGame is the owner, because the ships and weapons
  under test are TestGame's.
- Sandbox uses TestGame's packed data (the data-sharing Plan this one depends
  on).

This Plan ends with an empty Sandbox: both programs run, the client connects,
and no fleet or enemy appears. Scenarios come in later Plans.

Two facts shape the design (code read at commit 97948b875, paths after the
rename):

- Replacing whole TestGame files with Sandbox versions would repeat about 1,000
  lines of `Game`, `ServerSession`, and similar files. It is also fragile: a
  quoted `#include` searches the including file's folder, and the folders of the
  files that included it, before the include path, so a same-named Sandbox
  header would sometimes lose to TestGame's without any error.
- Enemy waves (`SpawnRandomShipGroup` in `Frame.cpp`) start whenever a cell
  holds a fleet-controlled ship, and a later healing scenario needs such a ship.
  Omitting the first fleet is therefore not enough; waves need their own switch.

## Design

### What each program supplies

Sandbox compiles TestGame's source files in place. Where the two programs
differ, the shared code uses names each program supplies in
`ApplicationHooks.h` and its `.cpp` files, the way engine code already calls
`game::` functions by name:

- TestGame's are in `Projects/TestGame/Source/Application/`, Sandbox's in
  `Projects/Sandbox/Source/Application/`. Each project puts only its own
  `Application` folder on the include path, and shared code writes
  `#include "ApplicationHooks.h"`. No file of that name exists in any folder a
  quoted include searches first, so neither program can pick up the other's.
- `ApplicationHooks.h` supplies `kGameName` for client and server, moved out of
  `Game.h`, and two compile-time switches: `kbFirstFleetOnConnect`, read by
  `ServerFleetManager::OnClientConnected`, and `kbEnemyWaves`, read by the wave
  spawn in `Frame.cpp`. TestGame sets both true, Sandbox both false. Sandbox's
  names are `Sandbox` and `Sandbox Server`. Do not use `Broken Engine Sandbox`
  or `Broken Engine Sandbox Server`: those are the renamed project's old
  AppData folders, and Sandbox would load the saves and settings left there.
- `HudScreen.h` stays shared and declares only `Render` and what both programs
  need. TestGame's `HudScreen.cpp` keeps the fleet panels. Sandbox lists its own
  `HudScreen.cpp`, which draws nothing yet.

A later Plan adds a hook when it has a use for it. No Sandbox file repeats a
TestGame function body: where one would, move the common part into a file both
compile.

### Project files

- `Projects/Sandbox/Platforms/VisualStudio2026/`: `Sandbox` and `SandboxServer`
  solutions, projects, and filters, and `DataProject.props` naming `TestGame`.
- Include path: `Sandbox\Source\Application`, `Sandbox\Source`, then TestGame's
  existing list with `TestGame\Source` and TestGame's `Data`, but without
  `TestGame\Source\Application`. Sandbox uses TestGame's `Source/Pch.h` and has
  none of its own.
- Filters: TestGame's files under `TestGame\<path>`, Sandbox's own under
  `Game\<path>`.
- `Projects/Sandbox/Documents/AgentHarness.md` with the machine-readable launch
  configuration, linking to TestGame's references for the commands both have.
- `Projects/Sandbox/Source/AGENTS.md`: purpose, the hook rule, and that
  gameplay changes belong in TestGame.

### Keeping the two project file lists in step

A TestGame source file added to TestGame's projects must also be added to
Sandbox's. Make this a check rather than a habit: `Invoke-VcxprojPairCheck.ps1`
reports a `Projects/TestGame/Source` item that is in TestGame's client or server
project and missing from Sandbox's matching one, except files under
`Source/Application/` and `Ui/Screens/HudScreen.cpp`. The sharing relation and
the exceptions are declared once, in Sandbox's own project folder.

`Resolve-CompileContext.ps1` recommends Sandbox targets for a changed file that
Sandbox's projects list, wherever that file lives.

## Critical files

- `Projects/Sandbox/` (new)
- `Projects/TestGame/Source/Application/` (new)
- `Projects/TestGame/Source/Game.h`
- `Projects/TestGame/Source/Network/Server/ServerFleetManager.cpp`
- `Projects/TestGame/Source/Frame/Frame.cpp`
- `Projects/TestGame/Source/Ui/Screens/HudScreen.h` and `.cpp`
- `Projects/TestGame/Platforms/VisualStudio2026/`
- `.agents/skills/update-vcxproj/scripts/Invoke-VcxprojPairCheck.ps1`
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`

## In scope

- The new project, its documents, and its project files.
- `ApplicationHooks` in both projects with exactly the names listed above, and
  the shared code that reads them.
- The `HudScreen.h` split.
- The membership check and the target recommendation.
- `Projects/AGENTS.md` `## Standard Project Layout`, including that a project
  compiling another's source needs no `Data`, `Pch.h`, or `Frame/Collections` of
  its own; the root `AGENTS.md` directory list, and its acronym list with `SB`
  for `Projects/Sandbox/`.

## Out of scope

- Scenarios, the scenario menu, new packets, and new agent commands.
- Moving TestGame code to a shared folder.
- Any change to TestGame's behavior.
- Running Sandbox and TestGame at the same time: one client and one server per
  Windows session is an engine rule.
- A launcher that starts the client and server together.

## Risk triggers and invariants

Tier 3: a new executable pair in the build tooling, and a switch read by
deterministic frame code.

- The switches are compile-time constants with the same value in a program's
  client and server, so client and server simulation still match.
- TestGame's `Frame::kiVersion`, packets, saves, and replays are unchanged.
- One copy of every gameplay source file.

## Acceptance criteria

1. Sandbox and TestGame clients and servers build in Debug, Profile, and
   Release.
2. Through `/agent-harness`, a Sandbox client connects to a Sandbox server. After
   60 simulated seconds the origin cell holds no ship, projectile, or fleet, and
   the server log has no error.
3. In the same Sandbox run, one fleet-controlled Battleship added with
   `inject_payload` causes no enemy wave.
4. The same check on TestGame still shows a first fleet and enemy waves.
5. A replay determinism check passes on TestGame.
6. The project files list no file under `Projects/Sandbox/` that repeats a
   TestGame function body.
7. Removing one TestGame source file from Sandbox's client project makes the
   pair check fail and name that file; restore it afterwards.
8. The user starts both Sandbox programs from Visual Studio and sees the ocean
   and islands with no fleet panels
   (`.agents/references/visual-verification.md`).
