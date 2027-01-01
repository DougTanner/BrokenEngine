<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T15:16:31.748Z","dependsOn":[],"tier":2} -->
# Read all Plans of a commit with one Git process

## Context

`WorktreeCli plan list` takes more than five seconds, and sessions wait for it.
On a queue of 73 Plans, at commit 6dacf02ea, two runs took 5.7 and 5.9 seconds.
`GIT_TRACE` showed 178 Git processes in each, 148 of them `git show`.

Root cause: `BuildPlansAtCommit` (`Tools/WorktreeCli/PlanMetadata.cpp:302`)
lists the Plans of a commit with one `git ls-tree`, then starts one `git show`
for each Plan (line 345). `RunList` in `Tools/WorktreeCli/PlanScheduler.cpp`
calls it for the target tip and again for the session commit, each time for the
engine repository and for every private project repository
(`AddPrivateProjectPlans` in `Tools/WorktreeCli/PlanSchedulerClaims.cpp`). The
cost therefore grows with twice the number of queued Plans. Reading every file
under `Documents/Plans` of one commit through a single Git process took 0.14
seconds on the same computer.

The same function serves `plan claim-next`, `plan validate`, and every other
command that reads the target tip (`BuildPrimaryTipPlans`). `claim-next` and a
full `validate` read it while they hold the scheduler guard, so other sessions'
claims wait too. A `/next-plan` claim that names no Plan runs `plan list` once
before it claims, and again after it when the claimed Plan names enough files to
overlap another one.

## Design

The author's recommendation is to read all Plan blobs of one commit with one more
Git process, inside `BuildPlansAtCommit`, so every caller gains at once and none
changes:

1. Ask `git ls-tree` for sizes too (`-l`). Each row then gives the blob ID and
   its size in bytes.
2. Collect the blob IDs of the rows that need reading, which are the rows that
   reach the `git show` call today, and pass them all to one
   `git show <blob ID> <blob ID> ...`. Git prints the raw blobs one after
   another without a separator, so the sizes split the output. Checked at commit
   6dacf02ea: the output for the 40 Markdown files under `Documents/Plans` had
   275,556 bytes, exactly the sum of their sizes.
3. Return `false`, as for a failed `git show` today, when the output length is
   not the sum of the sizes. Start no process when no row needs reading.
4. Split the IDs over several calls before the command line reaches the Windows
   limit of 32,767 characters, which is about 780 Plans in one repository.

`RunProcess` (`Tools/ToolCommon/ToolCliCommon.cpp`) cannot write to a child's
standard input, so `git cat-file --batch` would need a change in code all tools
share. That is why this route passes the IDs as arguments.

Keep the two reads of the target tip and the session commit. Sharing them would
save little once each is one process.

## Critical files

- `Tools/WorktreeCli/PlanMetadata.cpp`

## In scope

- `BuildPlansAtCommit` in `Tools/WorktreeCli/PlanMetadata.cpp`, and a static
  helper beside it when that keeps it readable.

## Out of scope

- The results of every `plan` command: rows, order, diagnostics, codes, and exit
  codes stay as they are.
- `ParsePlanBytes`, `BuildPlans`, `MarkCycles`, and the callers.
- The scheduler guard, claim records, remote claim refs, and the metadata format.
- A cache of Plans between runs.
- `Tools/ToolCommon/`.
- `.agents/skills/next-plan/`, which calls the command and needs no change.

## Acceptance criteria

- On one unchanged repository state, `plan list` and
  `plan validate --lint-only` of the old and the new program print the same JSON,
  apart from claims other sessions make or release between the runs.
- `GIT_TRACE` of one `plan list` shows no `git show` for a single Plan, and at
  most one for each repository and commit read.
- `plan list` on the real queue takes less than half the time the old program
  takes, measured right after each other.
- In a scratch repository whose commit holds a valid Plan, a Plan without
  metadata, an empty Plan file, a Plan with CRLF line ends, one with non-ASCII
  text, one without a final line end, and an `AGENTS.md`, both programs print the
  same `plan list` result. The same holds for a commit without any Plan.
- The WorktreeCli build and its `self-test` pass.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): it changes how one tool reads its
  input. No format, lock, or result changes.
- Build WorktreeCli through `/compile`, which builds a candidate and promotes it
  at landing. Use the candidate as the new program in the checks.
- A wrong split would give a Plan another Plan's metadata, so the check on the
  total length in `## Design` item 3 stays although it should never fail.
- No game code, determinism, save, replay, or network protocol is touched.
