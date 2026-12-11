<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:53:31.043Z","dependsOn":[],"tier":3} -->
# Detect data inputs edited and reverted during the bootstrap Shared data export

## Context

The primary AgentTools bootstrap (`.agents/scripts/Bootstrap-AgentTools.ps1`)
records the primary `HEAD`, runs the primary DataPacker over the live primary
checkout's data inputs, and afterwards writes `SharedDataStamp.txt` only when
`Get-AgentDataInputChanges` (`.agents/scripts/AgentScriptCommon.psm1`) reports
no committed or uncommitted data-input difference from that commit and the
publish identity is this export's token or the one before it.

DataPacker reads its inputs from disk while the export runs; for example
`ReadTuningConstants` reads `TuningConstants.json` from the project data
directory (`gpFileManager->mpInputDirectories[1]`) in
`DataPacker/Source/Main.cpp`. `Get-AgentDataInputChanges` runs `git diff
--name-only <commit>` and `git ls-files --others` only after the export ends,
so it sees only the final working tree. An input edited before DataPacker reads
it and reverted before that diff (a user edit undone, or a branch switch and
back in the primary) leaves an empty diff: the bootstrap stamps the commit and
identity, and worktree game builds resolve Shared against outputs exported from
inputs that commit does not hold. The bootstrap mutex excludes only peer
bootstraps, not user edits or Git operations in the primary.

Root cause, from code reading of the current source: the stamp's provenance
check compares the inputs' state after the export, never the inputs DataPacker
actually consumed. Today `.agents/skills/compile/references/runtime-data-mode.md`
`## Mode selection` states this as a limit of what the stamp vouches for.

## Design

Choose the detection mechanism in `## Unresolved decisions`, then implement it
inside the bootstrap's per-project export and stamp block so an edit-and-revert
during the export leaves the stamp unwritten with a warning, like the existing
data-input difference warning. Then remove the edit-and-revert limit from
`runtime-data-mode.md` `## Mode selection` and state the stronger guarantee.

## Unresolved decisions

1. How the bootstrap proves the consumed inputs equal the stamped commit.
   - (a) Last-write-time watch: before the export, record the last-write time
     of every data-input file (`Test-AgentDataInputPath` for the project); after
     the export, refuse the stamp when any is newer than the export start or
     any file appeared or disappeared. Script-only and cheap, but DataPacker
     itself rewrites some tracked inputs (island BC textures, scene
     `.PreExport` markers), so those writes must be told apart from foreign
     edits, or the stamp stays unwritten more often.
   - (b) Consumed-input manifest: DataPacker records the Git blob hash of every
     input file it reads, and the bootstrap compares each against
     `git rev-parse <commit>:<path>`. Exact, but it changes DataPacker and
     every input reader.
   - (c) Export from a clean snapshot of the commit's data inputs. Exact, but
     DataPacker derives its repository root and permitted output directory
     from its engine-data argument (`DataPacker/Source/FileManager.cpp`), and
     the Engine/Data tree is large to copy.
   - Recommendation: (a), confirming first how DataPacker's own input rewrites
     interact with it; if they make (a) refuse ordinary clean refreshes,
     return to the user with (b).

## Critical files

- `.agents/scripts/Bootstrap-AgentTools.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/compile/references/runtime-data-mode.md`
- `DataPacker/Source/Main.cpp` (only under decision 1(b))

## In scope

- `.agents/scripts/Bootstrap-AgentTools.ps1`: the per-project export and stamp
  block inside the `foreach ($gameProject in $gameProjects)` loop.
- `.agents/scripts/AgentScriptCommon.psm1`: one helper next to
  `Get-AgentDataInputChanges` if the chosen mechanism needs one.
- `.agents/skills/compile/references/runtime-data-mode.md` `## Mode selection`
  (the stamp bullet's edit-and-revert limit) and
  `## Wrapper bootstrap Shared-data refresh` (one sentence on the new check).
- `DataPacker/Source/Main.cpp` and its input readers, only under decision 1(b).

## Out of scope

- The data stamp's format and location, `Resolve-CompileContext.ps1` mode
  selection, and `/compile`'s Shared checks.
- Serializing user edits or Git operations in the primary against the
  bootstrap.
- DataPacker runs outside the bootstrap.

## Risk triggers and invariants

- Tier 3: build/bootstrap coordination that can block other sessions (runs
  inside the bootstrap mutex); under decision 1(b) also a DataPacker output
  change.
- Invariant: the bootstrap writes `SharedDataStamp.txt` only for outputs
  exported from inputs equal to the stamped commit, including inputs changed
  and restored during the export.
- No determinism, CRC, wire, or replay exposure; under decision 1(b) a new
  DataPacker output file needs its place in the Data inventory rules.

## Acceptance criteria

- With a data input (for example the BrokenEngineSandbox
  `TuningConstants.json`) edited after the export starts and reverted before it
  ends, the bootstrap writes no `SharedDataStamp.txt` and warns, naming the
  path. Code reading settles this when the verifying session cannot run the
  primary bootstrap; the supplied evidence records no live setup.
- A refresh with no edit during the export still writes the stamp.

## Notes

- Found while adding the publish identity to the Shared data stamp; that
  change narrowed the stamp's guarantee to the inputs the post-export diff sees
  and kept this case out of scope.
