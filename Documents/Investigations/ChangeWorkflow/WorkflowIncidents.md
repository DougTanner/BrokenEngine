# Workflow Incidents

One JSON entry file per `(Owner, Symptom)` key per `Session branch` — stored
under `Documents/Investigations/ChangeWorkflow/WorkflowIncidents/` by default
(engine, Change Workflow, and tracked `Projects/` directories), or under
`Projects/<Project>/Documents/Investigations/ChangeWorkflow/WorkflowIncidents/`
when `Owner` targets a nested private project repository under
`Projects/<Project>/` — for routed friction, context-efficiency, or isolation
findings, and for accepted findings of a full `/next-plan-review` audit other
than governing-scope conformance and solution minimality. Not recorded: an
objectively wrong statement or bug — instruction text that is untrue or
contradicts its owner, or a script or skill breaking its documented contract.
Cost-only findings, even unclear but true wording, are recorded.

Key: owner plus symptom. Owner is the path of the script, `AGENTS.md`, or
`.agents/references/` file at fault, or the skill directory
(`.agents/skills/<name>`) when a skill's text is. Entries share a symptom when
one fix removes both. Each key holds at most one entry file per
`Session branch`, enforced by the static-checks `workflow-incidents` row.
Evidence: selector, result, cost or bounding mechanism; no transcript text or
path, no absolute path. For public engine entries, strip all private project
names, paths, and skills from `-Symptom` and `-Evidence`.

Main, reading no code and no entry file under `WorkflowIncidents/`, records each
entry with this script, which routes by `Owner` and writes or appends to this
session's entry file:

```
pwsh -NoProfile -NonInteractive -File .agents/scripts/Add-WorkflowIncident.ps1 -Owner '<owner>' -Symptom '<symptom>' -Date '<yyyy-MM-dd>' -SessionBranch '<branch>' -Evidence '<evidence>'
```

On `unmatched`, main reruns with one returned symptom verbatim, or with
`-NewSymptom` when none shares a fix with its own.

When the script reports `entryCount` 3 or more, never sooner, main has one
`implementer` run `/create-follow-up-plans` on that key (filing private-project
keys under `Projects/<Project>/Documents/Plans/`), passing the script's
returned `entries` (including each entry's `path`), which the worker deletes by
exact literal path once the Plan is created, mapped, or rejected.
