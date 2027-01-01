<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T18:51:05.982Z","dependsOn":[],"tier":2} -->
# List Both Paths of a Moved Engine File in the Compile Context

## Context

`.agents/skills/compile/scripts/Resolve-CompileContext.ps1` lists the changed
paths and passes them to `Get-ContextRecommendedTargets`, which names the
programs a change must build. `.agents/skills/compile/references/worker.md`
step 2 calls that list, `changedPaths`, complete. For a file moved in the engine
repository it is not: it holds only the new path.

Root cause, confirmed in the code: the `$scans` block that fills `$changed` runs
`git diff --name-only <baseline> --`. The entry for a private project's
repository adds `--no-renames` through its `DiffOptions`; the engine entry has
an empty `DiffOptions`. Git detects renames by default (`diff.renames` is true
when unset), and `--name-only` then prints only the destination of a detected
rename. With `--no-renames` it prints both paths (Git 2.54.0,
`Documentation/diff-options.adoc`, `Documentation/config/diff.adoc`, and
`flush_one_pair()` in `diff.c`).

Observed on commit 0016b4a0f, which renamed a whole project folder:
`git diff --name-only 0016b4a0f^ 0016b4a0f --` prints 600 paths, none under the
old folder. With `--no-renames` it prints 1121, 521 of them under the old
folder.

`Get-ContextRecommendedTargets` selects a target when a changed path is listed
in its project file or lies under its source folders. When a file moves out of
those folders and the project file still names the old path, the new path selects
nothing and the old path is never seen. The target is then missing from
`recommendedTargets`, although its build would fail on the missing file. The gap
is older than the private project entry: the engine diff already ran without the
option at commit 89a61194d.

`Get-AgentDataInputChanges` in `.agents/scripts/AgentScriptCommon.psm1` already
passes `--no-renames` for the engine and private repositories alike.

## Design

Recommended: write `--no-renames` directly in the one `git diff` call of the
scan loop. Both repositories then use the same options, so remove the
`DiffOptions` key from both `$scans` entries, and correct the block's comment,
which says that only the private diff lists both paths.

Two expected effects follow from a complete list:

- A move out of `ThirdParty/` now gives the `thirdparty-candidate` row, and so
  the `Local` data mode, as a deletion there already does.
- A moved file counts as two paths toward `$script:MaximumReportedPaths`. A very
  large rename can reach `output.capacity-exceeded` sooner. Keep the limit.

Risk: Tier 2 (`.agents/references/risk-tiers.md`), changed behavior of one tool
script. The script only reads and prints, so no determinism, wire, save, pack,
threading, trust, or build coordination surface changes.

## Critical files

- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`

## In scope

- In `Resolve-CompileContext.ps1`, the block that builds `$scans` and fills
  `$changed`: the `git diff` arguments, the `DiffOptions` key, and the block's
  comment.

## Out of scope

- The target rules in `Get-ContextRecommendedTargets`.
- The choice of baseline for either repository.
- Data mode selection, result fields, result codes, and the path limits.
- `git diff` calls in other scripts.
- `worker.md`, whose description of `changedPaths` becomes true.

## Acceptance criteria

Run the script as `worker.md` documents it, with `-Project TestGame`. For
criterion 1, `git mv` `Engine/Source/Graphics/CameraBase.cpp` to
`Documents/CameraBase.cpp` and leave the project files alone. The file is listed
in `TestGame.vcxproj` and `ModelViewer.vcxproj`. Use `git mv`, because Git pairs
a rename only when the new path is tracked. Move the file back afterwards.

1. `changedPaths` holds both paths, and `recommendedTargets` holds the
   `TestGame` and `ModelViewer` rows. Before the fix, `changedPaths` lacks the
   old path and the move adds neither row.
2. With the file moved back, `changedPaths` and `recommendedTargets` equal what
   the script gave before the move.

## Notes

`Documents/Plans/ChangeWorkflow/LandOnSharedBranches.md` also edits this script,
in `Get-ContextRecommendedTargets` only. Neither Plan needs the other first.
