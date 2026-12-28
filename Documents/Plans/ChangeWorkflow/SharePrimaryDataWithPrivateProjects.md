<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T22:23:42.223Z","dependsOn":[],"tier":3} -->
# Share primary data with private projects

## Context

A private project (a nested Git repository under `Projects/`, found by
`Get-AgentPrivateProjectRepositories`) can never use Shared data. Every session
that builds one makes a Local generation build, which copies the project's whole
packed data directory into the worktree, even when the session changed no data
input. Found while planning the optional post-landing script for private
projects; the gap is older than that change and outside its scope. Line numbers
below are at engine commit 049147300.

Root cause, confirmed in source:

- `.agents/scripts/Bootstrap-AgentTools.ps1:502-506` refreshes only game
  projects whose client project file `git ls-tree HEAD` lists in the engine
  repository. The engine repository ignores private projects, so none is ever
  listed, no `SharedDataStamp.txt` is written for one, and
  `Resolve-AgentSharedDataStatus` answers `stamp-missing`, which means Local.

Removing that filter alone would be wrong, because everything the stamp vouches
for is asked of the engine repository only:

- `Get-AgentDataInputChanges` (`.agents/scripts/AgentScriptCommon.psm1:381-396`)
  runs `git diff` and `git ls-files` in the engine root. Neither sees a change
  inside the nested repository, so a session that changed the project's data
  would be told `stamp-match` and build against primary's older data.
- `Test-BootstrapPreExportGate` and `Get-BootstrapDataInputChanges` have the
  same gap in primary, so uncommitted project data could be exported and
  stamped as clean.
- The stamp records one commit, the engine's. Nothing records which commit of
  the private project the data was exported from.

The refresh and the change check must therefore change together.

## Design

These are the author's recommendations.

1. The data stamp gains one line: the commit of the repository that holds the
   project. For a project tracked by the engine that is the engine commit again,
   so there is one format with no special case. `Get-AgentSharedDataStamp`
   accepts only the new form. An older stamp reads as `stamp-unresolvable`, so
   builds use Local data until the next clean refresh rewrites it.
2. `Get-AgentDataInputChanges` takes both commits. For a private project it also
   runs the same two Git queries in the nested repository against the project
   commit, and adds the `Projects/<Name>/` prefix to each path before
   `Test-AgentDataInputPath` judges it. Any failed query still throws.
3. `Resolve-AgentSharedDataStatus` resolves the project commit in the session's
   own clone of the project. A commit that clone does not have gives
   `stamp-unresolvable`, which safely means Local.
4. In the bootstrap refresh, a project qualifies when its client project file is
   committed at `HEAD` of the repository that holds it. The pre-export gate
   reads that repository's `HEAD` before the input check, and the post-export
   gate checks against the same commit and writes it to the stamp.
   `Get-BootstrapDataInputChanges` also lists the nested repository's ignored
   files, because DataPacker packs those too. `DataInputWatcher` watches the
   file system and needs no change.
5. Before enabling the refresh, check every private project's post-landing
   script (`Projects/AGENTS.md` `## Post-Landing Script`). Such a script may rely
   on Local data, that is, on the project's `Output\Data` being the session's
   own files. With Shared data that directory can instead be a link to
   primary's, which another session's refresh can rewrite at any time. A script
   that relies on Local data must be made correct for Shared data, in its own
   repository and in the same session, before this change lands.

## Critical files

- `.agents/scripts/Bootstrap-AgentTools.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/compile/references/runtime-data-mode.md`
- `Projects/AGENTS.md`

## In scope

- `Bootstrap-AgentTools.ps1`: the committed-project filter,
  `Get-BootstrapDataInputChanges`, `Test-BootstrapPreExportGate`,
  `Invoke-BootstrapPostExportGate`, and the refresh loop that calls them.
- `AgentScriptCommon.psm1`: `Get-AgentSharedDataStamp`,
  `Get-AgentDataInputChanges`, `Resolve-AgentSharedDataStatus`, and the messages
  of `Invoke-AgentLinkedWorktreeSharedDataCheck` that name the stamp commit.
- `runtime-data-mode.md`: `## Mode selection` and
  `## Wrapper bootstrap Shared-data refresh`, where they state the stamp's lines,
  which projects are refreshed, and which repository is asked; and the sentence
  in `Projects/AGENTS.md` `## Post-Landing Script`, if needed, that a script must
  not assume `Output\Data` is the session's own.
- Checking private projects' post-landing scripts, and correcting one that
  relies on Local data.

## Out of scope

- One project using another project's data
  (`Documents/Plans/ChangeWorkflow/ShareOneDataSetBetweenProjects.md`).
- What counts as a data input, DataPacker, pack contents, and pack formats.
- How session clones of private projects are created or updated.
- Reading the older stamp form.

## Risk triggers and invariants

Tier 3: build and bootstrap coordination that can block other sessions.

- A build never uses Shared data when a data input of its project differs from
  the stamped commits, in either repository: committed, staged, unstaged, or
  untracked.
- Primary data exported from uncommitted project inputs is never stamped.
- A project tracked by the engine gets the same mode and reason as before, once
  a refresh has rewritten its stamp.
- A failed DataPacker run aborts the bootstrap today. That rule then covers
  private projects too, so a broken asset committed in one stops session
  creation, as it does for a tracked project. The first refresh of a private
  project may also hold the bootstrap mutex for a full export.
- No runtime, determinism, wire, or save exposure.

## Acceptance criteria

1. After a clean refresh, a session that changed no data input of a private
   project resolves `stamp-match` and Shared for it, and its client and server
   build without a Local data copy.
2. In that session, each of these alone resolves `inputs-differ` and Local, with
   the path listed under `Projects/<Name>/Data/`: a committed, a staged, an
   unstaged, and an untracked change to the private project's data.
3. An uncommitted change to a private project's data in primary, an ignored file
   included, makes the refresh skip that project with a warning and keep its
   existing stamp.
4. A stamp naming a project commit the session clone lacks, and a stamp in the
   older form, each resolve `stamp-unresolvable` and Local.
5. TestGame resolves Shared with unchanged inputs and Local with a changed one.
6. Every private project's post-landing script has been read and is correct when
   `Output\Data` is a link to primary's data.

## Notes

- A refresh run with changed `.agents/scripts/` needs the user's permission
  first, as `runtime-data-mode.md` `## Wrapper bootstrap Shared-data refresh`
  states.
- Keep private project names and details out of the engine commit and this Plan.
