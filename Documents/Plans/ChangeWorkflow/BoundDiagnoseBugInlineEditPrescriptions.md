<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T02:26:31.306Z","dependsOn":[]} -->
# Fix: `.agents/skills/external-diagnose-bug` — handoff returns full inline edit prescriptions exceeding the shared 4,000-char cap instead of citing a scratch diagnosis file

## Context

Three sessions recorded the same friction — `.agents/skills/external-diagnose-bug`
handoffs returning full inline edit prescriptions and bulky diagnosis detail
exceeding the shared 4,000-character handoff cap instead of overflowing detail
to a scratch diagnosis file cited by selector:

- 2026-12-03, `agy/3e9cb568-be3f-4f23-af51-112426474c77`:
  `/external-diagnose-bug` trigger #13 returned 6,921 characters inline;
  recorded bounding: keep per-ID conclusions inline and pass a diagnosis file
  with `## Confirmed edits` to `/resolve-findings`.
- 2026-12-04, `agy/ba4ef7a2-2e33-445b-99bb-cd6b24aa0773`:
  `/external-diagnose-bug` Round 3 returned 7,632 characters inline; recorded
  bounding: return keyed causes and wrap-up options and cite a scratch
  diagnosis file with `## Diagnosis evidence` for `/resolve-findings`.
- 2026-12-04, `agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b`:
  `/external-diagnose-bug` Round 3 handoff returned 4,830 characters inline;
  recorded bounding: retain `CXX006` cause, red signal, and wrap-up choice,
  cite the saved Round 3 code-review output for `CXX006`, and cite the caller
  audit once.

In the current tree, `.agents/skills/external-diagnose-bug/SKILL.md:39-80`
(`## Handoff`) defines `Root cause`, `Diagnosis evidence`, `Reproducing signal`,
`Hypotheses ruled out`, `Proposed acceptance check`, `Wrap-up options`, and
keyed rows (`:63-66`), and
`.agents/skills/external-diagnose-bug/references/worker.md:108-146`
(`### Confirm and hand off`) directs step 22 to return that form. Neither file
forbids inline edit prescriptions or directs the worker to place detailed
confirmed edits, caller audits, or multi-ID diagnosis detail in a scratch
diagnosis file cited under `Evidence` / `Diagnosis evidence` so the returned
handoff stays under the shared 4,000-character cap in
`.agents/references/subagent-handoff.md` `## Handoffs`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 5bd548aa-98c5-44fc-a30e-a97fba7a722e
- Worktree/branch UUID: ae61c632-8e8a-4c46-a109-e3c7e2415f0b
- Session branch: agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b
- Worktree: .agy\worktrees\BrokenEngine\ae61c632-8e8a-4c46-a109-e3c7e2415f0b
- Landing ref: agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b, which survives exactly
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
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client (`agy`) and
the recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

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

- The recorded symptom no longer reproduces under the documented invocation: a
  `/external-diagnose-bug` handoff authored from the updated
  `.agents/skills/external-diagnose-bug/SKILL.md` `## Handoff` and
  `.agents/skills/external-diagnose-bug/references/worker.md` keeps per-ID
  causes, red signals, and wrap-up options inline, moves detailed edit
  prescriptions, caller audits, or lengthy diagnosis evidence to a scratch
  diagnosis file cited by path and `##` selector for `/resolve-findings`, and
  stays under the shared 4,000-character handoff cap
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- Independent minor file overlap with
  `Documents/Plans/ChangeWorkflow/BoundDiagnoseBugHandoffProbes.md` (repeating
  probe results across diagnosis fields),
  `Documents/Plans/ChangeWorkflow/BoundDiagnoseBugReviewEvidenceHandoff.md`
  (repeating prior review evidence and approved criteria inline), and
  `Documents/Plans/ChangeWorkflow/AlignReviewLoopSkillsWithRounds.md`
  (rebuild-requiring instrumentation and user-facing prompts); no directional
  dependency exists.
