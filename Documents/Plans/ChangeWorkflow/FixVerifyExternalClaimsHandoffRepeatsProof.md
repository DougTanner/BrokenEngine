<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-03T23:19:59.015Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/verify-external-claims` — locator handoff repeats proof in verdict rows instead of keeping it once in `Sources`

## Context
Three sessions recorded the same workflow incident for this skill's `locator`
handoff:

- 2026-11-30, session branch
  `claude/839733d8-6433-4f94-9593-cf350c27dcae`: two `/verify-external-claims`
  handoffs of two claims each returned 4,534 and 4,434 characters, over the
  shared handoff cap; the bounding noted was to key verdict
  rows by claim ID, verdict, and direct implication.
- 2026-11-30, session branch
  `claude/7dc540f9-6e35-4ee9-baf5-e0583a4a5ccc`: one handoff for three .NET
  claims returned 4,708 characters with quoted source code; the bounding noted
  was to key verdict rows by claim ID with verdict and implication only and keep
  the decisive proof in `Sources`.
- 2026-12-03, session branch
  `claude/06a76bf0-790e-4b51-8e6d-f6336ca75020`: one handoff for Git claims
  E1-E3 put 6,923 characters into main; the bounding noted was to key verdicts
  to the brief's claim IDs with implications and decisive evidence, without
  repeating the propositions.

Observed shape in the current tree (a hypothesis for the fix session to
confirm, not a proven root cause):
`.agents/skills/verify-external-claims/SKILL.md` `## Handoff` (`:50`) requires
each `Per-proposition verdicts` row to carry the `<exact proposition>`, which
the brief already supplied under its claim ID (`## Inputs`). The decisive quotations are already kept once, in `Sources`
(`SKILL.md:57-59`, unchanged since `8a0143c72`), so the duplicate the row form
enforces is the proposition alone. The shared cap and overflow rule are in
`.agents/references/subagent-handoff.md` `## Handoffs`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 8a04632d-a10f-4305-9718-67aa4d246f92
- Worktree/branch UUID: 06a76bf0-790e-4b51-8e6d-f6336ca75020
- Session branch: claude/06a76bf0-790e-4b51-8e6d-f6336ca75020
- Worktree: .claude\worktrees\BrokenEngine\06a76bf0-790e-4b51-8e6d-f6336ca75020
- Landing ref: claude/06a76bf0-790e-4b51-8e6d-f6336ca75020
  The review ref the invoker passes to /next-plan-review has two cases. When
  the `Observed in an earlier session` line is present, it is that line's
  landed commit hash, with no lookup. When that line is absent, the recording
  session is the observing session, and worktree reuse moves its branch past
  its landing, so the invoker never reviews the ref itself: it resolves the ref
  to the commit that added this Plan with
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
the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The author recommends, pending that root-cause check, keying each
`Per-proposition verdicts` row to the brief's claim ID with its verdict and
direct implication, without restating the proposition, and keeping each
decisive quotation once in its `Sources` row, because all three incidents
bounded the handoff that way. A claim ID the brief never supplied keeps its
proposition: `references/worker.md:12-14` (step 2) splits a compound
proposition into suffixed IDs, and main cannot resolve those from the brief.

## Critical files
- `.agents/skills/verify-external-claims/SKILL.md`
- `.agents/skills/verify-external-claims/references/worker.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  `## Handoff` row forms and their closing paragraph in `SKILL.md`, and any
  `references/worker.md` step that reproduces those row contents

## Out of scope
- The landed change the session produced
- The shared handoff form and cap in `.agents/references/subagent-handoff.md`
- The skill's `## Inputs` request contract and its verdict and status rules
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: one skill's handoff form); escalate if
the fix reaches build/bootstrap coordination. Never embed transcript paths or
home paths. Each claim keeps exactly one verdict and its decisive external
citation stays in the handoff or its over-cap file.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  `/verify-external-claims` handoff for three claims states each proposition
  and each decisive quotation at most once and stays under the shared
  handoff cap
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
