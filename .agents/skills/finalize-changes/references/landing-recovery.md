# Landing Recovery

Confirmation binds the reviewed diff, not commit hashes. A clean byte-identical
post-confirmation rebase lands with no re-asking, re-review, or rebuild unless
landing refuses it, and `worker.md` `## Recovery` routes each refusal. For
`plans.outdated-dependency`, dispatch a fresh preparation worker under that
code's bullet. For `plans.claimed-by-peer`, another session on this computer is
working on a Plan this landing rewrites. When the edit asks for new work, have
the skill that made it, with the claimed Plan named in its brief, restore that
Plan and its support folder to their session baseline content and file the work
as a new Plan by
[`duplicate-plan-check.md`](../../../references/duplicate-plan-check.md)
`## Duplicate judgment`, then dispatch fresh preparation from step 1 with the
new landing set. Keep any other edit, such as a citation rewrite a completing
Plan needs, with the Plan claim: report the holder to the user and stop, and
prepare the landing again once the holder's claim has ended. When the holder
also waits on this session's claim, ask the user which session lands first; on
that instruction the other one releases its claim, keeping its work, by
[`claim-exceptions.md`](../../next-plan/references/claim-exceptions.md)
`## Deferral`. For the `review-round` `disposition`, after
`Invoke-FinalizeLanding.ps1` dispatch one entering at step 4 first so it
reproduces the rebase and returns the changed bytes; after
`Invoke-FinalizePrivateProject.ps1 -Land`, follow its private-project bullet.
Main then reruns the step script so a round covers them (a `/sweep` run:
[`/sweep`](../../sweep/SKILL.md) step 11) before redispatching fresh
preparation to regenerate the applicable step-3 acceptance table and receipts
and land. Pre-summary rebuilds belong to `worker.md` step 5. After that
build, main adds every `builder` `Changed files` path since that meaning-change
handoff ([`/compile`](../../compile/SKILL.md) `## Handoff`) and passes
`-RequireExportOutputsRewritten` (`scripts.md` `## Invocation`) on every later
preparation brief (including after `rebase.conflicted`); only a direct user
instruction under `SKILL.md` `## Inputs` clears it. On a
`Get-CompileRewrittenPaths.ps1` residual or
`candidate.export-output-not-regenerated` block, keep the switch, attempt
bounded build/evidence recovery, and rerun preparation with it; stop if it
still refuses. Under standing confirmation, recovery without a code-meaning
change follows [`worker.md`](worker.md#steps) step 6 and
[`## Recovery`](worker.md#recovery) for `v2` receipt eligibility and the
launch/summary routing in
[`SKILL.md`](../SKILL.md#landing-confirmation). On a genuine code-meaning
change (non-`dependsOn` conflict, export rebuild, fix round,
`history.source-changed` edit, or standalone Plan rejection drift),
[`worker.md`](worker.md#recovery) triggers decide reviews/builds; byte drift
alone files no follow-up Plan, while any remaining non-blocking user-check or
user-judgment item files one via `/create-follow-up-plans` before preparation
(ordinary residuals follow the Verify the acceptance table step's Leftovers
rule; a Plan alone never re-triggers unrelated reviews/builds); then rerun
preparation and the routing in `SKILL.md` `### Landing confirmation` (or
separate confirmation for standalone Plan rejection).
