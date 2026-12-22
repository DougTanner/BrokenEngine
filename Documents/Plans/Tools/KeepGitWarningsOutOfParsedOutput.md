<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:08:17.952Z","dependsOn":[],"tier":2} -->
# Keep Git warnings out of the output WorktreeCli parses

## Context

A review of `Tools/ToolCommon` found that a warning printed by a successful Git
command makes WorktreeCli misread that command's answer. It is confirmed in the
source at commit `32bacf3af` and reproduced.

`RunGit` (`Tools/ToolCommon/ToolCliCommon.cpp:392-407`) passes
`kuiRunProcessMergeStandardError`, so Git's error stream goes into the same pipe
as its output (`:257`). Every caller parses that text as a path, a commit, a
branch name, a listing, or a Plan's bytes. Git can print a warning or trace
lines to the error stream and still exit 0, and `RunGit` then returns them as
part of the answer.

The first caller to break is `ResolveGitCommonDirectory`
(`PlanSchedulerClaims.cpp:245-254`). It trims only line endings and treats the
rest as a directory, so `ResolveContext` (`:643-656`) rejects a valid checkout.
`RunList` reports that as `invalid-context` (`PlanScheduler.cpp:286-289`).
`PlanMetadata.cpp:253`, `:305`, and `:345`, and `LandingLockLifecycle.cpp:112`
and `:172`, read Git output the same way.

Reproduced with the provisioned WorktreeCli in a valid session worktree, running
`plan list --repo <Git common directory> --worktree <worktree>`:

| Environment | Exit code | `code` |
|---|---|---|
| ordinary | 0 | `ok` |
| `GIT_TRACE=1` | 1 | `invalid-context` |
| `core.fsync=bogus` set through `GIT_CONFIG_COUNT`, `GIT_CONFIG_KEY_0`, and `GIT_CONFIG_VALUE_0`, which makes Git warn about an unknown value | 1 | `invalid-context` |

## Design

Recommended: remove `kuiRunProcessMergeStandardError` from `RunGit` and keep
`kuiRunProcessNoWindow`. `RunGit` already drops all output when Git fails, so no
caller loses text it uses.

Git's messages then go to WorktreeCli's own error stream, including the message
of a Git command that fails, which is dropped today. The JSON result on standard
output is separate and does not change.

Risk trigger: Tier 2, scoped behavior of one tool. No lock, claim, or Plan
format changes.

## Critical files

- `Tools/ToolCommon/ToolCliCommon.cpp`

## In scope

- The `uiFlags` value in `RunGit`.

## Out of scope

- `RunProcess`, `RunGitWithOptions`, and the merge flag itself.
- `RunMsBuildToLog` in `BuildCommand.cpp`, which merges both streams on purpose
  for the retained build log.
- `GitTestFixture::RunGit`, which has its own options.
- Changing how callers parse Git output, and new self-test cases.

## Acceptance criteria

- In the same worktree, `plan list` exits 0 with `code` `ok` and prints the same
  JSON in all three environments from the table.
- `plan list` with a `--worktree` that is not a Git checkout still returns
  `invalid-context`.
- A build's retained log still holds MSBuild's output and error text together.
- WorktreeCli and AgentHarness build, and `WorktreeCli.exe self-test` passes.

## Notes

- Build and test a candidate through `/compile`; a linked worktree never writes
  the provisioned WorktreeCli output.
