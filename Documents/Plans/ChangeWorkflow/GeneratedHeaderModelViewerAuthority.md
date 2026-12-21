<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T19:56:00.422Z","dependsOn":[],"tier":2} -->
# Give generated headers a ModelViewer membership authority

## Context

`/update-vcxproj` never sends its worker to the ModelViewer membership rule for
a DataPacker-generated `$(GameDataDirectory)\*.h` header, so the worker can list
one in `ModelViewer.vcxproj` that no ModelViewer source needs.

The root cause is confirmed in the current source:

- `Projects/ModelViewer/AGENTS.md:337-341` (`## Build and data ownership`) makes
  a file a ModelViewer member exactly when a source the project compiles needs
  it, and covers generated headers in the same paragraph.
- `.agents/skills/update-vcxproj/references/worker.md:31`, the generated-header
  row of the Step 1 `Conditional path` table, names only
  `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/AGENTS.md`. That
  document covers the game client and server projects and has no ModelViewer
  membership rule for generated headers. The `Engine/Source/**` and `Common/**`
  rows (`:34-35`) do name the ModelViewer section.
- The worker takes the question it must settle from the record's
  `mappingDetail` (`worker.md:22-27`). For a generated header,
  `.agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1:193-204`
  returns no projects and a detail that mentions only game targets, while the
  engine and Common records (`:334`, `:372`) say ModelViewer membership is
  decided per file.

At commit `d56924544`, `ModelViewer.vcxproj` listed generated headers no
compiled source includes, among them `HitShape.h`, which commit `d8927f962`
added after the ModelViewer rule existed. Whether this gap caused that item is
not proven; it shows only the kind of error the gap allows.

## Design

Recommended, because it follows the form the neighbouring rows already use:

1. In the generated-header row of the `worker.md` table, name both authorities
   per project, as the `Common/**` row does: the existing Sandbox document for
   the game projects, and `Projects/ModelViewer/AGENTS.md`
   `## Build and data ownership` for ModelViewer. Rewrite the cell; do not
   restate the rule there.
2. In the resolver's generated-header record, reword `detail` so it also says
   ModelViewer membership is per-file scoped authority. Keep the statement about
   the server and `Shader.h`, and leave every other field as it is.

Risk trigger: Tier 2, an instruction edit that changes agent behavior, with a
matching change to one tool's result text. `mappingDetail` is read by the
worker; `Update-EngineVcxprojItem.ps1` branches on the mapping code, which does
not change. No build, runtime, determinism, serialization, or wire exposure.

## Critical files

- `.agents/skills/update-vcxproj/references/worker.md`
- `.agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1`

## In scope

- The authority cell of the `generated $(GameDataDirectory)\*.h` row in the
  `worker.md` Step 1 table.
- The `detail` string of the `mapping.generated-data-header-conditional` record
  in `Resolve-VcxprojMembership.ps1`.

## Out of scope

- Every other table row, resolver record, and resolver field, including
  `projects`, `itemType`, `filter`, and the mapping code.
- Any `AGENTS.md`, project file, or filter file.
- A new check that compares ModelViewer's listed headers with its includes.

## Acceptance criteria

- The generated-header table row names the Sandbox document for the game
  projects and `Projects/ModelViewer/AGENTS.md` `## Build and data ownership`
  for ModelViewer.
- Run on an existing generated header under an `Output/Data/` directory,
  `Resolve-VcxprojMembership.ps1` returns `conditional` with code
  `mapping.generated-data-header-conditional`, unchanged `projects`, `itemType`,
  and `filter`, and a `mappingDetail` that names the ModelViewer question.

## Notes

- The resolver reads the file, so the second criterion needs a generated header
  on disk. A linked worktree that has not generated data has none.
