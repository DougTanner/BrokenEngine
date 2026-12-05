<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T22:29:20.994Z","dependsOn":[],"tier":2} -->
# Trim restated duplicate-Plan check rules and fix the script's match wording

## Context

The change that added the shared duplicate-Plan check
(`.agents/scripts/Find-DuplicatePlanCandidates.ps1` and
`.agents/references/duplicate-plan-check.md`) landed with five text defects
that its last review rounds found and deferred. None changes behavior; each
states a fact in a second place or states it wrongly. That change deferred
them, instead of fixing them, because each earlier round of moving text between
the reference and its callers had produced new findings in the next round. The
same change lands this Plan. Cite each site below by section and quoted text:
line numbers shift as other Plans edit these files.

1. Match wording (coherence finding, Low). The script's header comment opens
   by saying it marks Plans whose `## Critical files` or `## In scope` sections
   "name a path the Plan names", and the path-mode pass `message` counts Plans
   "sharing a named path". The header's own extraction paragraph (the one
   starting "Input values and every backticked span without whitespace") takes
   any backticked span without whitespace, path or not. Observed: running
   `Find-DuplicatePlanCandidates.ps1 -Path 'param'` passes and reports three
   live Plans "sharing a named path", each matched only by the identifier
   `param` (`ExcludeCompletingPlanInDuplicateCheckScript.md`,
   `PreserveFullGaea2ValidatorEnvelope.md`,
   `SweepStaticCheckClassification.md`, all under
   `Documents/Plans/ChangeWorkflow/`).
2. Reference intro (progressive-disclosure finding, Medium). The paragraph
   under `# Duplicate Plan Check` in `duplicate-plan-check.md` repeats what the
   script header already says it lists and marks ("lists live Plans, marking
   those that share a path with a proposed or added Plan"). The script header
   in turn restates the judgment rule the reference owns at the end of
   `## Duplicate judgment` ("A shared path alone never makes a duplicate"): its
   first sentence ends "a listed item or a shared path is never itself a
   duplicate verdict".
3. `/finalize-changes` failure rule (progressive-disclosure finding, Medium).
   `.agents/skills/finalize-changes/references/worker.md` step 5's first
   bullet says "Return a run that does not pass as a blocker with its
   `message`", restating the reference's `## Candidates` rule "when a run
   fails, stop and report its `message`".
4. `/save-plan` sync rule (progressive-disclosure finding, Medium).
   `.agents/skills/save-plan/SKILL.md` step 7's executable-Plan bullet ends "A
   duplicate only a `primary` item's version supports takes the reference's
   sync and recheck first." The reference's `## Duplicate judgment` owns that
   rule, and its trigger is narrower: editing a `primary` item's Plan, or
   recording a mapping only its primary version supports. `/save-plan` does
   neither; it reports the duplicate and writes nothing, so the restatement
   widens the trigger to reporting.
5. `/save-plan` bypass bullet (progressive-disclosure finding, Medium).
   `.agents/skills/save-plan/SKILL.md` step 7's second bullet ("A
   `Documents/Features/` or `Documents/Investigations/` save skips the check,
   and it and its step-8 companion proceed unchanged.") restates two facts
   owned elsewhere: step 7's opening ("For an executable Plan, run the check")
   already limits the check to executable Plans, and step 8's bullet for
   `Documents/Features/` or `Documents/Investigations/` with gaps owns
   companion creation.

Fixed decisions to keep (the user's, recorded by the authoring agent per
`Documents/Plans/AGENTS.md` `## Authorship`): whether a candidate is a
duplicate is the judging agent's call; the script only lists likely
candidates; `/save-plan` and `/create-follow-up-plans` stay separate skills.

## Design

The author recommends this design, for the executing session's planning to
confirm (`.agents/references/authority-order.md`). Each fact keeps one owner:
the script header owns what the script lists and how it matches, and the
reference owns the judgment and sync rules.

- Item 1: reword the header's opening sentence to say the marked Plans share a
  backticked span (usually a path) with the Plan's paths, leaving the
  extraction paragraph as the owner of what counts as a span. Reword the
  path-mode pass `message` to match ("sharing a named span" or similar). Keep
  the `sharedPaths` field name: renaming it changes the result contract that
  three callers read.
- Item 2: cut the reference intro to one sentence naming the script and saying
  its header comment owns what it lists, and that each caller judges the items
  by `## Duplicate judgment` at its own step. Replace the script header's
  restated clause with a pointer to `## Duplicate judgment`, keeping the
  read-only sentence.
- Item 3: in `/finalize-changes` worker step 5, replace the restated failure
  sentence with a citation of the reference's failure rule, keeping only the
  landing-specific disposition (the failed run and a judged duplicate are each
  returned as a blocker; a judged duplicate names both Plans for main to map,
  extend, or delete its own Plan).
- Item 4: if `/save-plan` should sync before reporting a duplicate only a
  `primary` version supports, widen the reference's `## Duplicate judgment`
  trigger to "acting on" such a decision (edit, map, or report) and delete the
  `/save-plan` sentence; otherwise just delete the sentence. The author
  recommends widening the reference: a report resting only on the primary
  version is otherwise reported from a checkout that cannot show it.
- Item 5: delete the step 7 bypass bullet. With item 4's sentence also gone,
  the remaining executable-Plan bullet may fold into step 7's body; the author
  recommends folding it if it leaves a one-item list.

## Critical files

- `.agents/scripts/Find-DuplicatePlanCandidates.ps1`
- `.agents/references/duplicate-plan-check.md`
- `.agents/skills/finalize-changes/references/worker.md`
- `.agents/skills/save-plan/SKILL.md`

## In scope

- `.agents/scripts/Find-DuplicatePlanCandidates.ps1`: the header comment's
  opening sentence and the path-mode pass `message` string only.
- `.agents/references/duplicate-plan-check.md`: the intro paragraph under
  `# Duplicate Plan Check`, and the sync-trigger sentence of
  `## Duplicate judgment` when item 4 widens it.
- `.agents/skills/finalize-changes/references/worker.md`: step 5's first
  bullet, the sentence returning a failed run as a blocker.
- `.agents/skills/save-plan/SKILL.md`: step 7's executable-Plan bullet, the
  sentence restating the sync and recheck; step 7's Features/Investigations
  bypass bullet; and step 7's list layout if one bullet remains.

## Out of scope

- Any script behavior: span extraction, normalization, the result JSON shape
  and field names, parameters, and landing mode.
- The completing-Plan exclusion, owned by
  `Documents/Plans/ChangeWorkflow/ExcludeCompletingPlanInDuplicateCheckScript.md`.
- `/save-plan` merging a duplicate proposal, owned by
  `Documents/Plans/ChangeWorkflow/MergeDuplicateProposalsInSavePlan.md`. If that
  Plan has already rewritten step 7 without the restated sentence, item 4 needs
  only the reference decision.
- `.agents/skills/create-follow-up-plans/references/worker.md` and the
  `/finalize-changes` `SKILL.md` stop list.

## Acceptance criteria

- The script header and path-mode pass `message` no longer say every match is
  a path; `Find-DuplicatePlanCandidates.ps1 -Path 'param'` still passes and
  returns the same rows as before the edit.
- `duplicate-plan-check.md`'s intro no longer restates the script's listing and
  marking, and the script header no longer restates the shared-path judgment
  rule.
- `/finalize-changes` worker step 5 and `/save-plan` step 7 carry no restated
  failure or sync rule; the sync trigger exists only in
  `duplicate-plan-check.md` `## Duplicate judgment`.
- `/save-plan` step 7 no longer carries the Features/Investigations bypass
  bullet; its opening still limits the check to executable Plans.
- `/progressive-disclosure-review` over the four files reports no duplication
  finding for these sites, `/external-skill-creator` validation of the changed
  skills returns VALID, and `Invoke-StaticChecks.ps1 -IncludeUntracked`
  passes.

## Notes

- Tier 1, trigger: documentation and a script comment and message string, with
  no behavior, signature, or invariant change (`.agents/references/risk-tiers.md`).
- No determinism/CRC, serialization, `.pack`, replay, wire, affinity,
  threading, shader, build, or live-verification exposure.
- Shares the script header and the reference with
  `ExcludeCompletingPlanInDuplicateCheckScript.md`, on different sentences;
  either can land first, so no `dependsOn` is needed.
