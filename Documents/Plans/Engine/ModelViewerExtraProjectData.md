<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T13:02:25.155Z","dependsOn":[],"tier":3} -->
# ModelViewer Extra Project Data Root

## Context

A private game project cloned under `Projects/<Project>/` can hold its own
`Data/` tree (models with their textures and `.model.json` sidecars) before it
has any `Platforms/` project. Such a project's models cannot be inspected in
ModelViewer today without copying them into the public Sandbox data tree, which
would put private content into the public repository's working tree:

- ModelViewer packs and reads only BrokenEngineSandbox data: its Local data
  directory is Sandbox's
  (`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj:30`), and
  its DataPacker custom build step passes exactly `Engine/Data`,
  `Projects/BrokenEngineSandbox/Data`, and that directory (`:47`).
- `/compile` refuses any other data owner for ModelViewer:
  `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1:226-227` stops with
  `parameter.project-invalid`, and
  `.agents/skills/compile/scripts/Resolve-CompileContext.ps1:298-300` stops with
  `project.invalid-data-owner`.
- DataPacker does not discover the project: zero-argument discovery
  (`DataPacker/Source/Main.cpp:910-924`, `DiscoverGameProjects`) admits only a
  `Projects/<Name>` holding both `<Name>.vcxproj` and `<Name>Server.vcxproj`
  under `Platforms/VisualStudio2026/`, and the explicit form takes exactly one
  project data root (`DataPacker/Source/FileManager.h:35`,
  `std::filesystem::path mpInputDirectories[2]`;
  `DataPacker/Source/FileManager.cpp:328-334`).
- ModelViewer resolves a selected model's source metadata only under the
  checkout's `Engine/Data` and `Projects/BrokenEngineSandbox/Data`
  (`Projects/ModelViewer/Source/ModelViewerMetadata.cpp:199`), so a model from
  any other root shows "Expected one source" and loads no alignment.

Originating gap: a private project's asset-pipeline Plan requires its cleaned
models to pack cleanly and render in ModelViewer for user visual inspection, and
that criterion cannot be met without this capability. This Plan is the engine
prerequisite; the private Plans that need it depend on it.

## Design

Recommended design (author's recommendation; the claiming session's plan review
and `/plan-alternatives` may revise it): keep BrokenEngineSandbox as
ModelViewer's data owner and add one optional extra input data root, named by
project, that DataPacker merges into the same Sandbox output on a ModelViewer
build only. Rationale: ModelViewer still needs Sandbox's shaders, shader
layouts, islands, and textures for its world background, so replacing the data
owner would not work for a project without them; merging one extra root reuses
every existing per-root export loop and the existing output, linking, and
copy-on-write path, with no new output directory or worktree-linking rule.

1. DataPacker explicit form accepts exactly three or four paths:
   `<engine-data> <project-data> <output>` as today, or
   `<engine-data> <project-data> <extra-data> <output>`. Any other count fails
   with a usage message before `FileManager` construction (CLI trust boundary,
   as the `--materialize-data` arity check at
   `DataPacker/Source/Main.cpp:963-971` does).
   `FileManager::mpInputDirectories` holds two or three canonical roots
   in that order (engine, project, extra). The extra root takes part wherever
   existing code iterates every input root (scene, texture, shader, IBL,
   island, migration, and dependency-identity loops); sites that address a
   specific root by index keep their current meaning: ThirdParty and repository
   root from root 0 (`FileManager.cpp:337`, `:417`), project name and cache
   directory from root 1 (`FileManager.cpp:340`), `ShaderGlobalLayout.h` from
   root 0 (`Main.cpp:440`), and the two shader `-I` include roots
   (`ExportJobs/ExportShader.cpp:152-153`). `ExportJob`'s relative-directory
   computation (`ExportJobs/ExportJob.cpp:84-90`) strips whichever root
   prefixes the input path instead of assuming root 1 when root 0 does not
   match. The duplicate-asset diagnostic (`Main.cpp:426`) names every input
   root. Cross-root relative-path collisions keep failing through that existing
   duplicate check. `--materialize-data` and zero-argument discovery are
   unchanged.
2. ModelViewer project: a new MSBuild property `ExtraDataProject` (a project
   name, empty by default). When non-empty, `ValidateDataBuildProperties`
   requires `DataBuildMode` `Local`, `RunDataPacker` `true`, and an existing
   `$(DataRepositoryRoot)\Projects\$(ExtraDataProject)\Data` directory, and
   the custom build step passes that directory as DataPacker's extra-data
   argument. `PrepareModelViewerData` also writes into `ModelViewerDataRoot.h`
   a second constant holding the checkout-relative extra root
   (`Projects/<ExtraDataProject>/Data`, or an empty string when none).
3. ModelViewer source metadata (`ModelViewerMetadata.cpp` `LoadModelMetadata`):
   the candidate roots are `Engine/Data`, `Projects/BrokenEngineSandbox/Data`,
   and, when the generated constant is non-empty, the checkout path joined with
   it; the exactly-one-source rule and Save behavior are otherwise unchanged.
4. `/compile`: `Invoke-CompileBuild.ps1` gains a ModelViewer-only
   `-ExtraDataProject <Name>` parameter. It rejects the parameter on any other
   target, rejects `BrokenEngineSandbox` and `ModelViewer`, and requires
   `Projects/<Name>/Data` to exist. A supplied extra project forces Local
   generation with a new `dataBuildModeReason` value `extra-data` (the extra
   root is not a public data input, so the stamp comparison cannot see it).
   `Write-AgentModelViewerResolvedData` (`.agents/scripts/AgentScriptCommon.psm1`)
   always writes `ExtraDataProject` into `ResolvedData.props`, empty when not
   supplied, so a later build without the parameter drops the extra root and
   its next Local export republishes Sandbox output without the extra assets
   (the manifest path-CRC dirty rule in `DataPacker/Source/AGENTS.md`
   `## Design Patterns`). `-Project` keeps its current meaning and rejection.

Exposure: no runtime, simulation, determinism/CRC, wire, save, or replay
change. Pack format, chunk layout, and every export job version stay unchanged;
cache entries stay content-keyed per project (Sandbox), so extra-root jobs get
their own entries. Serialized dependency root indices (`ExportScene.cpp:295`,
`BlenderExport.cpp:219`, `ExportShader.cpp:417`) already bound-check against
the root count, so a record naming root 2 read by a two-root run is treated as
dirty, not trusted. The extra assets land only in the ignored Sandbox
`Output/Data` of the building checkout; in a linked worktree DataPacker's
existing copy-on-write materializes that output before writing, so the primary
checkout's data is untouched. Build coordination: `/compile` parameter and mode
rule change. Threading, allocation, and shaders: none.

## Critical files

- `DataPacker/Source/Main.cpp`
- `DataPacker/Source/FileManager.h`
- `DataPacker/Source/FileManager.cpp`
- `DataPacker/Source/ExportJobs/ExportJob.cpp`
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`
- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`

## In scope

- `DataPacker/Source/Main.cpp`: `RunCommand` arity check for the three- and
  four-path explicit forms; the duplicate-asset diagnostic at `:426`.
- `DataPacker/Source/FileManager.h` / `.cpp`: `mpInputDirectories` declaration
  and the `FileManager` constructor's argument parsing, canonicalization, and
  input-directory logging.
- `DataPacker/Source/ExportJobs/ExportJob.cpp`: `ExportJob::ExportJob`
  relative-directory computation.
- Any other DataPacker site that compiles only against the fixed two-element
  array and must change type-wise to iterate the two-or-three-root container,
  without changing its per-root behavior.
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`:
  `ExtraDataProject` property, `ValidateDataBuildProperties`, the custom build
  step command, and `PrepareModelViewerData`'s generated header.
- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`: `LoadModelMetadata`
  candidate roots.
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`: the
  `-ExtraDataProject` parameter, its validation, the forced Local mode with
  reason `extra-data`, the `/p:ExtraDataProject` property, and its summary line.
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`: whatever the
  forced Local mode and its reason need in context resolution.
- `.agents/scripts/AgentScriptCommon.psm1`:
  `Write-AgentModelViewerResolvedData`.
- Documentation of the changed contracts: `DataPacker/Source/AGENTS.md` (CLI
  forms), `Projects/ModelViewer/AGENTS.md` (`## Source metadata authoring`
  source roots; `## Build and data ownership`),
  `.agents/skills/compile/SKILL.md`,
  `.agents/skills/compile/references/worker.md`, and
  `.agents/skills/compile/references/runtime-data-mode.md`
  (`## Mode selection` reason list; `## Build invocation and derived
  properties`).

## Out of scope

- Making any project without `Platforms/` a discovered game project, or
  changing zero-argument discovery, `Get-AgentGameProjects`, or
  `--materialize-data`.
- A separate ModelViewer output directory, a second runtime data directory, or
  any change to `FileManager`'s linked-worktree canonical-output rule.
- Client or Server builds with an extra root; `-Project` semantics.
- Pack, manifest, chunk, or export-job version changes; engine runtime code.
- Adding any private project's assets, names, or Plans to this repository.

## Risk tier

Tier 3 — trigger: the change spans independently owned subsystems (DataPacker
CLI and `FileManager`, the ModelViewer project and source, and the `/compile`
build scripts) and changes `/compile` data-mode coordination.

## Acceptance criteria

1. With no extra project, DataPacker, ModelViewer, and Sandbox Client/Server
   builds behave as before: a ModelViewer Debug build through `/compile` with no
   `-ExtraDataProject` succeeds and its envelope shows the existing mode reason;
   a warm DataPacker run in the three-path form logs no `Exported:` line.
2. DataPacker rejects an explicit form of any count other than three or four
   paths with a usage message and a non-zero exit, before any export.
3. A ModelViewer Debug build with `-ExtraDataProject <Scratch>` resolves Local
   with reason `extra-data`, packs the scratch project's model into the Sandbox
   output, and ModelViewer launched through `/agent-harness` with
   `--scene-path` set to that model's packed path starts (an unknown identity
   fails startup per `Projects/ModelViewer/AGENTS.md`) and reports source
   metadata loaded from the scratch root rather than an "Expected one source"
   error.
4. `-ExtraDataProject` on a non-ModelViewer target, naming
   `BrokenEngineSandbox` or `ModelViewer`, or naming a project with no `Data/`
   directory fails with a parameter error before any build.
5. A following ModelViewer build without the parameter republishes the Sandbox
   output without the scratch model: launching with the same `--scene-path`
   fails startup.
6. No private project content and no scratch file is tracked or left in the
   worktree afterwards.

## Verification

Scratch setup for criteria 3-5, in the session worktree: create the untracked
directory `Projects/ExtraDataCheck/Data/Models/ExtraDataCheck/` and copy one
existing Sandbox scene directory into it (for example the contents of
`Projects/BrokenEngineSandbox/Data/Models/FlightHelmet/`), so its relative path
is unique across roots. Run
`/compile -Target ModelViewer -Configuration Debug -ExtraDataProject ExtraDataCheck`,
then launch through `/agent-harness` with `--scene-path` naming the copied
scene's packed path and query the viewer's metadata status. Then build without
the parameter and repeat the launch to confirm startup refusal. Delete
`Projects/ExtraDataCheck` by that exact path and confirm `git status` shows
none of it. Criteria 2 and 4 are settled by the command's exit and message;
criterion 1 by the `/compile` envelope and DataPacker log. No visual sign-off is
needed: identity, startup, and metadata status are non-visual.

## Notes

- Alternatives considered: (a) let `-Project` select another data owner for
  ModelViewer — rejected because ModelViewer needs Sandbox shaders, shader
  layouts, and islands that a models-only project lacks; (b) pack into a
  separate ModelViewer-owned output directory — avoids touching Sandbox's local
  output but needs a new canonical-output rule and worktree linking for a
  directory the primary checkout never exports, a full local export in each
  worktree; (c) stage the extra models into Sandbox `Data/` by link or copy
  before packing — places private files inside the public data tree and its
  data-input stamp comparison.
- The extra root's assets sit in the building checkout's ignored Sandbox
  `Output/Data` until the next build without the parameter; a Sandbox
  Client/Server Local build in the same worktree republishes without them.
