<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T18:26:27.673Z","dependsOn":[],"tier":1} -->
# Correct the materialization link-replacement wording in the Local generation reference

## Context

`.agents/skills/compile/references/runtime-data-mode.md` `## Local generation`
says that in a validated linked worktree, dirty output uses copy-on-write
materialization, "staging primary files and atomically replacing only the
affected recognized link".

The replacement is not atomic. `PublishMaterializedOutput` in
`DataPacker/Source/FileManager.cpp` copies the files into the staging
directory, then, when the destination is a recognized primary link, calls
`std::filesystem::remove(rDestination)` and afterwards
`std::filesystem::rename(rStaging, rDestination)`: two separate filesystem
operations, between which the game's `Output\Data` is absent. Its `catch`
block recreates the link when the destination is missing after a failure,
and keeps the staging directory as a recovery copy when that link creation
fails.

Root cause, from code reading of the current source: the reference's wording
describes a single atomic swap that the code does not perform. The wording
predates the change that added the per-worktree, per-game lock around a
linked worktree's `--materialize-data` step.

## Design

Rewrite the one clause in `## Local generation` to state what the code does.
The author recommends wording such as "staging primary files, then removing
only the affected recognized link and renaming the staging directory into its
place, recreating the link if that fails", because it names the two-step
replacement and its failure recovery without restating code-owned detail. Keep
the paragraph's other sentences unchanged and rewrap only that paragraph.

The author recommends a wording fix over making the replacement atomic in
DataPacker: Windows offers no single call that replaces a directory symbolic
link with a non-empty directory, and the brief absent window does not affect
`/compile`, whose linked-worktree link creation and `--materialize-data` step
take the same per-worktree, per-game lock.

## Critical files

- `.agents/skills/compile/references/runtime-data-mode.md`
- `DataPacker/Source/FileManager.cpp` (read only)

## In scope

- `.agents/skills/compile/references/runtime-data-mode.md`
  `## Local generation`: the clause describing how copy-on-write
  materialization replaces the recognized link, in the paragraph that ends the
  description of the Local generation build's `--materialize-data` step.

## Out of scope

- `DataPacker/Source/FileManager.cpp` and any change to how DataPacker
  replaces the link.
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` and every other
  section of `runtime-data-mode.md`.

## Risk triggers and invariants

- Tier 1: a documentation correction to a skill reference that makes the text
  match unchanged code behavior, with no net change to agent behavior.
- No determinism, CRC, wire, `.pack`, `kiVersion`, threading, or build
  exposure.

## Acceptance criteria

- The `## Local generation` clause no longer calls the link replacement
  atomic and matches `PublishMaterializedOutput`'s remove-then-rename order and
  its link recreation on failure; the diff is decisive.

## Notes

- Found by adversarial review of the change that serialized linked-worktree
  `Output\Data` link creation with Local `--materialize-data`.
