<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:37:50.806Z","dependsOn":[],"tier":2} -->
# Preserve Deliberate WorkflowIncidents.md Row Deletions Across Landing Rebases

## Context

`.gitattributes:39` configures
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md merge=union` so
concurrent sessions appending rows do not conflict on rebase. However,
`merge=union` cannot distinguish an append conflict from a deliberate row
deletion when a session absorbs an incident key into a follow-up Plan and
deletes its rows while primary appends new rows nearby:

- Recorded incident (2026-12-06,
  `claude/98cfa112-29de-41d3-92fc-d5900cbafcd6`): during landing recovery
  preparation, `git rebase` onto primary tip `e1d4041` exited 0 with no
  conflict, yet `merge=union` silently resurrected two rows the session had
  deleted alongside primary-added rows.
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1:607-610`
  and `:986-996` (`Invoke-FinalizeVerifiedRebase` / `rebase.patch-not-identical`)
  detected that the pre-rebase and post-rebase patches differed by those two
  resurrected rows, forcing a meaning-change handoff, a re-removal implementer
  dispatch, and an extra review round.

## Design

The author recommends investigating and fixing the merge behavior across
`.gitattributes` and `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
(plus its rebase helper module if `Invoke-FinalizeVerifiedRebase` lives there):

1. Remove `merge=union` from
   `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` in
   `.gitattributes:39` (keeping `merge=union` on `RefactorCandidates.md`, which
   is append-only), or replace it with a deterministic line-level reconciliation
   path during landing rebase.
2. Because removing `merge=union` makes concurrent appends at the end of
   `WorkflowIncidents.md` produce a normal Git merge conflict on rebase, evaluate
   whether `Invoke-FinalizeLanding.ps1` (or the landing rebase helper) should
   auto-reconcile `WorkflowIncidents.md` conflicts cleanly — keeping primary's
   appended rows, applying the session's appended rows, and preserving the
   session's deliberate deletions — while still failing closed on any
   unexpected overlap (such as both sides modifying the same row).
3. Verify that `Invoke-FinalizeVerifiedRebase`'s patch-identity check accepts
   the cleanly reconciled rebase when no non-log semantics changed, and rejects
   any silent resurrection.

Rationale: removing `merge=union` eliminates silent row resurrection at the
source, and a small deterministic table-row merge for `WorkflowIncidents.md`
preserves conflict-free concurrent appends without losing deliberate deletions.

## Critical files

- `.gitattributes`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`

## In scope

- Updating `.gitattributes:37-39` for `WorkflowIncidents.md`.
- Updating `Invoke-FinalizeLanding.ps1` (and any rebase helper function it
  calls in `.agents/skills/finalize-changes/scripts/`) so concurrent
  `WorkflowIncidents.md` appends and deliberate row deletions reconcile without
  resurrecting deleted rows.
- Updating `.agents/skills/finalize-changes/` documentation if the rebase
  behavior contract changes.

## Out of scope

- Changing `RefactorCandidates.md`'s `merge=union` attribute.
- Changing `Add-WorkflowIncident.ps1` row schema or `WorkflowIncidents.md`
  column format.
- Changing unrelated landing-lock, claim-exit, or primary-advance logic.

## Risk tier and invariants

- **Tier 2** (scoped tool behavior in `.gitattributes` and
  `.agents/skills/finalize-changes/scripts/`).
- No C++, determinism/CRC, serialization, wire, or build/bootstrap coordination
  changes.
- Landing verification must never silently drop primary-added rows or silently
  resurrect session-deleted rows.
- `.ps1` / `.psm1` files must remain UTF-8 without BOM.

## Acceptance criteria

- In a disposable Git test repo simulating a session commit that deletes two
  `WorkflowIncidents.md` rows while primary appends a new row at the bottom of
  `## Entries`, rebasing/landing preserves the primary-added row and keeps the
  two session-deleted rows deleted.
- In a disposable Git test repo simulating two concurrent sessions that each
  append a distinct row to `## Entries`, rebasing/landing retains both appended
  rows without manual recovery.
- The static-checks runner, invoked per `.agents/references/change-workflow.md`
  (Run targeted pre-review checks), passes every triggered row.

## Notes

- Inspect where `Invoke-FinalizeVerifiedRebase` is defined before editing so
  all rebase call sites (both main landing and recovery preparation) stay
  consistent.
