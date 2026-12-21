<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T20:54:26.495Z","dependsOn":[],"tier":2} -->
# Report untouched ModelViewer membership for shader-tree headers

## Context

`Update-EngineVcxprojItem.ps1` edits only the game client and server projects.
For `Engine/Source/**` and `Common/**` paths whose ModelViewer membership is
decided per file, its per-path result `note` says so with
`$script:ModelViewerNote` ("ModelViewer membership is per-file scoped authority
and was left untouched."). For a `.h` under `Engine/Data/Shaders/` the `note` is
null, so the result gives the agent no reminder that `ModelViewer.vcxproj` may
need a hand edit too.

The root cause is confirmed in the current source, all in
`.agents/skills/update-vcxproj/scripts/Update-EngineVcxprojItem.ps1`:

- Add mode: the `'conditional|mapping.shader-tree-header-conditional'` arm
  (`:516`) sets the item type and sides but never `$note`, which starts null.
  The engine-source and Common arms (`:512`, `:515`) set it.
- `-Remove` mode: the `note` expression (`:492`) covers `^Common/` and
  `^Engine/Source/` and returns null for every other path.

ModelViewer does carry such headers:
`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj:63-66`
lists `ShaderLayoutsBase.h`, `ShaderGlobalLayout.h`, `ShaderMainLayout.h`, and
`ShaderWaterLayout.h`, which its `Source/Pch.h` reaches through
`Shaders/ShaderLayouts.h`. No wrong ModelViewer membership caused by the missing
note has been observed.

## Design

Recommended, because it reuses the existing note text and the form of the
neighbouring branches:

1. In the shader-tree header arm of the add-mode `switch`, set `$note` to
   `$script:ModelViewerNote`, for every `-ShaderHeaderMembership` answer.
2. In the `-Remove` record's `note` expression, return
   `$script:ModelViewerNote` for a `.h` under `Engine/Data/Shaders/` as well as
   for `Engine/Source/`.

Risk trigger: Tier 2, a change to one tool's result text. No build, runtime,
determinism, serialization, or wire exposure.

## Critical files

- `.agents/skills/update-vcxproj/scripts/Update-EngineVcxprojItem.ps1`

## In scope

- The `'conditional|mapping.shader-tree-header-conditional'` arm of the add-mode
  mapping `switch`.
- The `note` expression of the `-Remove` mode record.

## Out of scope

- The script's project edits, `projectFiles` outcomes, parameters, and every
  other mapping arm; it still never edits ModelViewer.
- A note for GLSL stage files, which ModelViewer does not list.
- `Resolve-VcxprojMembership.ps1`, the skill's Markdown, and any project or
  filter file.

## Acceptance criteria

- From the worktree root, `Update-EngineVcxprojItem.ps1
  Engine/Data/Shaders/ShaderLayoutsBase.h -ShaderHeaderMembership Both` returns
  the ModelViewer note for that path.
- `Update-EngineVcxprojItem.ps1 -Remove` on a `.h` path under
  `Engine/Data/Shaders/` that does not exist returns the ModelViewer note, and
  on a nonexistent GLSL stage path there returns a null note.
- Project and filter files are unchanged after these runs.

## Notes

- The two Sandbox projects already list `ShaderLayoutsBase.h` as `ClInclude`,
  so the first run reports `present` for them and writes nothing there.
