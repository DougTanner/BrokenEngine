<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T20:26:21.425Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — briefs restate execution-card checks

## Context

Workflow-incident key `.agents/skills/next-plan` /
`brief-restates-execution-card-steps` reached three entries:

- 2026-12-10, `agy/10559d33-4f99-43d4-a0b9-13a202c934ea`: the `implementer`
  brief for an edit-interleaved check restated the instrumentation, picker
  sequence, cleanup, and CRC steps that the approved snapshot's
  `## Execution card` AC-1 and AC-3 rows held.
- 2026-12-17, `agy/7d510055-568c-4ced-affd-1a6e3fb7986a`: the combined
  `/coherence-review` brief's reviewer focus areas repeated acceptance checks
  the cited card held, instead of citing criterion IDs and adding only new
  focus.
- 2026-12-19, `claude/5d761472-733c-4631-9578-2b480d308329`: the `locator`
  brief for a pack-hash comparison (AC-8) cited the snapshot and card, and also
  repeated the expected result and timing rule they held. The size of the
  repeated text was not measured.

The rule against repeating what a cited source holds already exists in
`.agents/references/subagent-reporting.md` `## Task brief`. Commits `2154a12ed`
(2026-12-16) and `a4ed28c13` (2026-12-17) tightened it. The second entry landed
after the first commit, and the third ran on a baseline holding both.

The current text of that section pulls the other way for acceptance checks:

- The brief form (line 49) reads `Acceptance: <checks and expected
  observations>`. It asks for the check text and offers no citation form.
- The citation rule (lines 79-82) says "In all fields" but lists only `Scope`,
  `Fixed decisions`, and `Continuation capsule:`, and its examples of values
  not to repeat are hashes, spans, diagnostics, problems, and remedies. Neither
  list names `Acceptance` or a card's checks.
- `.agents/skills/implement-plan/SKILL.md` `## Inputs` (lines 34-36) already
  corrects this for its own dispatch by setting `Acceptance` to `none` when a
  plan or card is cited. Other dispatches have no such correction.

This gap is proven in the text. That it caused the three incidents is likely
but unconfirmed, because the entries do not name the brief field that held the
repeated text in the first and third cases.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 5f67d6be-93c3-4a36-9912-d31d43eb0805
- Worktree/branch UUID: 5d761472-733c-4631-9578-2b480d308329
- Session branch: claude/5d761472-733c-4631-9578-2b480d308329
- Worktree: .claude/worktrees/BrokenEngine/5d761472-733c-4631-9578-2b480d308329
- Landing ref: claude/5d761472-733c-4631-9578-2b480d308329
  The recording session is the observing session, and worktree reuse moves its
  branch past its landing, so never review the ref itself: resolve it to the
  commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and pass that commit to `/next-plan-review`. When the ref is gone or the
  command prints nothing, run it with `<ref>` omitted. Review the result only
  when the commit is attributable to the observing session alone (its diff
  limited to that session's files); never review an aggregate or multi-session
  squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above; a Claude review requires the conversation session ID above.

## Design

This is an investigation portion (`Documents/Plans/AGENTS.md`
`## Plan files`). First root-cause the friction from the current tree and
`## Context`, checking whether the `Acceptance` line and the citation rule's
lists explain the incidents. Only when the transcript is genuinely needed, in a
new session run `/next-plan-review <review ref>` in bounded friction mode, with
the review ref the provenance block defines, client `claude`, and the recorded
conversation session ID. Then make the smallest fix inside `## In scope`.

If the gap is confirmed, the author recommends rewriting the existing text
rather than adding another rule:

- Make the `Acceptance` line of the form ask for the card citation plus
  criterion IDs when a plan or card holds the checks, and for the checks and
  expected observations only when none does.
- Make the citation rule cover `Acceptance` and a card's checks in its existing
  lists.
- Trim the `Acceptance` clause in `/implement-plan` `## Inputs` if the general
  form then covers it, keeping its current outcome.

Rationale: two earlier commits reworded the prohibition and the symptom
returned, while the form main fills in still asks for the text. Correcting the
form removes the conflict at its source. On 2026-12-13 the user rejected a Plan
for a related brief-paraphrasing symptom at Plan-review write-ins (commit
`cbf1d214a`), choosing to keep the existing prose rules. If the investigation
finds no defect in the text, recommend rejecting this Plan too instead of
adding prose. If the fix lies outside `## In scope`, surface it for
re-planning.

## Critical files

- `.agents/references/subagent-reporting.md`
- `.agents/skills/implement-plan/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/references/subagent-reporting.md` `## Task brief`: the
    `Acceptance` line of the form and the citation paragraph that starts "Use
    `none` for empty fields"
  - `.agents/skills/implement-plan/SKILL.md` `## Inputs`: the `Acceptance`
    clause only

## Out of scope

- The landed change the observing session produced
- New hooks or scripts that inspect brief contents
- `/next-plan-checkpoint-review` and how it classifies findings
- Other brief-repetition incident keys, and the rules for handoffs
- Any transcript path or transcript text in the repository

## Risk tier and invariants

Tier 2: an instruction-file edit that changes agent behavior
(`.agents/references/risk-tiers.md`). Escalate if the fix reaches
build/bootstrap coordination.

- `.agents/references/subagent-reporting.md` `## Task brief` stays the only
  owner of the citation rule.
- A brief with no plan or card to cite still states its checks and expected
  observations inline.
- The `Acceptance:` label stays unchanged, because
  `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
  matches it in `$script:BriefLabels`.
- Never embed transcript paths or home paths.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented form: filling
  in `## Task brief` for a check an execution card holds yields the card
  citation and criterion ID, and no field asks for the check's steps, expected
  result, or timing. Settled by reading the edited text against the confirmed
  root cause; recurrence is observed only by a later checkpoint review.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

The three incident entries were deleted when this Plan was created; `## Context`
holds their evidence.
