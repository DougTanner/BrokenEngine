<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:34:43.038Z","dependsOn":["Documents/Plans/Game/RenameBrokenEngineSandboxToTestGame.md"],"tier":3} -->
# Share one data set between projects

## Context

The user decided that Sandbox, TestGame, and ModelViewer use one copy of the
packed data, through a formal mechanism rather than a special case.

ModelViewer already builds against the game project's data, but by name:
`ModelViewer.vcxproj` spells the data path, the shader include path, and the
DataPacker input; `Resolve-CompileContext.ps1` and `Invoke-CompileBuild.ps1`
each test for the owner's name; and `kDefaultDataProject` in
`ModelViewerApplication.h` repeats it.

A game project cannot share data at all today (code read at commit 97948b875):

- Both project discoveries, `Get-AgentGameProjects` and DataPacker's
  `DiscoverGameProjects`, treat every client and server pair as an owner of a
  `Data` directory to pack.
- `/compile` and `Engine.props` derive the data directory from the project being
  built.
- `Get-AgentHarnessLaunchConfiguration` derives the game to launch from the data
  path, so launching a game on another project's data would launch the other
  game.

A second copy would duplicate about 1.2 GB of tracked assets and about 1.9 GB of
packs, and its tuning values could drift from the real game's.

## Design

1. One declaration: a project that uses another project's data has
   `Projects/<Name>/Platforms/VisualStudio2026/DataProject.props`, whose one
   property `DataProject` names the owner. A project without the file owns its
   data. The owner must own its data itself; a chain is an error.
2. `Engine.props` imports the file from `$(ProjectDir)` when it exists and
   otherwise sets `DataProject` to the project's own directory name. The default
   `GameDataDirectory`, the DataPacker input in the custom build step, and a new
   property for the owner's `Data` include path all derive from it.
3. `Get-AgentDataProject $Root $Name` in `AgentScriptCommon.psm1` reads the same
   file and returns the owner. It fails when the named owner does not exist.
4. Shared-data stamps, publish identities, and refreshes belong to the owner.
   Executables, the `SharedDataRecord.<Target>.<Configuration>.txt` files, and
   the harness hub belong to the project being built or launched.
5. The bootstrap refresh and DataPacker's zero-argument run skip a project that
   has the file. DataPacker only tests that the file exists; it parses no XML.
6. The harness claim and launch pass the project explicitly to
   `Get-AgentHarnessLaunchConfiguration`, which checks that the data directory
   is that project's owner's directory instead of deriving the project from it.
7. ModelViewer gets a `DataProject.props` naming `TestGame`. Its project file,
   the two `/compile` scripts, and `kDefaultDataProject` then use the
   declaration, with the name written into the generated
   `Build/ModelViewerDataRoot.h` beside the path. Remove the replaced literals
   and the checks that `-Project` equals one fixed name; `-Target ModelViewer`
   resolves its owner from the declaration.
8. A data input change under the owner's `Data` directory selects Local data
   mode for every project that uses it.

## Critical files

- `Engine/Platforms/VisualStudio2026/Engine.props`
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` and the
  new `DataProject.props` beside it
- `Projects/ModelViewer/Source/ModelViewerApplication.h`
- `.agents/scripts/AgentScriptCommon.psm1` — `Get-AgentHarnessLaunchConfiguration`,
  `Resolve-AgentSharedDataStatus`, `Invoke-AgentLinkedWorktreeSharedDataCheck`
- `.agents/scripts/Bootstrap-AgentTools.ps1` — the Shared-data refresh loop
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
- `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1`
- `DataPacker/Source/Main.cpp` — `DiscoverGameProjects` and its zero-argument
  caller

## In scope

- The declaration file, its two readers, and DataPacker's existence test.
- Deriving the owner at the sites named above.
- Converting ModelViewer to the declaration.
- `Projects/AGENTS.md` `## Standard Project Layout`, `Projects/ModelViewer/AGENTS.md`
  `## Build and data ownership`,
  `.agents/skills/compile/references/runtime-data-mode.md`, and the harness and
  compile skill text that states how a project's data is found.

## Out of scope

- Creating the `Sandbox` project.
- Layering one project's data over another's, or a project adding files to
  shared data: a project either owns its data or uses one owner's whole.
- ModelViewer's runtime `Project` drop-down, which lists projects by the packs
  they have and so lists each owner once.
- Any change to pack contents, formats, or chunk identities.

## Risk triggers and invariants

Tier 3: build and bootstrap coordination that can block other sessions.

- `Get-AgentGameProjects` and `DiscoverGameProjects` still find the same game
  projects in the same order; only the packing loops skip sharers.
- TestGame and any project without the file behave exactly as before.
- A build never compiles against one data directory and runs with another: the
  Shared-data record comparison still covers the directory actually used.

## Acceptance criteria

1. `git grep -n TestGame` in `Projects/ModelViewer/Platforms`,
   `Projects/ModelViewer/Source`, `.agents/skills/compile/scripts`, and
   `Engine/Platforms` matches only `DataProject.props`, prose examples, and
   project items that list files under `Projects/TestGame/`.
2. TestGame client and server and ModelViewer build in Shared mode and in Local
   mode through `/compile`.
3. The same ModelViewer source builds in Visual Studio from the primary checkout
   settings, checked by evaluating the project's data properties with MSBuild.
4. The harness claims and launches TestGame, and refuses a data directory that
   is not TestGame's owner's.
5. With a temporary client and server project pair whose `DataProject.props`
   names TestGame, context resolution returns TestGame's data directory, and
   neither DataPacker's zero-argument run nor the refresh selection lists the
   pair. Remove the pair before review.
