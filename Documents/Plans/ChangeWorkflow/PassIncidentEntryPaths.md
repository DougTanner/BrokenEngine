<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T14:54:16.292Z","dependsOn":[],"tier":2} -->
# Pass incident entries to the follow-up worker by path

## Context

`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md:35-39` tells main
what to hand the `/create-follow-up-plans` worker when an incident key reaches
its third entry: "passing the script's returned `entries` (including each
entry's `path`)". Followed as written, main copies every field of every entry
into the brief.

Those fields are already in files the worker can open:

- `.agents/scripts/Add-WorkflowIncident.ps1` returns each entry as `path`,
  `owner`, `symptom`, `date`, `sessionBranch`, and `evidence` (header comment and
  the final `$entryObjects` loop). All but `path` are the fields of the JSON file
  at that path, which `Write-IncidentEntryFile` writes before the script reports
  its result.
- `.agents/references/subagent-reporting.md` `## Task brief` says to cite each
  readable source by path, never to repeat values a cited source holds, and to
  pass evidence inline only when no readable file holds it.

The two texts contradict each other. This Plan trusts `## Task brief`, the
owner of the brief rules. The cost of the current text is main-session output
that repeats at least three evidence texts, and copies that can differ from the
entry files.

The worker loses nothing.
`.agents/skills/create-follow-up-plans/references/worker.md` `## Rules`
recognizes a tooling-friction proposal by the entries of one key arriving under
the `WorkflowIncidents/` directory, takes owner, symptom, and evidence from the
entries, and deletes the files by path; paths supply all of that.

## Design

Recommended: in the last paragraph of `WorkflowIncidents.md`, replace the words
"the script's returned `entries` (including each entry's `path`), which the
worker deletes by exact literal path" with words that have main pass only the
`path` of each returned entry, and have the worker read those files and then
delete them by exact literal path. For example:

```markdown
When the script reports `entryCount` 3 or more, never sooner, main has one
`implementer` run `/create-follow-up-plans` on that key (filing private-project
keys under `Projects/<Project>/Documents/Plans/`), passing only the `path` of
each of the script's returned `entries`; the worker reads those files and
deletes them by exact literal path once the Plan is created, mapped, or
rejected.
```

This fixes the one sentence that causes the copying. Repeating the citation rule
there is not recommended, because `## Task brief` already owns it.

## Critical files

- `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`

## In scope

- The last paragraph of
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`, which starts
  "When the script reports `entryCount` 3 or more": what main passes to the
  worker.

## Out of scope

- `.agents/scripts/Add-WorkflowIncident.ps1`, including the fields its result
  returns.
- `.agents/references/subagent-reporting.md` `## Task brief`, whose rule is
  already correct.
- `.agents/skills/create-follow-up-plans/`, whose worker rules already work with
  paths.
- The rest of `WorkflowIncidents.md`: which findings are recorded, the key, the
  script invocation, and the three-entry threshold.
- The incident entry files.

## Risk tier and invariants

Tier 2: an edit to workflow instructions that changes what main puts in a brief,
so it is not a pure rewording. No script, build, landing, or engine surface
changes.

- The worker still receives the path of every entry of the key, for engine and
  private-project keys.
- The worker still deletes the entries by exact literal path, and only once the
  Plan is created, mapped, or rejected.
- Main still opens no entry file.

## Acceptance criteria

- The edited paragraph has main pass each entry's `path` and no other entry
  field, and agrees with `## Task brief`.
- Every input the worker's rules take from an incident entry (owner, symptom,
  evidence, date, session branch) is a field of the JSON file at the passed path.
- The static-checks runner, invoked as the Run targeted pre-review checks step in
  `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The contradiction was found by reading the two texts, not from a recorded
incident, so there is no session to review.
