<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-28T18:01:13.060Z","dependsOn":[]} -->
# Route a caught-up path's client/server guard against the session baseline

## Context

Each review round after the first reads the change since the previous round's
snapshot: the session-change inventory runs with `-Since <snapshot>`, and every
diff, and routing's baseline-side text, starts at that since commit
(`.agents/scripts/SessionChangeInventory.psm1:1434-1436`, which sets
`$script:BaselineSha` to the since commit). A session catch-up between rounds
(the step script's sync row, `.agents/scripts/Repair-SessionForkPoint.ps1
-Advance`) can move the session baseline under a session path. For such a path,
`Get-InventorySideEntry` (`SessionChangeInventory.psm1:1141-1199`) removes it
from the since commit's own paths when its bytes at the new session baseline
differ from those at the since commit's recorded baseline (line 1188), and
re-adds it from the session-baseline diff (lines 1190-1196), so the round
reviews it even when the session's own bytes did not change.

Gap, an accepted Critical review finding the landing session deferred at the
user's direction: that re-added entry is routed against the wrong baseline.

- `Get-RoutingTrigger` (`SessionChangeInventory.psm1:356-419`) flags a
  modified C++ file for `/update-vcxproj` when its whole-file client/server
  guard differs between the baseline side and the current side (lines
  384-390). The baseline side is read by `Get-InventorySideText $false`
  (lines 324-345), which reads `$script:BaselineSha`, the since commit.
- Reproduced by an in-memory probe in the landing session's adversarial
  review: a session C++ file guarded `BT_CLIENT` is in the previous round's
  snapshot; primary moves the file to `BT_SERVER` and updates its project
  entries; the catch-up conflicts and the session keeps its reviewed
  `BT_CLIENT` bytes. The fallback keeps the file (`repoCodeReview` true), but
  both guard reads return `BT_CLIENT`, so `updateVcxproj` is false and the
  step script omits the `/update-vcxproj` row
  (`.agents/scripts/Get-ChangeWorkflowSteps.ps1:402`) and the landing
  acceptance skeleton its `/update-vcxproj` row
  (`SessionChangeInventory.psm1:31-39`). The file's guard now disagrees with
  the project membership primary set, and nothing reconciles it.

Root cause: for an entry the moved-baseline fallback adds, the entry's own
diff base is the session baseline, but routing reads the since commit as the
baseline side.

The change that added the catch-up landed without its review rounds ending on
a clean round, so this Plan's own review rounds are the first to cover this
fix together with that landed code.

## Design

Recommended (the author's choice, rationale: the entry already records which
diff produced it, so routing needs only that base): an entry the fallback adds
at `Get-InventorySideEntry` lines 1190-1196 carries the side's session
baseline as its baseline revision, and `Get-RoutingTrigger`'s guard
comparison reads the baseline-side text at that revision for such an entry,
and at `$script:BaselineSha` for every other entry. The same applies to the
Coretide side, which runs `Get-InventorySideEntry` through the same code
(`SessionChangeInventory.psm1:1486`) and reads Coretide paths in the clone
(`Get-InventorySideText`, lines 328-332).

Add a scenario to `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
reproducing the probe above (closed round, primary flips a session C++ file's
whole-file guard, catch-up, session keeps its bytes) and asserting that the
next default run prints the `/update-vcxproj` row naming that path with reason
`guard`.

Exposure: affinity routing and the `/update-vcxproj` landing acceptance row;
no C++ edit, and no determinism, `.pack`, wire, replay, or live-verification
exposure.

Change Workflow tier: Tier 2 — the trigger is scoped behavior of one tool: the
inventory's routing for one class of entry, with no format or trust change.

## Critical files

- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`

## In scope

- `Get-InventorySideEntry`: marking the entries the moved-baseline fallback
  adds with their baseline revision.
- `Get-RoutingTrigger` and, only as the marking needs, `Get-InventorySideText`:
  reading the baseline side of a marked entry at that revision.
- One new case in `SessionSync.ps1`.

## Out of scope

- Which paths a `-Since` run keeps (`Get-InventorySideEntry`'s selection
  rules), the comment-text-only rule, and membership candidates from added,
  deleted, renamed, or type-changed entries.
- `/update-vcxproj` itself and project files.
- Behavior the landing session recorded as the user's choice, which stays:
  review is owed for a session file whose primary-side version changed during
  a catch-up even when the session's bytes did not, and not for files only
  primary changed.

## Acceptance criteria

- In the scenario above, the default run after the catch-up prints the
  `/update-vcxproj` row with the flipped path and reason `guard`, for an
  engine path and for a Coretide path.
- Every existing `SessionSync.ps1` case and the other review-round scenarios
  still pass.
- The static-checks runner passes for the changed files.

## Notes

- The line numbers above are the code as the catch-up change landed it.
