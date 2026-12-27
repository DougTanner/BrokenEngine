<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:16:55.520Z","dependsOn":[],"tier":3} -->
# Rename BrokenEngineSandbox to TestGame

## Context

`Projects/BrokenEngineSandbox` is a tech demo of AI fleets, not a sandbox. The
user asked to rename the project and its references to `TestGame`, which frees
the name `Sandbox` for a new project of interactive test scenarios.

A code read at commit 97948b875 found 89 tracked files containing
`BrokenEngineSandbox`, plus the forms `Broken Engine Sandbox`, `Sandbox` alone
meaning this project, and the acronym `BES`. Most are text. These are not:

- DataPacker's cache is `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<project>`
  (`DataPacker/Source/FileManager.cpp`, `mCacheDirectory`). A renamed project
  starts with an empty cache, which re-bakes Gaea terrain; the comment above
  that line puts the cost at more than three hours, and a wrapper bootstrap
  would hold the bootstrap mutex throughout.
- `game::kGameName` names the AppData folder, the window, the crash report file,
  and a crash-report issue label.
- `engine::kpcInstanceMutexName` spells the old game name but belongs to every
  game and to ModelViewer. `Get-AgentInstanceMutexName` repeats it.
- `Invoke-IncludeOrderCheck.ps1` resolves `Engine/` and `Common/` includes
  through the first discovered game project. `TestGame` sorts later than
  `BrokenEngineSandbox`, so another project could take that place unnoticed.
- `Resolve-CompileContext.ps1`, `Invoke-CompileBuild.ps1`,
  `Measure-BuildTrace.ps1`, and ModelViewer hard-code the project name.

Chunk identities, saves, replays, settings headers, and the network protocol do
not contain the name, so no format version changes.

## Design

1. Before the first build or DataPacker run, copy
   `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\BrokenEngineSandbox` to
   `DataPackerCache\TestGame` beside it. Copy rather than move: other live
   worktrees still use the old name. If the destination already exists, stop and
   report it.
2. Move the project with `git mv`: the directory, then the two `.sln`, two
   `.vcxproj`, and two `.vcxproj.filters` files, to `TestGame.*` and
   `TestGameServer.*`. Update their contents, including `RootNamespace`.
3. Apply one name per form:

   | Old | New |
   | --- | --- |
   | `BrokenEngineSandbox` | `TestGame` |
   | `BrokenEngineSandboxServer` | `TestGameServer` |
   | `kGameName` client, `Broken Engine Sandbox` | `Broken Engine Test Game` |
   | `kGameName` server, `Broken Engine Sandbox Server` | `Broken Engine Test Game Server` |
   | `Sandbox` alone, meaning this project | `TestGame` |
   | acronym `BES` | `TG` |

   The spaced form follows ModelViewer's `Broken Engine Model Viewer`.
4. Give the shared instance mutex names that belong to no game:
   `Broken Engine Client` and `Broken Engine Server`, in `kpcInstanceMutexName`
   and `Get-AgentInstanceMutexName` together.
5. In `Invoke-IncludeOrderCheck.ps1`, resolve `Engine/` and `Common/` through
   `TestGame`'s client project by name instead of `$gameProjects[0]`, and
   correct the comment above it.
6. Rewrite the first sentences of the game `Source/AGENTS.md` overview only as
   far as the new name requires; the tech-demo description stays true.
7. Rewrap only the paragraphs whose edited lines need it.

### After landing

- The primary checkout has no `Projects/TestGame/.../Output/Data` yet. Run the
  on-demand refresh in
  `.agents/skills/compile/references/runtime-data-mode.md`
  `## Wrapper bootstrap Shared-data refresh`. This change edits
  `.agents/scripts/`, so ask the user first, as that section requires.
- Tell the user that ignored leftovers (`Output`, `Build`, `.vs`, `.user` files)
  remain under the primary's old `Projects/BrokenEngineSandbox`, and that the
  old cache and the old AppData folder remain too. Older worktrees link to the
  old `Output\Data`, so the user deletes these once no such worktree is left.

## Critical files

- `Projects/BrokenEngineSandbox/` (whole directory, moved)
- `Projects/BrokenEngineSandbox/Source/Game.h` — `kGameName`
- `Engine/Source/LaunchOptions.h` — `kpcInstanceMutexName`
- `Projects/ModelViewer/Source/ModelViewerApplication.h` — `kDefaultDataProject`
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` and
  `.filters`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/scripts/Invoke-IncludeOrderCheck.ps1`
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
- `.agents/skills/optimize-build-time/scripts/Measure-BuildTrace.ps1`

## In scope

- The directory and file moves in `## Design` step 2.
- Every tracked reference to the project in any form in the step 3 table,
  across code, scripts, skills, `AGENTS.md` files, `README.md`, `.clang-tidy`
  comments, `Documents/Architecture`, `Documents/Features`,
  `Documents/Investigations/Engine`, `Documents/Plans` prose, and the guides
  directly under `Documents/`.
- `kpcInstanceMutexName` and `Get-AgentInstanceMutexName`.
- The project selection for `Engine/` and `Common/` in
  `Invoke-IncludeOrderCheck.ps1`.
- The machine-local cache copy in step 1.

## Out of scope

- Any gameplay, rendering, data, or tuning change.
- Creating the new `Sandbox` project.
- Moving existing settings, saves, or crash reports out of the old AppData
  folder: the renamed game starts with fresh ones.
- `Documents/Investigations/ChangeWorkflow/`, whose entries record past events
  under the names used then.
- `sandbox` meaning Codex or Windows process isolation, such as the `Sandbox`
  parameter in `AgentScriptCommon.psm1` and `Invoke-Codex.ps1`.
- `DeployServer/main.bicepparam` `instanceName`, which does not use the name.
- References inside private project repositories, which land with their own
  repository.

## Risk triggers and invariants

Tier 3: the change reaches build and bootstrap coordination that can block other
sessions, and spans the engine, a game, ModelViewer, and the agent tooling.

- No DataPacker run in this change bakes Gaea terrain.
- One client and one server per Windows session still holds across every game
  and ModelViewer. The C++ and PowerShell mutex names stay identical.
- Shared engine code names no game project.
- Pack contents are unchanged, because chunk identities are relative to the
  input root.

## Acceptance criteria

1. `git grep -n -e BrokenEngineSandbox -e 'Broken Engine Sandbox'` matches only
   under `Documents/Investigations/ChangeWorkflow/`, and `git grep -nw BES`
   matches no text file.
2. A case-sensitive search for the word `Sandbox` finds only the process
   isolation meaning and the excluded records.
3. Client and server Debug, Profile, and Release and ModelViewer Debug and
   Release build through `/compile`, without `-AllowGaeaExport`, so a cache miss
   on terrain fails the build instead of baking.
4. Through `/agent-harness`, the renamed server and client launch, connect, and
   answer `status`, with app data under the new names.
5. A second client launch is refused while the first runs, and so is ModelViewer.
6. `Invoke-IncludeOrderCheck.ps1 -All` reports the same result as before the
   change, compared with a run on the unedited tree.
7. `Invoke-VcxprojPairCheck.ps1` and `Invoke-StaticChecks.ps1` pass.
