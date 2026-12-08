<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:11.192Z","dependsOn":[],"tier":2} -->
# Fix `Get-ChangeWorkflowSteps.ps1` and `SessionChangeInventory.psm1` Review-Loop Friction

## Context

Audited workflow incidents in `Get-ChangeWorkflowSteps.ps1` and
`SessionChangeInventory.psm1` show five recurring review-loop friction defects
in current source:

1. **Repeated diagnosis prerequisite on default run**:
   `.agents/scripts/Get-ChangeWorkflowSteps.ps1:364-367` (`Get-DiagnosisRow`)
   and `:638-643` always re-emit `/external-diagnose-bug` as a `-StartRound`
   prerequisite while `$state.DiagnosisKeys` is non-empty, even after diagnosis
   already ran and drove the fixes. Unlike `user escalation` (`:361`), which
   carries a trigger-scoped skip clause, the diagnosis row omits any skip
   condition or post-snapshot edit check.
2. **Edit-interleaved harness checks assigned to read-only `runner`**:
   `.agents/scripts/Get-ChangeWorkflowSteps.ps1:541-548` (`$runnerScope`) and
   `:634` assign every non-deferred `/agent-harness` check on the execution card
   to `runner`, without excluding edit-interleaved checks (temporary edits and
   rebuilds) that route to `implementer` per `/compile` `## Purpose`.
3. **Case-sensitive `-CloseRound -Results` severity parsing**:
   `.agents/scripts/Get-ChangeWorkflowSteps.ps1:411` checks
   `$value -cnotin @('none', 'Low', 'Medium', 'High', 'Critical')`, rejecting
   lowercase severity names such as `low` or `high`.
4. **Omitted inline static-check reuse condition**:
   `.agents/scripts/Get-ChangeWorkflowSteps.ps1:620` sets `$staticChecksScope`
   without the inline reuse/skip condition that `Get-DoneLines` already carries
   at `:315`, causing unnecessary reruns of `Invoke-StaticChecks.ps1`.
5. **Comment-only C++ edits triggering `/repo-code-review`**:
   `.agents/scripts/SessionChangeInventory.psm1:1559-1568`
   (`Test-InventoryCommentOnlyChange`) rejects any edit where
   `$beforeTokens.Count -ne $afterTokens.Count`. Because comments are included
   in the token stream, adding or removing a comment fails the count check and
   triggers a full `/repo-code-review`.

## Design

Recommended approach (smallest targeted fixes inside the two owning scripts):

- In `.agents/scripts/Get-ChangeWorkflowSteps.ps1`:
  - In `Get-DiagnosisRow` (`:364-367`) and/or default-run emission (`:638-643`),
    either omit `$diagnosisRow` on default runs when working-tree edits have
    moved past `$state.Last.Snapshot` or add a trigger-scoped skip clause
    matching `user escalation` (`:361`) so an already-completed diagnosis for
    the current trigger count is not re-dispatched before `-StartRound`.
  - In `$runnerScope` (`:541-548`), exclude edit-interleaved checks from the
    read-only `runner` scope and note that checks interleaving temporary edits
    or rebuilds route to `implementer` per `/compile` `## Purpose`.
  - At `:411`, match `-CloseRound -Results` severity values case-insensitively
    and canonicalize them to `none|Low|Medium|High|Critical` before storing in
    `$parsed[$key]`.
  - At `:620`, include `:315`'s inline reuse/skip condition in
    `$staticChecksScope` when a passing `Invoke-StaticChecks.ps1` run at the
    current baseline already covers the current working tree.
- In `.agents/scripts/SessionChangeInventory.psm1`:
  - Update `Test-InventoryCommentOnlyChange` (`:1548-1570`) to compare the
    non-comment tokens (preserving token-boundary separation where comments
    stood, so removing a block comment cannot merge adjacent tokens such as
    `a/*c*/b` into `ab` or change line-splice safety) so adding or deleting
    comments in C++ or GLSL files classifies as comment-only.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/SessionChangeInventory.psm1`

## In scope

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`: `Get-DiagnosisRow`
  (`:356-368`), `-CloseRound -Results` severity parsing (`:406-415`),
  `$runnerScope` (`:541-548`), `$staticChecksScope` (`:620`), and default-run
  diagnosis row handling (`:638-643`).
- `.agents/scripts/SessionChangeInventory.psm1`:
  `Test-InventoryCommentOnlyChange` (`:1548-1570`).

## Out of scope

- Changing review-round convergence thresholds (`$escalationTrigger` or
  trigger-counting rules in `SessionChangeInventory.psm1`).
- Changing `/agent-harness`, `/compile`, or `/repo-code-review` skill prose
  unless a direct contract contradiction is uncovered.
- Adding unit tests or modifying C++ code.

## Risk tier and invariants

Tier 2 — scoped tool behavior (`.agents/references/risk-tiers.md`). No C++
determinism/CRC, wire, serialization, save/replay, threading, trust-boundary,
or build/bootstrap-coordination surfaces are touched.

Invariants to preserve:

- `Test-InventoryCommentOnlyChange` must never classify a token-merging or
  preprocessor-line-splice change as comment-only (false negative on
  `/repo-code-review` is worse than a false positive).
- `-CloseRound` must continue recording canonical severity casing in review
  round metadata so downstream readers see unchanged values.

## Acceptance criteria

- On a default run after a diagnosis trigger has already run and produced
  working-tree edits, `Get-ChangeWorkflowSteps.ps1` does not force a duplicate
  `/external-diagnose-bug` dispatch before `-StartRound`.
- `$runnerScope` excludes edit-interleaved checks and routes them to
  `implementer` per `/compile` `## Purpose`.
- `Get-ChangeWorkflowSteps.ps1 -CloseRound -Results` accepts lowercase
  severity names (e.g., `low`, `high`, `none`) and records canonical casing.
- `$staticChecksScope` carries the inline reuse/skip condition matching
  `Get-DoneLines`.
- Adding or deleting a standalone C++ `//` or `/* */` comment classifies as
  comment-only in `Test-InventoryCommentOnlyChange`, while removing a comment
  that merges adjacent tokens (e.g., `a/*c*/b` -> `ab`) still returns `$false`.
- `Invoke-StaticChecks.ps1` passes all triggered rows on the edited tree.

## Notes

- Consolidated from five audited workflow-incident keys (10 rows total)
  targeting `Get-ChangeWorkflowSteps.ps1` and `SessionChangeInventory.psm1`.
