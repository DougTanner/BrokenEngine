<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T22:13:31.822Z","dependsOn":[],"tier":2} -->
# Let the duplicate-Plan script exclude the completing Plan

## Context

`.agents/references/duplicate-plan-check.md` `## Candidates` (`:16-21`)
tells each caller to search and judge the items
`.agents/scripts/Find-DuplicatePlanCandidates.ps1` lists, excluding any
completing `/next-plan` Plan. Callers apply that exclusion by hand: the script
lists every live Plan in path mode, and the caller skips the completing Plan's
row before judging. The completing Plan is about to be deleted, so mapping a
proposal onto it loses the proposal.

The script already removes exact paths in landing mode:
`Get-CandidateItems` skips `$OwnPlan`
(`Find-DuplicatePlanCandidates.ps1:84`). Path mode passes an empty `$OwnPlan`
(`:143`) and takes no exclusion argument (`param` block, `:23-29`). A path-mode
row can still name the completing Plan after the session deletes it: a Plan
the primary commit added or modified since the baseline is read back in at
`:135-138`.

This is a deferred progressive-disclosure finding from the review of the
change that added the shared check. The finding classed the exclusion as
caller logic misplaced outside the script (an exact path filter the script
already implements). That change deferred it instead of fixing it then,
because each earlier "move caller logic into the script" fix had produced new
findings in the next review round. The script and reference land in that
change, which also lands this Plan.

## Design

The author recommends this design, for the executing session's planning to
confirm (`.agents/references/authority-order.md`):

- Add an optional path-mode parameter to `Find-DuplicatePlanCandidates.ps1`
  (recommended name `-CompletingPlan`). Normalize it with
  `ConvertTo-CandidatePath` and remove that key from `$plans` before path mode
  builds its items, so the row is absent whatever its source. Rationale:
  removing the key reuses the existing ordinal dictionary and leaves
  `Get-CandidateItems`'s landing-only filtering unchanged.
- The header comment names the parameter and states that the listed live Plans
  exclude it.
- In `duplicate-plan-check.md` `## Candidates`, replace the caller-side
  exclusion clause with passing the completing `/next-plan` Plan's path
  through the parameter when one is completing, keeping the `claim-results.md`
  link. The existing invocation block shows the added argument.

## Critical files

- `.agents/scripts/Find-DuplicatePlanCandidates.ps1`
- `.agents/references/duplicate-plan-check.md`

## In scope

- `Find-DuplicatePlanCandidates.ps1`: the header comment's path-mode
  description, the `param` block (one optional `Path`-set parameter), and the
  path-mode branch that sets `$result.items` (`:142-146`).
- `duplicate-plan-check.md` `## Candidates`: the invocation block and the
  sentence carrying the completing-Plan exclusion.

## Out of scope

- Landing mode, `Get-CandidateItems`'s `$OwnPlan` handling, and
  `/finalize-changes` step 5.
- `.agents/skills/save-plan/SKILL.md` (it has no completing Plan) and
  `.agents/skills/create-follow-up-plans/references/worker.md` step 1, which
  takes the invocation from the reference.
- `## Duplicate judgment`, the result JSON shape, and any other new script
  argument.

## Acceptance criteria

- Path mode run with `-CompletingPlan` naming a live Plan returns `pass`
  without that Plan's row, and every other row is identical to the run
  without the argument.
- Path mode run with `-CompletingPlan` naming a Plan the primary commit added
  or modified since the baseline also omits that row.
- `Invoke-StaticChecks.ps1 -IncludeUntracked` passes.

## Notes

- Tier 2, trigger: one tool's behavior (a new optional path-mode parameter of
  `Find-DuplicatePlanCandidates.ps1`).
- No determinism/CRC, serialization, `.pack`, replay, wire, affinity,
  threading, shader, build, or live-verification exposure.
