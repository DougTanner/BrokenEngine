<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T17:47:09.575Z","dependsOn":[]} -->
# Fix: `.agents/skills/external-diagnose-bug` — handoff repeats probe results across diagnosis fields

## Context

Three sessions recorded the same friction —
`.agents/skills/external-diagnose-bug` handoffs repeating probe results across
diagnosis fields (the first two rows retired from
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` used the
narrower key "handoff exceeds shared character cap by repeating failed probes
across sections" because both breached the 4,000-character shared cap; the
third repeated `ADV006` probe results across diagnosis fields at 3,758
characters):

- 2026-11-22, `agy/4004df43-5824-4718-822f-007c9e5d0963`:
  `/external-diagnose-bug` CR002 and CR003 handoff exceeded the 4,000-char cap
  at 5,432 chars by repeating failed probes across sections; the recorded
  bounding was to list each probe once under `Reproducing signal` and cite a
  receipt for prior findings.
- 2026-11-29, `claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1`:
  `/external-diagnose-bug` handoff for a claimed Plan's investigation portion
  exceeded the 4,000-char cap at 4,980 chars with eight run timings and job
  counts inline and repeated under `Hypotheses ruled out`; the recorded
  bounding was to keep the slow-run comparison and missing trace inline and
  cite saved evidence sections for per-run figures.
- 2026-12-03, `agy/5f8face1-68e0-4f59-a33d-f34336ffcacd`:
  `/external-diagnose-bug` `ADV006` handoff (for the staged-write watcher
  cutoff interleaving in `.agents/scripts/Test-InvokeStaticChecks.ps1`) stayed
  under the 4,000-char cap at 3,758 chars (from `Status` through its closing
  fence) while repeating all three probe outputs across diagnosis fields:
  (1) the polling-loop reproducer with both notifications queued between the
  queue reads and the cutoff check returned
  `RED_RERUN: captured=0,0 queued=1,1 cutoff_elapsed=True` and appeared four
  times (`Decisive checks`, `Diagnosis evidence`, `Reproducing signal`, and
  `Hypotheses ruled out`; Round 3 adversarial review separately rendered that
  symptom as `captured=0,0, queued=1,1, cutoffElapsed=True`); (2) the
  `FileSystemWatcher` unregister-preservation probe returned
  `AFTER_UNREGISTER: created=1 deleted=1` and appeared three times (`Decisive
  checks`, `Diagnosis evidence`, and `Hypotheses ruled out`); and (3) the
  post-unregister final-read fix probe returned
  `FIX_CHECK: captured=1,1 leaked=0` and appeared twice (`Decisive checks` and
  `Diagnosis evidence`). The recorded bounding was to record each probe result
  once and cite that field and finding IDs from other diagnosis fields.

In the current tree, `.agents/skills/external-diagnose-bug/SKILL.md:39-80`
(`## Handoff`) defines `Diagnosis evidence`, `Reproducing signal`, and
`Hypotheses ruled out` alongside the shared `Decisive checks` and `Evidence`
fields, and `.agents/skills/external-diagnose-bug/references/worker.md:108-146`
(`### Confirm and hand off`) directs step 22 to return that form. Neither file
states that each probe result is recorded once — the reproducing probe's exact
command or inspection and red result once inline in `Reproducing signal`, and
each other retained probe result once in its owning field (with bulk per-run
data in saved evidence cited by selector) — and cited rather than repeated
across `Decisive checks`, `Diagnosis evidence`, `Reproducing signal`, and
`Hypotheses ruled out`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 0090c6cc-fa27-4cb1-86f9-edc55381af3b
- Worktree/branch UUID: 5f8face1-68e0-4f59-a33d-f34336ffcacd
- Session branch: agy/5f8face1-68e0-4f59-a33d-f34336ffcacd
- Worktree: .agy\worktrees\BrokenEngine\5f8face1-68e0-4f59-a33d-f34336ffcacd
- Landing ref: agy/5f8face1-68e0-4f59-a33d-f34336ffcacd, which survives exactly
  as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review: the recording session
  is the observing session, and worktree reuse moves its branch past its
  landing, so the invoker never reviews the ref itself: it resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Codex discovery requires a registered worktree, and Claude or agy review
  requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, passing the
review ref the provenance block above defines, the incident key
"`.agents/skills/external-diagnose-bug` — handoff repeats probe results across
diagnosis fields" from `## Context` as the one recorded friction, the recorded
client (`agy`), and the recorded conversation session ID. Then make the
smallest fix inside the `## In scope` boundary below. If root-causing shows the
fix lies outside that boundary, surface it for re-planning instead of expanding
scope.

## Critical files

- `.agents/skills/external-diagnose-bug/SKILL.md`
- `.agents/skills/external-diagnose-bug/references/worker.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/external-diagnose-bug/SKILL.md` (`## Handoff`) and
  `.agents/skills/external-diagnose-bug/references/worker.md`
  (`### Confirm and hand off` and `## Rules`)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — `/external-diagnose-bug` handoff
contract); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. No C++, shader, determinism/CRC,
serialization, wire, build, or live `/agent-harness` exposure.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  using the tracked `ADV006` three-probe evidence in `## Context` as the
  failing reference, a `/external-diagnose-bug` handoff authored from the
  updated `.agents/skills/external-diagnose-bug/SKILL.md` `## Handoff` and
  `.agents/skills/external-diagnose-bug/references/worker.md` preserves every
  required evidence field, records the reproducing probe's exact command or
  inspection and red result once inline in `Reproducing signal`, records each
  of the other two `ADV006` probe results from `## Context` once in its owning
  field (or in saved evidence cited by selector for bulk detail), cites those
  fields from `Decisive checks`, `Diagnosis evidence`, and `Hypotheses ruled
  out` without repeating any probe result, and stays under the shared
  4,000-character handoff cap
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- Independent minor file overlap with
  `Documents/Plans/ChangeWorkflow/AlignReviewLoopSkillsWithRounds.md` (which
  addresses rebuild-requiring instrumentation and user-facing prompts in
  `external-diagnose-bug`); no directional dependency exists.
