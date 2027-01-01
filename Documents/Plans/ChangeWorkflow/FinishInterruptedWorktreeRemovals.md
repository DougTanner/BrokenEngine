<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T19:12:12.140Z","dependsOn":[],"tier":2} -->
# Finish Interrupted Worktree Removals

## Context

`/cleanup-worktrees` can leave a worktree's folder, and sometimes its session
branch, behind after Git has dropped the worktree's registration. Later runs
take their candidates from `git worktree list`, so they never see the leftovers
again. The fault is older than the change that made cleanup age worktrees by
activity, and that change left it out of scope.

The removal loop (`foreach ($candidate in $eligible)`) of
`.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1` runs
`git worktree remove --force` and trusts its exit code. That code misleads in
two ways, both reproduced in a scratch repository with Git 2.54.0.windows.1:

- **Something in use.** With a file in the worktree open without delete sharing,
  or the worktree folder being a process's current directory, Git exits 255,
  leaves the folder, and still drops the registration. The script reports the
  worktree as retained (`git worktree remove failed`) and skips the branch.
- **A junction inside.** With a junction in the worktree's `Temp/`, Git exits 0
  and drops the registration, but leaves the junction and the folders above it.
  The script reports the worktree as removed and deletes the branch. A symbolic
  link in the same place is removed normally.

Also found in scratch repositories:

- Renaming the worktree folder to its own unchanged path with the Windows call
  `MoveFileExW` was refused in both in-use cases, and when the current directory
  was a subfolder. It succeeded in the junction case and in an idle worktree. It
  was also refused for a file open with delete sharing, which Git can remove. It
  succeeded while a program stored in the worktree was running from elsewhere,
  where Git then fails as in the in-use case.
- During 10,000 such calls, two threads that kept looking up and opening the
  folder never found it missing. With a rename to a sibling name and back, they
  often did. `[IO.Directory]::Move` and `Rename-Item` refuse an unchanged path
  themselves, so they cannot make this check.
- `Remove-Item -Recurse -Force` in PowerShell 7 deleted the junction leftover
  and left the junction's target intact.

Eleven leftover folders were on the computer where this was found, under
`~/<cli home>/worktrees/BrokenEngine/`. A read-only look on 2027-01-01 found no
files in any of them:

- Nine hold only `Temp/` with empty folders and junctions, and have no branch,
  which matches the junction case. In `.claude`:
  `06a76bf0-790e-4b51-8e6d-f6336ca75020`,
  `92eb189e-4947-46c0-890a-0ae05178d60d`. In `.codex`:
  `253256c9-09b2-45a5-bfa3-ac8566b3f8dd`,
  `adab4516-735b-43df-9801-c74a99d9e821`,
  `b7ed3499-e5e1-4eee-bdfc-bb5ed5d98af9`,
  `bc3b895f-73dc-46c1-8907-1a606da1b250`,
  `c41a401f-b39a-4cb3-ab9f-5466fa01b595`,
  `d83eebfe-6881-489b-89b0-6555986a7727`. In `.agy`:
  `0bc26c84-8d38-4c6a-86f8-103e66f55059`.
- Two in `.claude` are empty and still have their `claude/<id>` branch, which
  matches the in-use case. `111a1afb-4aa4-4d47-8bf9-1a839b4783de` is at
  `1973bb588`, whose files are identical to main commit `8a0143c72`.
  `4ee7bb00-cac1-4510-9aaa-36dec2d0b644` is at `f533dcad7`, which main contains.

## Design

Recommended, all in the removal loop of `cleanup-worktrees.ps1`:

1. Inside the existing `Invoke-AgentWorktreeRemovalLock` block, after the
   `Get-AgentWorktreeKeepEnd` check and before `git worktree remove`, call
   `MoveFileExW` through `DllImport` with the candidate path as both names and
   no flags. When it is refused, do not call Git: retain the worktree with a
   reason that says it is in use. It stays registered, so the next cleanup tries
   again. Never move the folder to another name, even briefly: `HealClaims` in
   `Tools/WorktreeCli/PlanSchedulerClaims.cpp` does not take the removal lock,
   and deletes the Plan claim of a worktree whose folder is missing.
2. When `git worktree remove` fails, read the registrations again. Retain the
   worktree as today only when it is still registered. Otherwise the removal has
   started and cannot be undone, so continue as for a success.
3. When the registration is gone but the folder is still there, delete that
   exact folder with `Remove-Item -LiteralPath ... -Recurse -Force`. When that
   fails, add a residual that names the folder. Delete the session branch by the
   existing rules either way.

The rename check is recommended because it stops the common failure before
anything is lost. Steps 2 and 3 are still needed for junctions, for a program
running from the worktree, and for a file opened after the check.

Retaining a worktree whose only open files allow deletion is an accepted cost:
something is still using it, and the next run removes it.

## Critical files

- `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1`
- `.agents/skills/cleanup-worktrees/SKILL.md`

## In scope

- `cleanup-worktrees.ps1`: the `foreach ($candidate in $eligible)` loop.
- `cleanup-worktrees/SKILL.md` `## Rules`: the statement that the script never
  removes a worktree folder Git has not registered, corrected to allow a folder
  whose registration this run's own removal dropped.
- The leftover folders and branches `## Context` lists, only as the user answers
  `## Unresolved decisions`. This changes no tracked file.

## Out of scope

- The 48-hour activity rule (`Get-AgentWorktreeKeepEnd`) and the lock cleanup
  shares with `/eod` (`Invoke-AgentWorktreeRemovalLock`), which the user
  approved as they are.
- A general search for, or automatic deletion of, folders Git does not list.
- Closing the programs that hold a worktree open.
- The `Temp/`, Codex log, and Antigravity history cleanup.

## Unresolved decisions

**Delete the leftover folders and branches that already exist?** They may belong
to other sessions, so look again at what each one holds (files, junction
targets, and commits on its branch that main lacks), show the user the result,
and ask before deleting anything.

- Delete those that hold no files and whose branch has nothing main lacks.
  Recommended: the look on 2027-01-01 found nothing of value in any of them.
- Leave them. They take almost no space, but no cleanup will ever remove them.

Delete each approved folder by its exact literal path, without following its
junctions. Leave any folder that has gained files or is registered again.

## Acceptance criteria

In a scratch repository that has a copy of the needed scripts and worktrees old
enough to remove, never against the real checkout:

- A worktree with a file held open, and one that is a process's current
  directory, are each reported as retained because they are in use. Folder,
  files, registration, and branch are all unchanged, and a run after the program
  closes removes them.
- While cleanup runs on such an in-use worktree that holds a Plan claim, another
  session that keeps running `plan validate` without `--lint-only` never removes
  the claim, and the folder is never missing from its registered path.
- A worktree with a junction in `Temp/` is removed with its folder and session
  branch, and the junction's target keeps its files.
- When the folder cannot be deleted after Git dropped the registration, the
  report names it as a residual and the session branch is deleted.
- An idle worktree without junctions is removed as before.
- The user has answered the question above, and the folders and branches match
  that answer.

## Notes

- Tier 2: behavior of one tool plus a matching skill rule. It touches no
  simulation, wire, save, or build surface.
- Main risk: cleanup deletes uncommitted work. The new deletion may only reach
  the exact candidate path, after the activity check has passed and Git no
  longer lists it.
- The script also cleans the Codex and Antigravity history of the user account,
  so a scratch run must keep those steps away from the real home folder.
