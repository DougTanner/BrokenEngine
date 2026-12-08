# Workflow Incidents

One row per `(Owner, Symptom)` key per `Session branch` for routed friction,
context-efficiency, or isolation findings, and for accepted findings of a full
`/next-plan-review` audit other than governing-scope conformance and solution
minimality. Not recorded: an objectively wrong statement or bug — instruction
text that is untrue or contradicts its owner, or a script or skill breaking its
documented contract. Cost-only findings, even unclear but true wording, are
recorded.

Key: owner plus symptom. Owner is the path of the script, `AGENTS.md`, or
`.agents/references/` file at fault, or the skill directory
(`.agents/skills/<name>`) when a skill's text is. Rows share a symptom when one
fix removes both. Each key holds at most one row per `Session branch`, enforced
by the static-checks `workflow-incidents` row. Evidence: selector, result, cost
or bounding mechanism; no transcript text or path, no absolute path.

Main, reading no code and no row below `## Entries`, records each row with this
script, which adds the row or appends the evidence to its own session's row:

```
pwsh -NoProfile -NonInteractive -File .agents/scripts/Add-WorkflowIncident.ps1 -Owner '<owner>' -Symptom '<symptom>' -Date '<yyyy-MM-dd>' -SessionBranch '<branch>' -Evidence '<evidence>'
```

On `unmatched`, main reruns with one returned symptom verbatim, or with
`-NewSymptom` when none shares a fix with its own.

When the script reports `rowCount` 3 or more, never sooner, main has one
`implementer` run `/create-follow-up-plans` on that key, passing the script's
returned `rows` as the key's rows, which the worker deletes once the Plan is
created, mapped, or rejected.

## Entries

| Owner | Symptom | Date | Session branch | Evidence |
| --- | --- | --- | --- | --- |
