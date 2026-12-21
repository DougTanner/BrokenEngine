<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T17:06:09.524Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/resolve-findings — brief paraphrases review findings inline instead of citing the review output file and IDs

## Context
The rule this friction breaks is already stated:
`.agents/references/subagent-reporting.md` `## Task brief` says saved review
findings pass only the review output path, finding ID, disposition, and added
manager/user decisions. `.agents/skills/resolve-findings/SKILL.md` `## Inputs`
only points at that rule ("accepted review findings (per `## Task brief`
above)") and gives no bounded row form for them. The incident is cost-only:
extra main-context characters in each `/resolve-findings` brief.

- 2026-12-13, session branch `agy/61a45a98-761d-4142-a41f-373f4fed2366`:
  selector — Round 1 `/resolve-findings` `implementer` dispatch; result — the
  brief inlined proposed fixes for coherence findings F1 and F2 although the
  saved coherence review output held them; bounding — cite that output with F1
  and F2 and their accepted dispositions only.
- 2026-12-15, session branch `agy/9f75e510-43ed-41e7-afd9-294762704e17`:
  selector — `/resolve-findings` dispatch; result — the brief restated
  progressive-disclosure findings PD001 and PD002 instead of citing the saved
  review output by finding ID alone.
- 2026-12-21, session branch `claude/4175ff28-811f-422e-93c1-9941417e070e`:
  selector — two `/resolve-findings` dispatches, one for round-6 findings
  ADV001 (adversarial review), CXX006 and CXX007 (`/repo-code-review`), one for
  COH-006 (`/coherence-review`); result — each brief paraphrased the finding's
  claim and correction although the saved review outputs held them; cost —
  extra main-context characters per brief; bounding — cite the review output
  path, finding ID, disposition, and added decisions only, keeping the required
  `/verify-external-claims` rows inline. The run checkpoint review classed both
  dispatches as fixable defects emitted by
  `.agents/skills/resolve-findings/SKILL.md`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: b09984bf-1a87-4296-a97b-d57a98afa9b9
- Worktree/branch UUID: 4175ff28-811f-422e-93c1-9941417e070e
- Session branch: claude/4175ff28-811f-422e-93c1-9941417e070e
- Worktree: .claude\worktrees\BrokenEngine\4175ff28-811f-422e-93c1-9941417e070e
- Landing ref: claude/4175ff28-811f-422e-93c1-9941417e070e, which survives
  exactly as long as the worktree recorded above.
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
  Claude review requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The author recommends a bounded brief form over more prose, because the prose
rule already exists and was missed three times across two clients: give
`.agents/skills/resolve-findings/SKILL.md` `## Inputs` a fixed
one-row-per-finding shape such as
`<review output path> — <finding ID> — <disposition> — <added decision, or none>`,
parallel to the existing inline `/verify-external-claims` row form in
`.agents/references/subagent-reporting.md` `## Task brief`, so the brief has no
slot for a finding's claim or correction. Prefer a script check instead only if
root-causing finds a program can see the brief text; replace the existing
pointer wording rather than adding beside it.

## Critical files
- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/references/subagent-reporting.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/resolve-findings/SKILL.md` `## Inputs` (the accepted review
  findings bullet) and, only if the shared form must change,
  `.agents/references/subagent-reporting.md` `## Task brief` (the saved review
  findings sentence)

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts, including
  `.agents/skills/resolve-findings/references/worker.md` unless root-causing
  shows the worker must read the new row form
- Any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2: edits to instruction files covered by root `AGENTS.md`
(`.agents/references/risk-tiers.md`, Tier 2 trigger). Escalate if the fix
reaches build/bootstrap coordination. Never embed transcript paths or home
paths. Follow root `AGENTS.md` Instruction changes: rewrite existing text before
adding any.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  `/resolve-findings` brief composed from the skill's `## Inputs` carries saved
  review findings only as path, finding ID, disposition, and added decisions
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
