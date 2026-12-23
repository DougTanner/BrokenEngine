<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:10:23.291Z","dependsOn":[],"tier":3} -->
# Keep Worktree Links Safe While Session Setup Rebuilds ThirdParty

## Context

Worktree builds link the primary checkout's `ThirdParty.<Config>.lib` files.
Creating or resetting another worktree can rewrite those same files at the same
time, and nothing keeps the two apart. This was found by reading the code; no
failed build or failed session setup has been traced to it.

Confirmed from source:

- **What a worktree links.** `ThirdPartyLibraryDirectory` defaults to
  `ThirdParty/Prebuilts/Platforms/VisualStudio2026/Output`
  (`Engine/Platforms/VisualStudio2026/Engine.props:10`, and
  `DataPacker/Platforms/VisualStudio2026/DataPacker.vcxproj:137`). In a linked
  worktree, `.agents/scripts/Provision-WorktreeThirdParty.ps1:284` makes that
  directory a link to the primary's. Only a worktree that itself changed a
  ThirdParty input links its own candidate instead
  (`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1:343-346`).
- **What rewrites it.** `.agents/scripts/Initialize-AgentWorktreeSession.ps1:124`
  runs `Bootstrap-AgentTools.ps1`, whose line 480 builds `ThirdParty.sln` in
  Debug, Profile, and Release. `Invoke-BootstrapBuild` (line 91) passes no
  `OutDir`, so the output is the shared directory. The rename-aside step in that
  function covers only executables; the ThirdParty call passes none.
- **What does not exclude the overlap.**
  - The bootstrap mutex (`Bootstrap-AgentTools.ps1:451`) covers the rebuild. A
    game build takes it only for short stamp checks (`Test-SharedDataUnchanged`
    in `Invoke-CompileBuild.ps1:230`, `Resolve-AgentSharedDataStatus` in
    `AgentScriptCommon.psm1`) and has released it before linking. The local
    DataPacker build in `Build-WorktreeTarget.ps1` never takes it.
  - The WorktreeCli build lock is one file per target inside one worktree
    (`AcquireBuildLock`, `Tools/WorktreeCli/BuildCommand.cpp:346`), and
    bootstrap starts MSBuild directly.
  - Operation claims (`Register-WorktreeCliSession`,
    `WorktreeCliSessionExclusion.psm1:145`) do not exclude each other, and the
    provisioning claim ends before the compile and link.

So this order is possible with ordinary sessions: a ThirdParty input change
lands; session A, which has no ThirdParty change of its own, starts a build; a
new worktree is created for session B and rewrites the libraries; A links during
that rewrite.

Observed on the primary checkout on 2026-12-23: all three libraries were last
written on 2026-12-19 at 07:27, the morning after `d251b3b35` changed ThirdParty
inputs. Their creation times, and the last-write time of the directory holding
them, were still 2026-11-07. Replacing a file by delete or rename would have
updated the directory's time, so the librarian wrote over the existing files.
Each is about 300 MB.

The window is narrow. The rebuild is incremental, so the libraries are rewritten
only by the first full bootstrap after a build input changed. Bootstrap also
skips the rebuild when the primary has uncommitted ThirdParty inputs, and under
`-SharedDataOnly`.

Not confirmed:

- Whether `link.exe` and `lib.exe` open the library so that one fails while the
  other has it open. If so, the result is a failed worktree build, or a failed
  session setup, because `Invoke-BootstrapBuild` throws on a nonzero exit.
- Whether a link can read a partly written library, and whether it then fails
  or succeeds with mixed content.
- Whether a library can be renamed over while `link.exe` has it open.

## Design

What follows is the author's recommendation.

1. Re-check the source facts above against the current tree.
2. Settle the three unconfirmed points with a toy static library and program
   under `Temp/`, using the installed `lib.exe` and `link.exe`. Make the library
   large enough that the overlap can be timed. Never use the primary's `Output`
   or the real mutex.
3. If the overlap can neither fail a process nor give a link mixed content,
   finish without an edit and report the probe results.
4. Otherwise give the user the results and the choice in
   `## Unresolved decisions`, then implement only the chosen option.

## Unresolved decisions

How should the overlap be handled, once step 2 shows what it does?

- **A. Build beside, then replace (recommended if the probe shows a library can
  be replaced safely).** Bootstrap builds ThirdParty into its own directory in
  the primary, then puts each changed library in place with one rename over the
  old file, retrying for a bounded time while a link has it open. `/compile`
  already builds ThirdParty with another `OutDir`
  (`Invoke-CompileBuild.ps1:190-193`). Builds never wait, and no new lock is
  needed. Costs: about 1 GB more disk in the primary, and a wait in session
  setup if the linker blocks the rename.
- **B. A lock between links and the rebuild.** Builds hold a shared lock and the
  ThirdParty rebuild takes it alone. This also covers a linker that opens the
  library more than once. Costs: session setup waits for every running build, or
  builds wait for the rebuild, and it adds a cross-worktree lock where
  `.agents/skills/compile/references/worker.md` `## Rules` says to add no others.
- **C. Accept it.** Record in that document that a link failure naming
  `ThirdParty.<Config>.lib` during another session's setup is retried once. This
  fits only if the probe shows the overlap always fails visibly and never links
  mixed content.

## Critical files

- `.agents/scripts/Bootstrap-AgentTools.ps1`
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` (option B only)
- `.agents/scripts/Build-WorktreeTarget.ps1` (option B only)
- `.agents/scripts/AgentScriptCommon.psm1` (option B only)
- `.agents/skills/compile/references/worker.md`
- `ThirdParty/Prebuilts/Platforms/VisualStudio2026/AGENTS.md`

## In scope

Until the user answers, only steps 1 and 2 of `## Design`, which change no
tracked file. After the answer, only the chosen option's regions:

- A: `Invoke-BootstrapBuild` and the ThirdParty build and library check in the
  locked action of `Bootstrap-AgentTools.ps1`; `## Build Configuration` and
  `## Consumer Provisioning` in the ThirdParty `AGENTS.md`.
- B: the ThirdParty build in the same locked action; `Invoke-WorktreeCliBuild` in
  `Invoke-CompileBuild.ps1`; the local build in `Build-WorktreeTarget.ps1`; one
  lock helper in `.agents/scripts/AgentScriptCommon.psm1`; the coordination
  bullet in `worker.md` `## Rules`.
- C: one bullet in `worker.md` `## Rules`.

## Out of scope

- When bootstrap runs, how long it holds its mutex, and the waits on that mutex.
- The session candidate library and the choice of when to link it.
- A ThirdParty build started by hand in the primary, for example in Visual
  Studio.
- The shared AgentTools executables and the DataPacker seed copy, which have
  their own protection.

## Risk tier and invariants

Tier 3: the change alters build/bootstrap coordination that can block other
sessions (`.agents/references/risk-tiers.md`). No engine code, pack format, or
simulation state changes.

- The three primary libraries stay present and nonempty while worktrees are
  active (`ThirdParty/Prebuilts/Platforms/VisualStudio2026/AGENTS.md`
  `## Consumer Provisioning`).
- The DataPacker prebuild after the rebuild links the new Release library.
- A bootstrap with unchanged inputs still rewrites no library.
- A lock, if chosen, is never waited for in an order that can deadlock with the
  bootstrap mutex or the `BrokenEngineDataPacker` mutex.

## Acceptance criteria

The supplied evidence records no run that reproduced a failure. Check with toy
libraries or a scratch copy under `Temp/`, without the real mutex or the
primary's `Output`.

- The probe results state, for each point under "Not confirmed", what happened
  and the exit code or diagnostic that shows it.
- With A or B: a link overlapping a rebuild finishes successfully with only the
  old or only the new library, and the rebuild succeeds or waits for a bounded
  time.
- With A: a second run with unchanged inputs leaves every library's last-write
  time as it was.
- With C, or when step 3 applies: the probe shows no link that succeeds with
  mixed content.
- With an edit: the static-checks runner, invoked as
  `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The originating residual is the missing exclusion between a worktree link and
the ThirdParty rebuild. It existed before the session that filed this Plan and
is independent of that session's change.
