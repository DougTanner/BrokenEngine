<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T22:32:54.401Z","dependsOn":[]} -->
# State the claim-receipt session baseline rule once

## Context

`.agents/skills/next-plan/references/claim-results.md`
`## Session baseline and the sync object` (its opening paragraph) tells the
agent how a `/next-plan` claim result changes the session baseline. The
paragraph mixes two different stores in one sentence: it says the session
baseline "stays unchanged on a result without [`sync`], even a
`claim.session-sync-failed` whose finished session fast-forward already wrote
the primary tip into the baseline in Git worktree config". A reader sees the
baseline both kept and rewritten by the same result.

The two stores are distinct:

- The session baseline the agent acts on is the value kept in the running
  workflow context, defined by `.agents/references/subagent-reporting.md`
  `## Session baseline`, which is the authoritative rule. That section already
  delegates the claim-receipt update to this `claim-results.md` section and
  forbids a second baseline store.
- The Git worktree config write is script mechanics owned by
  `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`: in the carry
  branch's `catch`, when the exception carries `Data['Rebased'] -eq $true`, it
  calls `Set-AgentWorktreeSessionConfig -Baseline $context.PrimaryTip` and then
  returns `claim.session-sync-failed` through `Complete-Claim` before
  `$result.sync` is set. On success it writes the same config and then sets
  `$result.sync` with `to=$context.PrimaryTip`.

A progressive-disclosure review rated this Medium (misplacement: the reference
restates a script's config write inside the workflow receipt rule), and a
coherence review flagged the same sentence Low as self-contradictory. Both
were accepted and left unfixed when review rounds converged.

## Design

Rewrite only the opening paragraph of
`claim-results.md` `## Session baseline and the sync object` so it states the
receipt rule once, in workflow terms:

- after a claim result carrying the `sync` object, set the session baseline to
  that result's `sync.to`;
- after a result without `sync`, including `claim.session-sync-failed`, keep
  the current session baseline.

The author recommends dropping the Git worktree config clause entirely rather
than rewording it: the config write is `Invoke-NextPlanClaim.ps1` mechanics, and
`subagent-reporting.md` `## Session baseline` already owns the baseline's later
use and storage, which the existing closing link to the shared baseline rule
keeps reachable. Keep the `Get-NextPlanContext` provisional-baseline sentence
and that closing link. Rewrap only the edited paragraph at about 80 columns.

## Critical files

- `.agents/skills/next-plan/references/claim-results.md`

## In scope

- The opening paragraph of `claim-results.md`
  `## Session baseline and the sync object` (the paragraph beginning
  "`Get-NextPlanContext`, exported by"), and only that paragraph.

## Out of scope

- Every other paragraph and subsection of `claim-results.md`, including
  `### Reuse, dirty-worktree, fast-forward, and integrity`.
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` and its Git
  worktree config write, and `.agents/scripts/AgentWorktreeSession.psm1`.
- `.agents/references/subagent-reporting.md` `## Session baseline` and
  `.agents/references/session-fork-point-repair.md`.
- Any behavior change to claim results or the `sync` object.

## Risk tier and invariants

Tier 1 — trigger: documentation-only rewrite of one reference paragraph with no
script, result-field, or invariant change. Invariant: `claim-results.md` stays
the owner of the receipt rule (update from `sync.to` when present; keep the
current value when `sync` is absent), as `subagent-reporting.md`
`## Session baseline` delegates it, and that shared section keeps owning the
baseline's later use and storage.

## Acceptance criteria

- The paragraph states the update-from-`sync.to` rule and the keep-on-absent
  rule (naming `claim.session-sync-failed`) once each, and no longer mentions
  Git worktree config.
- The progressive-disclosure and coherence reviews of the change report no
  finding on that paragraph.

## Notes

- The diff is the verification; no build or harness run applies.
