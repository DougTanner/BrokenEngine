<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T17:13:34.970Z","dependsOn":[],"tier":2} -->
# Correct the include-order call for private project clones

## Context

`.agents/skills/code-style-review/references/worker.md` step 6, the rule 47
bullet, tells the worker to run `.agents/scripts/Invoke-IncludeOrderCheck.ps1`
with `-RepositoryRoot '<absolute repository toplevel>'` and the paths of the
selected ranges. When a session-changed review covers a private project clone
and is given that clone's own toplevel, step 3's inventory returns paths
relative to the clone, such as `Source/<file>.h`. Step 6 passes both on, and the
script refuses them:

```text
-Path entries must be repository-relative files under Common/, DataPacker/, Engine/, Projects/, Tools/: 'Source/<file>.h'.
```

The result is `status` `error` and exit code 2, so the worker must report the
include check as unavailable. In the observed session, one final header check was
lost this way; the other reviews passed only because the workers switched to the
engine root by themselves.

Root cause, confirmed in the script and by running it both ways on one file:

- The `$inRoot` test in the `-Path` branch accepts only the top-level
  directories in `$script:SourceRoots`, relative to `-RepositoryRoot`. A clone's
  files start with `Source/`.
- The script needs the engine worktree root for more than that test.
  `Get-AgentGameProjects` finds each game project below `Projects/`,
  `Get-ProjectFile` maps a path to its `.vcxproj` by its `Projects/<Project>/`
  prefix, and `Get-IncludeGroup` sorts an include by whether it resolves under
  `Engine/`, `Projects/` or `ThirdParty/` of that root.
- With the engine worktree root and `Projects/<Project>/Source/<file>.h`, the
  same file returned `status` `pass` and exit code 0.

So the script already supports private project clones, and the documented call is
what fails.

## Design

Recommended: correct the call in the rule 47 bullet and leave the script alone.
Rewrite the existing words instead of adding a paragraph:

- `-RepositoryRoot` is the absolute session worktree root, never a private
  project clone's toplevel.
- Each `-Path` entry is relative to that root, so a file in a private project
  clone is passed as `Projects/<Project>/<path in the clone>`.

Making the script accept a clone's toplevel is not recommended: it would have to
find the engine root and translate every path in its input and its results, only
to support a second way to make a call that already works.

## Critical files

- `.agents/skills/code-style-review/references/worker.md`

## In scope

- `## Steps` step 6, the rule 47 bullet: its documented command and the sentence
  that says which paths to pass.

## Out of scope

- Any change to `.agents/scripts/Invoke-IncludeOrderCheck.ps1`.
- The inventory call in step 3 and the scanner call in step 7.
- `.agents/skills/sweep/references/types/style-guide.md`, which passes the
  repository root its prompt states.
- The include-order rules themselves.

## Acceptance criteria

- The rule 47 bullet names the session worktree root and states the
  `Projects/<Project>/` form for a file in a private project clone.
- In a session with a private project clone, the documented command, run without
  `-Fix` on an existing `*.h` or `*.cpp` file of that clone, returns `status`
  `pass` or `fail`, not `error`.
- The documented command still returns `pass` or `fail` for a file under
  `Engine/`.
- `Invoke-StaticChecks.ps1` reports no failure.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): the edit changes how an agent
  makes a call, inside one skill.
- Origin: the run checkpoint of a `/next-plan` run found the failing call. It is
  a wrong documented call, so it is not recorded as a workflow incident.
- Exposure: no game code, build input, determinism, network protocol, or save
  data.
- Observing session: client `claude`; conversation session ID
  `c639d034-774d-4e1f-927c-386573c019ee`; worktree/branch UUID
  `ce8290b3-2bb0-48b1-bc58-a8e5fa06e74c`; session branch
  `claude/ce8290b3-2bb0-48b1-bc58-a8e5fa06e74c`; worktree
  `.claude/worktrees/BrokenEngine/ce8290b3-2bb0-48b1-bc58-a8e5fa06e74c`.
