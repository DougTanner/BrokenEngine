<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:33:46.038Z","dependsOn":[],"tier":3} -->
# One Headless Blender at a Time, by a Machine-Wide Lock

## Context

The user asked: "Edit the skill(s) so that only one Blender is launched at once
(make it a windows global lock -> followup plan), also see if it can run at
lower priority". Agents of several sessions had run Blender side by side, one of
them alone using most of the processor at normal priority, and the PC became
slow.

The skills now carry the rule as prose, in
`.agents/skills/author-3d-asset/references/blender-pass.md` `## Launch`: wait for
every headless Blender process, set the shell to `BelowNormal`, then start
Blender. That leaves three gaps, which this Plan closes:

- Two sessions can both see no Blender and then both start one, because looking
  and starting are two steps.
- A caller that skips the wait is not stopped.
- DataPacker knows nothing of the rule. `ExportBlenderScene` in
  `DataPacker/Source/BlenderExport.cpp` starts `blender.exe` through
  `common::RunExecutable`, inside each scene's own `std::async` job
  (`RunExportJobs` in `DataPacker/Source/Main.cpp`), so several changed Blender
  sources start several at once
  (`DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`).
  `RunExecutable` in `Common/WindowsUtils.cpp` passes no priority class.

Measured with Blender 5.2.3 LTS on Windows 11:

- Blender started from a normal shell has the normal class. Started after the
  shell set its own class to `BelowNormal`, it has `BelowNormal`.
- A PowerShell script without a `param` block that passes `$args` to
  `Invoke-WorktreeCliTrackedProcess`
  (`.agents/scripts/WorktreeCliSessionExclusion.psm1`) handed Blender every
  argument, its output, and its exit code unchanged, also when the caller
  captured the output. This holds for `pwsh -File <script> ...`. Called as
  `& <script> ...`, PowerShell removes the bare `--` that Blender needs.
- When Claude Code stops a command, the processes under it end and a named mutex
  they held is free again. When a command only outlasts its timeout, Claude Code
  keeps it running and reports its end later.

## Design

What follows is the author's recommendation.

1. **The lock** is the Windows named mutex `Global\BrokenEngineBlender`. `Global\`
   makes it one for all sessions and worktrees of the machine. Windows frees a
   mutex when its owner ends for any reason, and a waiter sleeps in the kernel
   with no polling. A lock file or the WorktreeCli session ledger would need
   clean-up of dead owners, and the ledger is one per repository. A waiter that
   gets the mutex as abandoned owns it and goes on.
2. **The launcher** is one new script, `.agents/scripts/Invoke-Blender.ps1`, with
   no `param` block:
   - It finds the installed Blender by the same rule as `FindBlender` in
     `DataPacker/Source/BlenderExport.cpp`, so callers name no path.
   - It takes the mutex. When another process has it, it prints one line that it
     waits, then waits without a time limit.
   - It sets its own process to `BelowNormal`, which Blender inherits.
   - It runs Blender with `$args` through the existing
     `Invoke-WorktreeCliTrackedProcess`, whose job object ends Blender when the
     launcher ends. So a stopped launcher leaves no Blender behind.
   - It releases the mutex in `finally` and exits with Blender's exit code.
   - It always runs Blender headless: it adds `--background` itself.
3. **DataPacker** keeps starting `blender.exe` itself and takes the same mutex
   around each `common::RunExecutable` call in `ExportBlenderScene`, on the
   thread of the job, released on every way out. Several changed sources then
   convert one after another. `RunExecutable` gets one optional argument for
   the priority class, which only this call uses, with
   `BELOW_NORMAL_PRIORITY_CLASS`. DataPacker does not call the launcher, so it
   needs no PowerShell and never waits for a lock it holds itself.
4. **No caller can block itself.** The holders are the launcher, for one Blender
   run, and one DataPacker job, for one Blender run. No script given to Blender
   starts DataPacker or the launcher, and `blender-pass.md` says so. DataPacker
   takes its own `BrokenEngineDataPacker` mutex first and the Blender mutex
   second, and nothing takes them the other way round.
5. **The skills** call the launcher. `blender-pass.md` `## Launch` drops the wait
   command, the priority line, and the bullets about them. It keeps: every
   headless start goes through the launcher, in its `pwsh -File` form because of
   the `--`; run it in the foreground with the host's maximum timeout; and what
   to do when that timeout comes first.
6. **The live Blender of `/improve-model-shape`** does not take the lock. Its
   window stays open through a whole agent pass and is idle for most of it, so
   holding the lock would stop every conversion on the machine for that time. It
   keeps the priority line and the rule that main dispatches no other Blender
   work during such a pass. Both sentences move into that skill, because the
   priority line leaves `blender-pass.md`.

## Critical files

- `.agents/scripts/Invoke-Blender.ps1` (new)
- `.agents/skills/author-3d-asset/references/blender-pass.md`
- `.agents/skills/author-3d-asset/SKILL.md`
- `.agents/skills/improve-model-shape/SKILL.md`
- `DataPacker/Source/BlenderExport.cpp`
- `Common/WindowsUtils.h`
- `Common/WindowsUtils.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- The new launcher script, as `## Design` item 2 says.
- `ExportBlenderScene`: the mutex around its `common::RunExecutable` call, and
  the priority class in that call.
- `common::RunExecutable`: the one optional argument; its other callers stay as
  they are.
- `blender-pass.md` `## Launch`.
- `author-3d-asset/SKILL.md`: the `## Rules` bullet about one headless Blender,
  and the priority statement in the DataPacker command of
  `### Packing another project`, which goes away.
- `improve-model-shape/SKILL.md` `## Inputs`, the setup bullet about the live
  Blender.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`: the sentence
  that simultaneous dirty scenes keep separate processes, and the one about how
  DataPacker launches Blender.

## Out of scope

- A limit on Blender's threads (`--threads`).
- The priority of DataPacker's own work, and of any other program it starts.
- A hook that refuses a direct start of `blender.exe`.
- What Blender or `DataPacker/Scripts/ExportBlenderScene.py` writes:
  `kiBlenderExportVersion` stays.
- Blender windows a person opens.
- Documents of game projects. They go on working with their own commands, but
  such a command does not take the lock.

## Acceptance criteria

1. Two launcher calls started together, each with a short expression that prints
   its start and end time, run one after the other, and both print their output
   and return their own exit code.
2. Blender started by the launcher from a shell of normal priority reports
   `BelowNormal`, and receives `--`, an argument with a space, and an argument
   that starts with `--` unchanged.
3. When the Blender of a holding launcher is ended from outside, that launcher
   returns a non-zero exit code and the waiting one starts.
4. When a holding launcher is ended from outside, its Blender ends too and the
   waiting launcher starts.
5. With two changed Blender sources, one DataPacker run converts both, never
   with two `blender.exe` processes at the same time, both of them
   `BelowNormal`. While a launcher holds the lock, DataPacker waits and then
   finishes.
6. DataPacker Release and one client and one server Debug build succeed, because
   `Common/WindowsUtils.h` reaches them.
7. `Validate-Skill.ps1` passes for both skills, and a search of `.agents/` finds
   no command that starts `blender.exe` headless apart from the launcher.

## Notes

- Tier 3: it adds a lock on which other sessions wait, and threading in
  DataPacker's jobs (`.agents/references/risk-tiers.md`).
- Accepted effect: a DataPacker run holds its own single-instance mutex, and in a
  bootstrap refresh the bootstrap mutex too, while it waits for another session's
  Blender. This happens only when a Blender source has no matching
  `.BlenderExport` proof.
- Accepted gap: when DataPacker alone is ended by force, Blender may finish its
  conversion after the mutex is free, because `RunExecutable` uses no job object.
- A mutex made by a process with administrator rights can refuse a normal one.
  The launcher and DataPacker then stop with the Windows error; they never start
  Blender without the lock.
- No determinism, wire, save, `.pack`, or shader surface changes.
