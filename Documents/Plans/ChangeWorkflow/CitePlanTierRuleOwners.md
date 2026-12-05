<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T18:57:01.384Z","dependsOn":[],"tier":1} -->
# Cite the Plan Tier Rewrite and Bare-Claim Tier Filter Owners

## Context

`Documents/Plans/AGENTS.md` `## Git-backed scheduler` owns two `tier` metadata
rules: the metadata `tier` is "rewritten when an extension re-derives it", and
WorktreeCli's newest-eligible selection is "restricted to one `tier` when a
bare claim names one". Two other instruction files restate those rules instead
of citing them, against the root `AGENTS.md` `## Directives` progressive
disclosure rule (each fact lives once at its owning layer):

- `.agents/skills/create-follow-up-plans/references/worker.md`
  `### 2. Draft and classify`, the tier paragraph: after telling the worker to
  derive the tier and pass it to a new Plan via `-Tier`, it adds "and an
  existing Plan whose re-derived tier differs rewrites its metadata `tier`",
  restating the owner's rewrite rule.
- `Tools/WorktreeCli/AGENTS.md`, the `plan` operations bullet: "Bare
  `claim-next --tier N` (N is 1, 2, or 3) selects only Plans whose session-tree
  `tier` is N, returning `none` when none is eligible, and still returns a held
  claim whatever its tier; `--tier` with `--plan` or on another operation is a
  usage error." The "selects only Plans whose ... `tier` is N" part restates
  the owner's bare-claim filter; the flag syntax, the `none` result, the
  held-claim behavior, and the usage errors are command mechanics this file
  owns (`Documents/Plans/AGENTS.md` sends CLI syntax there).

Originating findings: Change Workflow Review and resolve correctness, round 4,
of the change that added `tier` to v3 Plan metadata — a coherence finding and a
progressive-disclosure finding (both Medium) on the worker.md clause, and a
progressive-disclosure finding (Medium) on the WorktreeCli clause. They were
deferred there as separable wrap-up items with no behavior change, because
further duplication trimming in that change kept cutting text the change
required.

## Design

The author recommends replacing each restatement with a citation of
`Documents/Plans/AGENTS.md` `## Git-backed scheduler`, rewriting the existing
sentence rather than adding one:

- worker.md: keep the instruction to derive the tier, record its trigger, and
  pass it to a new Plan via `-Tier`; replace the existing-Plan rewrite clause
  with a pointer telling the worker to rewrite an existing Plan's metadata
  `tier` as `Documents/Plans/AGENTS.md` `## Git-backed scheduler` directs. Step
  3's table row ("preserve every marker byte outside the `dependsOn` array and
  `tier`") is the edit mechanic and stays.
- `Tools/WorktreeCli/AGENTS.md`: keep the `--tier N` syntax, the `none`
  result, the held-claim behavior, and the usage errors; state the selection
  restriction by citing the owner instead of restating it.

No behavior, script, or WorktreeCli source changes.

## Critical files

- `.agents/skills/create-follow-up-plans/references/worker.md`
- `Tools/WorktreeCli/AGENTS.md`
- `Documents/Plans/AGENTS.md` (the cited owner; read only)

## In scope

- `.agents/skills/create-follow-up-plans/references/worker.md`
  `### 2. Draft and classify`, the tier-derivation paragraph's existing-Plan
  `tier` rewrite clause.
- `Tools/WorktreeCli/AGENTS.md`, the `plan` operations bullet's bare
  `claim-next --tier N` sentence.

## Out of scope

- `Documents/Plans/AGENTS.md` (the owner; unchanged).
- `.agents/skills/create-follow-up-plans/SKILL.md` and the rest of worker.md,
  including step 3's marker-byte preservation row.
- WorktreeCli source, `--tier` behavior, and the rest of
  `Tools/WorktreeCli/AGENTS.md`.
- Any other file restating `tier` rules not named above.

## Acceptance criteria

- worker.md no longer states when an existing Plan's metadata `tier` is
  rewritten; it cites `Documents/Plans/AGENTS.md` `## Git-backed scheduler`
  for that rule and still directs passing `-Tier` for a new Plan.
- `Tools/WorktreeCli/AGENTS.md` no longer restates which Plans a bare
  `--tier` claim selects; it cites the owner and keeps the flag syntax, `none`
  result, held-claim behavior, and usage errors.
- The static-checks runner reports no failure for either file.

## Notes

Risk tier trigger: Tier 1, documentation-only instruction prose with no public
signature or invariant exposure. The edits follow root `AGENTS.md`
`## Directives` instruction-change and prose-wrapping rules (rewrite existing
text before adding; rewrap only the edited paragraph).
