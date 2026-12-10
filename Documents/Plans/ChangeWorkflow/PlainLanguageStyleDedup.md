<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T14:22:33.002Z","dependsOn":[],"tier":1} -->
# Remove User Interaction restatements from the plain-language output style

## Context

`.claude/output-styles/plain-language.md` restates three bullets of
`.agents/references/change-workflow.md` `### User Interaction`, which that file
states is delivered at session start:

- Its first paragraph ("Explain everything in plain language for a
  non-domain-expert. Avoid jargon; when a technical term is unavoidable, define
  it in one clause.") restates the `### User Interaction` bullet beginning
  "Avoid jargon: the user is not a domain expert."
- Its "Use headings and bullet points so longer explanations stay skimmable."
  paragraph restates the bullet beginning "Explain fully when asked; use
  headings and bullet points".
- Its "Before asking any question, present the full context needed to answer it
  in the visible message text." paragraph restates the IMPORTANT bullet
  beginning "Every question or decision request aimed at the user must be
  answerable from the current message".

Root cause: the output style copies rules the always-delivered
`### User Interaction` section owns, against root `AGENTS.md` `## Directives`
"Progressive disclosure" (each fact lives once at its owning layer). A
progressive-disclosure review of an earlier change to both files found this
duplication; it predates that change, which left it out of scope.

The style's two other body paragraphs ("Open with the outcome: ..." and "Keep
this proportionate: ...") have no counterpart in `### User Interaction` and are
not duplicates.

## Design

Delete the three restating paragraphs from the body of
`.claude/output-styles/plain-language.md`, leaving the frontmatter and the two
paragraphs with no `### User Interaction` counterpart unchanged. The author
recommends deleting from the output style rather than from
`change-workflow.md`, because `### User Interaction` is the owning layer: it is
delivered to every main session on every CLI, while the output style is a
Claude Code-only layer the user selects.

Before deleting, confirm that `change-workflow.md` still states it is delivered
at session start and that each of the three `### User Interaction` bullets
above still carries the restated rule; if either no longer holds, surface it for
re-planning instead of deleting.

## Critical files

- `.claude/output-styles/plain-language.md`
- `.agents/references/change-workflow.md` (read only; `### User Interaction`)

## In scope

- `.claude/output-styles/plain-language.md` body: delete the paragraph
  beginning "Explain everything in plain language", the paragraph "Use headings
  and bullet points so longer explanations stay skimmable.", and the paragraph
  beginning "Before asking any question", with the blank lines that separate
  them, so the body keeps single blank lines between its remaining paragraphs.

## Out of scope

- Any edit to `.agents/references/change-workflow.md`.
- The output style's frontmatter (`name`, `description`,
  `keep-coding-instructions`) and its "Open with the outcome" and "Keep this
  proportionate" paragraphs.
- Other output styles and any other instruction file.

## Risk triggers and invariants

- Tier 1: an instruction-file edit that only removes text restated from an
  always-delivered owner, changing no agent behavior and adding no net text
  (`.agents/references/risk-tiers.md`).
- Invariant: every removed rule remains stated in `change-workflow.md`
  `### User Interaction`.

## Acceptance criteria

The diff is decisive: `.claude/output-styles/plain-language.md` no longer
contains the three restating paragraphs, its remaining content is unchanged, and
`change-workflow.md` is unchanged.

## Notes

- No determinism, CRC, serialization, wire, replay, build, or live-verification
  exposure.
