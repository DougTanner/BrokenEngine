<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T16:38:17.574Z","dependsOn":[]} -->
# Fix: `.agents/skills/plan-alternatives` — empty-axis handoff repeats candidate-zero mechanism and supporting search inventory

## Context

Three distinct session branches received verbose empty-axis `/plan-alternatives`
`researcher` handoffs that restated candidate zero's mechanism and listed a
supporting search inventory instead of returning only the empty-axis verdict,
the decisive constraint that ruled out the axis, and its source citation:

- 2026-12-04, `agy/202f7888-cac4-4f46-bc90-edb7f649c0a6`, selector:
  `invoke_subagent` `/plan-alternatives` Reuse axis; observed: empty-axis
  delivery repeated candidate-zero mechanism and search inventory; bounding:
  return empty-axis reason and settling source selectors.
- 2026-12-05, `agy/02e1138b-6ff8-4bf5-b2de-4f0beb4e10bd`, selector:
  `invoke_subagent` `/plan-alternatives` Reuse axis; observed: 3,252 chars
  repeating four-tap mechanism; bounding: return empty-axis verdict, reuse
  constraint, and shader citations under `Evidence`.
- 2026-12-05, `agy/b4104aa2-fc3f-41d9-9931-f781b2e50706`, selector:
  `invoke_subagent` `/plan-alternatives` Reuse axis; observed: repeated
  candidate-zero mechanism and search inventory; bounding: return empty-axis
  verdict, reuse constraint, and source citation.

In the current tree, `.agents/skills/plan-alternatives/SKILL.md:56-72`
(`## Handoff`) states that `"no viable candidate on this axis"` sets every row
below `Mechanism` to `none` and asks for "the reason no candidate exists" in
`Mechanism` and "one check/result per key fact" in `Decisive checks`, while
`.agents/skills/plan-alternatives/references/worker.md:30-45` does not
constrain empty-axis handoffs to omit candidate zero's mechanism and negative
search inventories.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: 931c66cc-e118-48e8-9079-30a9646c0972
- Worktree/branch UUID: b4104aa2-fc3f-41d9-9931-f781b2e50706
- Session branch: agy/b4104aa2-fc3f-41d9-9931-f781b2e50706
- Worktree: `.agy\worktrees\BrokenEngine\b4104aa2-fc3f-41d9-9931-f781b2e50706`
- Landing ref: `agy/b4104aa2-fc3f-41d9-9931-f781b2e50706`
  The review ref the invoker passes to `/next-plan-review` resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- Documents/Plans/ChangeWorkflow/BoundEmptyAxisPlanAlternativesHandoff.md`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: `agy` review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below so an empty-axis `/plan-alternatives` handoff carries only the
empty-axis verdict, the single decisive constraint ruling out the axis, and
the settling source citation(s) under `Evidence`, without restating candidate
zero's mechanism or listing a search inventory. If root-causing shows the fix
lies outside that boundary, surface it for re-planning instead of expanding
scope.

## Critical files

- `.agents/skills/plan-alternatives/SKILL.md`
- `.agents/skills/plan-alternatives/references/worker.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/skills/plan-alternatives/SKILL.md` (`## Handoff`)
  - `.agents/skills/plan-alternatives/references/worker.md` (`## Steps` steps
    4-5 and `## Rules`)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo
- Non-empty candidate handoff fields or `/plan-alternatives` trigger rules

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior in `.agents/skills/plan-alternatives/`);
escalate if the fix reaches build/bootstrap coordination. Never embed
transcript paths or home paths. Preserve blindness against the drafted plan
and the existing handoff contract for non-empty candidates.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  an empty-axis `/plan-alternatives` handoff specification restricts output to
  the empty-axis verdict, the decisive constraint that rules out the axis, and
  settling `Evidence` citations, explicitly excluding candidate-zero restatement
  and supporting search inventories
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- No harness, determinism, serialization, or build exposure; skill handoff
  instructions only.
