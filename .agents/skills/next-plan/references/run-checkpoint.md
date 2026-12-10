# Run Checkpoint

On Claude and `agy`, one external review covers the run for tooling friction,
context efficiency, and content a subagent could have consumed instead. Codex
runs no live lens and leaves all three concerns to `/next-plan-review` after
landing. [The `/next-plan` steps](../SKILL.md#steps) own the run-level
obligation; this reference owns dispatch, join, and follow-ups.

## Dispatch

On Claude and `agy`, main dispatches one fresh `reviewer` for
`/next-plan-checkpoint-review` through the Codex bridge (the Codex-bridge rule
in [change-workflow.md](../../../references/change-workflow.md)
`### Delegation roles`) with the run-specific inputs that package's
[`## Inputs`](../../next-plan-checkpoint-review/SKILL.md#inputs) names. That
reviewer resolves and measures its own run evidence per that package's
[`references/worker.md`](../../next-plan-checkpoint-review/references/worker.md).
A Codex main dispatches nothing.

For an accepted implementation, main may dispatch the checkpoint once edits,
Review and resolve correctness, and Apply the triggered cleanup settle and only
landing-gate `/compile` builds remain, overlapping them under
[step 9](../SKILL.md#steps)'s once-per-run rule; for other endings in
[claim-results.md](claim-results.md) `## nextAction`, dispatch it
when it applies before claim exit, landing preparation, or stopping. Before
step 10 `Complete-NextPlan.ps1` (when it applies) and `/finalize-changes`
preparation, wait for:

- landing-gate `/compile` builds (including post-build checks or compile-fix
  rounds); and
- if a checkpoint reviewer was dispatched, its handoff, follow-up writes, and
  any review or fix work the step script emits (`## Follow-up routing`).

Once that join, step 10 (when it applies), later pre-preparation checkpoint
writes, and fix rounds finish mutating the worktree, obtain the landing
`Invoke-StaticChecks.ps1` `PASS` from a run after that last write before
`/finalize-changes` preparation, so both sets of edits ride the same landing.

## Measurement states

The table below maps each measurement state to the reviewer's summary line.

| Measurement state | Reviewer summary line |
| --- | --- |
| `pass` envelope | `pass` |
| `needs-review` envelope, untruncated | `needs-review` |
| post-projection envelope error (`<code>`), or missing/malformed `context-envelope` after `checkpoint-span` (`measure.failed`) | `skipped (<code>)` |
| `breachRowsTruncated: true` envelope | `skipped (breach-rows-truncated)` |
| unresolvable/unreadable transcript, or `Get-TranscriptProjection.ps1` failure (non-zero exit or absent `checkpoint-span`) | `none (BLOCKED handoff)` — whole-review `BLOCKED`, no summary block |
| Codex main session | none — no reviewer is dispatched and no lens runs |

Untruncated `needs-review` runs context-efficiency. The two `skipped` rows skip
only context-efficiency while friction and isolation run. The `BLOCKED` row runs
no lens and routes as a `transcript-unavailable` friction incident through
`## Follow-up routing`.
[`## Handoff`](../../next-plan-checkpoint-review/SKILL.md#handoff) owns the
exact summary output for non-`BLOCKED` states.

## Follow-up routing

Main records each accepted finding under
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents/` through the script
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` names; a finding
that file exempts keeps the Leftovers rule of the Verify the acceptance table
step in [change-workflow.md](../../../references/change-workflow.md). When the
checkpoint returns `BLOCKED` (no findings and no `checkpoint-span`), main
records a `transcript-unavailable` friction incident the same way from the
handoff's `Residuals` before step 9 completes, under the same `entryCount`
`/create-follow-up-plans` and final-check rules. That file's
`/create-follow-up-plans` dispatch routes the key as a tooling-friction proposal
with the provenance block sourced per
[follow-up-provenance.md](follow-up-provenance.md); checkpoint-authored Plans
follow the step-script rerun rule of Review and resolve correctness in
`change-workflow.md` and `## Dispatch` above for the final
`Invoke-StaticChecks.ps1` order. An `active-change-blocker` finding is never
recorded: it returns to the current change as a blocker.

[claim-results.md](claim-results.md) `## nextAction` owns the authoritative
claim disposition and whether a landing is followup-only.

Friction arriving after the `checkpoint-span` `end` line emitted by
[`Get-TranscriptProjection.ps1`](../../next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1)
— including a concurrent build result arriving between bridge prompt write and
launch or after launch, claim exit, and `/finalize-changes` itself — follows
this rule: record it before `/finalize-changes` preparation to ride the same
landing, or land it at a later gate if observed after preparation. On deferral,
or when `checkpoint-followup-gate` runs without a claim, the checkpoint's
incident entries and Plans are themselves the landed content and the landing
gate applies to them.
