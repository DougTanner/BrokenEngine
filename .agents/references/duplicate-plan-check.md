# Duplicate Plan Check

## Candidates

From the session worktree root, pass the paths the Plan's `## Critical files`
and `## In scope` name, or will name, omitting `-Path` when there are none:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '.agents/scripts/Find-DuplicatePlanCandidates.ps1' -Path '<path>','...' -CompletingPlan '<completing Plan path>'"
```

The script's header comment owns its arguments and result contract; when a run
fails, stop and report its `message`. Search every listed item by symbols,
paths, root-cause terms, outcome, and `## Coordination`, and judge each item
with non-empty `sharedPaths` and each match. Pass `-CompletingPlan` only for a
completing `/next-plan` Plan
([`claim-results.md`](../skills/next-plan/references/claim-results.md#claim-exit-result-fields)).

## Duplicate judgment

Judge a `primary` item on its version at `primaryCommit`
(`git show <primaryCommit>:<plan>`) beside any checkout copy. A decision both
versions support proceeds as it stands. Before editing a `primary` item's Plan,
recording a mapping only its primary version supports, or using a `/save-plan`
trim or prerequisite only that version supports, take a session sync
(`Repair-SessionForkPoint.ps1 -Advance`,
[`session-fork-point-repair.md`](session-fork-point-repair.md)) and rerun the
check.

Whether a candidate is a duplicate is the judging agent's call: a live Plan that
solves the same problem as the proposal or should be merged with it. The same
problem usually means the same root cause and implementation boundary;
for an investigation portion (`Documents/Plans/AGENTS.md` `## Plan files`) or a
tooling-friction proposal, the same symptom (for tooling-friction, the incident
key), rejecting re-observed duplicates; for a verified back-out without a known
root cause, the same affected paths and deferred capability. A shared path alone
never makes a duplicate.

Never edit a candidate the brief names as claimed by another session. File what
it lacks as a new Plan that holds only that and names the candidate in
`dependsOn`. A Plan filed this way is not a duplicate of that candidate. Nor is
a Plan filed under `.agents/skills/steer/SKILL.md` `### A child's feedback` a
duplicate of a candidate, claimed or not, that it names in `dependsOn` when it
holds only what that candidate lacks.
