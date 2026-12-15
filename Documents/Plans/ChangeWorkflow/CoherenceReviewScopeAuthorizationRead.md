<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T02:26:11.019Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/coherence-review — Main reads whole scope-authorization.md instead of only the Authorization source paragraph

## Context

Three workflow-incident entries reached the escalation threshold under key
`(.agents/skills/coherence-review, Main reads whole scope-authorization.md
instead of only the Authorization source paragraph)`:

- 2026-12-13, `agy/61a45a98-761d-4142-a41f-373f4fed2366`, selector
  `.agents/references/scope-authorization.md`: main read the whole 35-line file
  (including the reviewer-only scope checks) before composing reviewer briefs;
  bounding: read only the Authorization source paragraph for the brief and
  leave the three scope checks to the reviewer.
- 2026-12-14, `agy/9eefb6cc-1abb-43ae-a1b5-cb870a09837a`, selector
  `.agents/references/scope-authorization.md`: main read the whole file before
  dispatching `/coherence-review`; bounding: supply approved snapshot scope and
  execution-card selectors without reading the reviewer authorization
  procedure.
- 2026-12-14, `agy/cfb969ec-eb5a-40ac-b55a-5c8b8e446e4a`, selector
  `.agents/references/scope-authorization.md`: main read the whole 35-line file
  including the reviewer-only 3-pass body to check the `Authorization source:`
  definition cited by `.agents/skills/coherence-review/SKILL.md` and
  `.agents/skills/external-skill-creator/SKILL.md`; bounding: supply approved
  snapshot scope and execution-card selectors plus approved follow-up scope
  without pulling reviewer passes into main.

Current-source observations:

- `.agents/skills/coherence-review/SKILL.md` `## Inputs` (lines 40-42) and
  `.agents/skills/external-skill-creator/SKILL.md` `## Inputs` (lines 45-48)
  instruct main at Tier 2+ to supply "the authorization source" by pointing to
  `.agents/references/scope-authorization.md` `"Authorization source:"`,
  without stating what brief fields or selectors that comprises.
- `.agents/references/scope-authorization.md` (35 lines) defines
  `Authorization source:` in an unheaded paragraph (lines 7-11) followed by the
  three reviewer-only scope passes and reporting rules (lines 13-35), so no
  `##` section selector isolates the main-facing definition.
- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
  (line 134) lists `$script:MainOwnedReferenceDocs` (`authority-order.md`,
  `execution-card.md`, `plan-alternatives.md`, `subagent-handoff.md`,
  `subagent-reporting.md`), which excludes `scope-authorization.md`; every main
  read of `scope-authorization.md` therefore emits a checkpoint-review finding.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 123246c5-1fd7-46f1-90e2-2123ca6df3ec
- Worktree/branch UUID: 9eefb6cc-1abb-43ae-a1b5-cb870a09837a
- Session branch: agy/9eefb6cc-1abb-43ae-a1b5-cb870a09837a
- Worktree: .agy\worktrees\BrokenEngine\9eefb6cc-1abb-43ae-a1b5-cb870a09837a
- Landing ref: agy/9eefb6cc-1abb-43ae-a1b5-cb870a09837a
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
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

As a non-binding starting hypothesis for root-causing, the author recommends
checking whether clarifying the Tier-2+ brief inputs in
`.agents/skills/coherence-review/SKILL.md` and
`.agents/skills/external-skill-creator/SKILL.md` (or exposing a dedicated
main-facing reference/section vs. updating `$script:MainOwnedReferenceDocs`)
removes the need for main to open `.agents/references/scope-authorization.md`
while keeping the canonical `Authorization source:` definition owned in one
place under root `AGENTS.md` progressive disclosure.

## Critical files

- `.agents/skills/coherence-review/SKILL.md`
- `.agents/skills/external-skill-creator/SKILL.md`
- `.agents/references/scope-authorization.md`
- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix confined to:
  - `.agents/skills/coherence-review/SKILL.md` (`## Inputs`, lines 38-49);
  - `.agents/skills/external-skill-creator/SKILL.md` (`## Inputs`, lines 36-48);
  - `.agents/references/scope-authorization.md` (`Authorization source:`
    paragraph/heading, lines 7-11);
  - `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
    (`$script:MainOwnedReferenceDocs` / workflow-reference exemption, only if
    root-causing selects a projection-side fix).

## Out of scope

- The landed change the session produced.
- Reviewer-only scope passes in `.agents/references/scope-authorization.md`
  (lines 13-35) and reviewer worker files (`references/worker.md`).
- Unrelated skills, references, or scripts; any transcript path, transcript
  text, or home path in the repository.

## Risk tier and invariants

Expected Tier 2 (scoped behavior — edits to instruction files under root
`AGENTS.md` `Instruction changes` that alter agent behavior, or scoped workflow
script behavior in `Get-TranscriptProjection.ps1`); escalate to Tier 3 only if
the fix reaches build/bootstrap coordination or another Tier-3 surface.

Invariants:
- Progressive disclosure (root `AGENTS.md`): keep one owning definition of the
  authorization source without copying reviewer-only passes into `SKILL.md`.
- Reviewer scope-authorization enforcement (the three passes and `Scope:`
  reporting) remains unchanged.
- Never embed transcript paths, transcript text, or home paths.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  dispatching Tier-2+ `/coherence-review` or `/external-skill-creator`
  (`mode: validate`) does not cause main to emit a non-exempt whole-file read
  of `.agents/references/scope-authorization.md` in
  `/next-plan-checkpoint-review`.
- Every modified `.agents/skills/*/` package passes `/external-skill-creator`
  validate mode (`Validate-Skill.ps1`).
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

Consolidates three workflow-incident entries recorded under owner
`.agents/skills/coherence-review` across three `agy` sessions on 2026-12-13 and
2026-12-14.
