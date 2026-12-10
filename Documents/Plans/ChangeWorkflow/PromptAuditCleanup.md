<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T13:30:14.940Z","dependsOn":[],"tier":2} -->
# Prompt Audit Cleanup: Settling Reads, Capitals, and Output-Style Limits

## Context

A prompt audit of the repository's agent instruction files against Anthropic's
current prompting guidance found three instruction passages written for older
models. The user reviewed each finding one at a time and accepted the three
edits below, in the narrowed forms recorded here. The user rejected the
remaining findings, which are listed under `## Out of scope` so this Plan does
not reopen them.

1. Settling reads. `.agents/references/change-workflow.md`
   `### Resolving Ambiguity` requires main to delegate every read of repository
   source to a `locator` when settling a finding, residual, ambiguity, or check
   result, even a single cited line. Current guidance says to delegate only when
   the payoff exceeds a subagent's overhead (re-establishing context, reporting
   back, and main re-reading the report). The same bullet already lets main read
   a cited `##` section or a search-located line range outside that settling
   case, and `/next-plan-checkpoint-review`'s
   `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
   already exempts one bounded small read per path per checkpoint span
   (`$script:SmallReadMaxLines`, `$script:SmallReadMaxChars`). The settling case
   adopts that same floor, so "small" is decided by the read's line range and
   the checkpoint check never disagrees with the rule.
2. Capitals. The `### User Interaction` bullets in the same file write "FULL",
   "NOT", and "AVOID" in capitals. Current models follow instructions closely,
   so capitals add rigidity without information. The user chose to keep the
   leading "IMPORTANT:" marker on the first bullet and lower only those words.
3. Output-style limits. `.claude/output-styles/plain-language.md` sets numeric
   sentence and paragraph caps and a re-read pass justified by "rules stated
   once at session start lose to habit later in the session". Current guidance
   prefers describing the reader's need over numeric output caps, and current
   models keep a once-stated instruction. The user accepted the full rewrite.

## Design

Edit the three passages below and nothing else. Wrap edited paragraphs at
about 80 columns per root `AGENTS.md` `## Directives` Prose wrapping.

### Edit 1 — `.agents/references/change-workflow.md` `### Resolving Ambiguity`

Replace the bullet that begins "Questions a build, an existing harness command,
or a code read settles" with:

```text
- Questions a build, an existing harness command, or a code read settles: run
  builds and harness commands through their owning role. To settle a finding,
  residual, ambiguity, or check result that no handoff answers inline, read a
  cited or search-located line range directly when one bounded read within the
  `/next-plan-checkpoint-review` small-read floor (`$script:SmallReadMaxLines`
  and `$script:SmallReadMaxChars` in its `Get-TranscriptProjection.ps1`) covers
  it; otherwise delegate judgment to a `researcher` and each search, whole-file
  read, diff, or comparison of repository source or check output files to a
  `locator`. Ask the `locator` for one single-line row per finding ID or fact
  under its role's evidence rules, plus a verdict only when its quote needs
  interpretation. Main never reads a whole ledger, log, transcript, review
  output, saved diff file, or source file, a ledger's or log's row table
  counting as the whole file even as its one `##` section; outside that
  delegation it reads a cited `##` section under root `AGENTS.md` Bounded
  reading, or a line range a search located, or has a script or `locator`
  return the rows it needs. A skill step that explicitly directs main to read a
  file whole governs over this rule.
```

### Edit 2 — `.agents/references/subagent-reporting.md` `## Handoffs` table

In the `Findings` row, replace "Disputed or unquoted repository source checks
go to a `locator` brief per [change-workflow.md `### Resolving
Ambiguity`](change-workflow.md#resolving-ambiguity) instead of main reading the
cited source, including at an `Evidence` selector." with "Disputed or unquoted
repository source checks are settled per [change-workflow.md `### Resolving
Ambiguity`](change-workflow.md#resolving-ambiguity)."

In the `Residuals` row, replace "goes to a `researcher` brief naming the cited
files and rules, per [change-workflow.md `### Resolving
Ambiguity`](change-workflow.md#resolving-ambiguity), instead of main reading the
cited source, including at an `Evidence` selector." with "is settled per
[change-workflow.md `### Resolving
Ambiguity`](change-workflow.md#resolving-ambiguity)."

Keep each table row on one line, as the table requires.

### Edit 3 — `.agents/references/change-workflow.md` `### User Interaction`

In the first two bullets only: change "Provide the FULL context" to "Provide
the full context", "The user has NOT read" to "The user has not read", and
"AVOID jargon: the user is NOT a domain expert." to "Avoid jargon: the user is
not a domain expert." Keep "IMPORTANT:" at the start of the first bullet and
every other word unchanged.

### Edit 4 — `.claude/output-styles/plain-language.md`

Replace everything from the line "Hard limits for reply prose (code blocks,
commands, and logs are exempt and" through the end of the file with:

```text
Write short sentences and short paragraphs, one topic each, so a reader can
skim; turn a series of several items into a list. Keep this proportionate: a
one-line answer stays one line. Code blocks, commands, and logs keep their
exact form.
```

Keep the frontmatter and the paragraphs above that line unchanged.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/references/subagent-reporting.md`
- `.claude/output-styles/plain-language.md`

## In scope

- `.agents/references/change-workflow.md`: the `### Resolving Ambiguity`
  bullet beginning "Questions a build, an existing harness command, or a code
  read settles" (Edit 1), and the first two bullets of `### User Interaction`
  (Edit 3).
- `.agents/references/subagent-reporting.md`: the `Findings` and `Residuals`
  rows of the `## Handoffs` table (Edit 2).
- `.claude/output-styles/plain-language.md`: the passage from "Hard limits for
  reply prose" to the end of the file (Edit 4).

## Out of scope

- Every "IMPORTANT" marker: the `## IMPORTANT: Change Workflow (YOU MUST
  follow ...)` and `## IMPORTANT: Context management and agent selection`
  headings, root `AGENTS.md` `## IMPORTANT: Session rules`, the "IMPORTANT:" in
  `.agents/references/plan-alternatives.md` `## User presentation`, and the
  leading "IMPORTANT:" of the first `### User Interaction` bullet. The user
  chose to keep all of them.
- The `### Subagents` bullet "Main session is manager; subagents execute work
  to keep main context clean." and the `### Resolving Ambiguity` bullet on
  non-trivial ties that fans out `researcher` subagents.
- Every required review, exploration, and verification stage of the Change
  Workflow (`/plan-alternatives`, `/plan-audit`, `/plan-simplicity-review`,
  Review and resolve correctness rounds) and
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1`. The user rejected measuring or
  changing them.
- `Get-TranscriptProjection.ps1` and its small-read constants, and every other
  file under `.agents/skills/next-plan-checkpoint-review/`.
- The `<!-- session-context-part: ... -->` comment lines in
  `change-workflow.md`, the remaining text of `plain-language.md`, and the
  `.codex/` and `.agents/agents/` role definitions.

## Risk tier and invariants

Tier 2: edits to instruction files under root `AGENTS.md` `## Directives`
Instruction changes that change agent behavior. Invariants:

- Main still never reads a whole source file, ledger, log, transcript, review
  output, or saved diff file.
- The settling-read floor is named only by its owning identifiers in
  `Get-TranscriptProjection.ps1`; no doc copies its values.
- Every `session-context-part` marker in `change-workflow.md` is byte-identical
  after the change, so session-start delivery splits the file as before.

## Acceptance criteria

- The diff touches only the In-scope regions and matches Edits 1-4.
- `pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-StaticChecks.ps1 -RepositoryRoot '<worktree root>' -Baseline <baseline SHA> -IncludeUntracked`
  passes, including its `line-length` and section-citation checks.
- A search of `change-workflow.md` for `FULL`, `NOT`, and `AVOID` in capitals
  finds none in `### User Interaction`.
