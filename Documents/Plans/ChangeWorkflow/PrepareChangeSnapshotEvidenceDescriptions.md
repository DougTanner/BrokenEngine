<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T17:54:16.085Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/prepare-change — claimed-Plan preparation Evidence rows restate snapshot section content

## Context
A `/prepare-change` `mode: claimed-plan` handoff cites its new `Temp/`
snapshot under `Evidence` with one `##` selector per section. For a card update
(Plan-review write-in or approval update), `## Handoff` now bounds each cited
section's row description to `changed — <finding, criterion, or decision IDs>`.
No such bound exists for the other claimed-Plan preparations: the first
claimed-Plan preparation and the alternatives redraft (the `/next-plan` claim
route of `.agents/references/plan-alternatives.md` `## User presentation`).

Root cause, from the current text:
- `.agents/skills/prepare-change/SKILL.md` `### Claimed-Plan preparation`, the
  paragraph beginning "Cite the new `Temp/` snapshot path under `Evidence`":
  it requires one `##` selector per section and narrows only the card-update
  case to the sections `## Handoff` selects. It says nothing about what each
  row's description may hold for any other preparation.
- `.agents/references/subagent-handoff.md` `## Handoffs`: the shared `Evidence`
  row form permits a one-line description of what each cited file holds, and
  the prohibition against restating a snapshot names only its mechanism and
  check/fixture text. Investigation results, counts, and totals held in other
  snapshot sections are not covered, so a row description may repeat them.
- `.agents/skills/prepare-change/references/worker.md` holds no `Evidence`
  rule.

Observed instance: an alternatives-redraft handoff (4634 characters) repeated
the dry-run match counts and disk total already held in its snapshot's
`## Investigation results` section; the bounding mechanism the observing session
proposed was to keep the citation verdict inline and cite that section.

Originating gap: the change that added the card-update bound was scoped to card
updates alone, so it left the first-preparation and alternatives-redraft
`Evidence` descriptions unbounded; its preparation and both Plan-review audits
recorded this as a separate follow-up candidate.

## Design
The author recommends extending the snapshot-citation paragraph in
`### Claimed-Plan preparation` so that, for every preparation it governs that is
not a card update, each `Evidence` snapshot-section row carries only the
`<path> ## <heading>` selector plus a description naming what kind of content
the section holds (for example "resolved scope", "investigation results"),
never the section's values, counts, results, mechanism, or check text. Results
and verdicts main needs to decide stay in the declared inline fields
(`Verification`, `Decisive checks`, `Residuals`) as they do today. The
card-update bound in `## Handoff` stays as written.

Keep the change to one sentence or clause in that paragraph, reusing the
existing card-update wording pattern; do not add a new field or a shared rule.

## Critical files
- `.agents/skills/prepare-change/SKILL.md`

## In scope
- `.agents/skills/prepare-change/SKILL.md` `### Claimed-Plan preparation`: the
  paragraph citing the new `Temp/` snapshot under `Evidence` with one `##`
  selector per section — bound the per-section row description for
  preparations other than card updates

## Out of scope
- The card-update `Evidence` bound in `.agents/skills/prepare-change/SKILL.md`
  `## Handoff` and the `## Inputs` card-update bullets
- Ordinary preparation (omitted `mode:`), whose handoff cites the prepared plan
  through `Prepared plan` and `Execution card`
- `.agents/references/subagent-handoff.md` and other skills' handoff sections
- `.agents/skills/prepare-change/references/worker.md`

## Risk tier and invariants
Tier 2 trigger: an edit to an instruction file covered by root `AGENTS.md`
(`.agents/references/risk-tiers.md` Tier 2). No runtime, build, determinism,
serialization, or wire exposure. The handoff still fits the shared character
cap and keeps every field `## Handoff` declares.

## Acceptance criteria
- AC-1: `.agents/skills/prepare-change/SKILL.md` `### Claimed-Plan preparation`
  states that, outside a card update, each `Evidence` snapshot-section row
  carries the selector and a description of the section's kind of content only,
  never its values, counts, or results
- AC-2: the card-update `Evidence` rule in `## Handoff` is unchanged
- AC-3: the static-checks runner, invoked as the Run targeted pre-review checks
  step in `.agents/references/change-workflow.md` documents it, reports every
  row the change triggers passing

## Notes
Live `/agent-harness` verification does not apply; the change is instruction
prose settled by reading the edited paragraph.
