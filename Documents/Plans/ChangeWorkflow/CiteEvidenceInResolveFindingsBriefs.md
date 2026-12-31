<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T16:26:58.162Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/resolve-findings — briefs restate what a cited diagnosis, finding, or source range already holds

## Context

The incident key's symptom reads "resolve-findings briefs restate a proven root
cause inline instead of citing the diagnosis file". Its three entries each show
a different kind of copied text:

- 2026-12-10, session branch `claude/9f082500-6a6e-4117-9f3b-e7342bebf155`:
  selector — round-3 `/resolve-findings` brief; result — the root cause was
  restated inline beside its cited diagnosis file; bounding — cite only that
  file's Mechanism and Fix lineage sections.
- 2026-12-29, session branch `claude/b1452060-3cce-4aff-b980-978f62f7a422`:
  selector — round-1 fix brief, `Acceptance` field; result — it described one
  case for each of the cited findings ADV001 to ADV003; bounding — cite the
  finding IDs and add only the fixture and rerun requirements.
- 2026-12-31, session branch `claude/cea38725-dd94-4577-9af1-e16c80ec8f26`:
  selector — one `/resolve-findings` dispatch for four `/comment-review`
  findings a native subagent returned; result — the brief quoted each comment
  sentence that the cited source ranges already hold; cost — characters not
  measured; bounding — pass source ranges, compact reasons, and proposed
  replacements only.

What the current tree already says, read when this Plan was written:

- `.agents/references/subagent-reporting.md` `## Task brief` tells main to cite
  each readable source once, diagnostic files included, and in every field never
  to repeat what a cited source holds. It gives a one-line row form for saved
  review findings only, and allows compact inline evidence only when no readable
  file holds it.
- `.agents/skills/resolve-findings/SKILL.md` `## Inputs` asks for "accepted
  review findings (per `## Task brief` above; ...) or failure evidence, and the
  focused prescribed check". It names no form for a proven root cause a
  diagnosis file holds, or for a finding that reached main only in a native
  handoff.
- `$citationRule` in `.agents/scripts/Get-ChangeWorkflowSteps.ps1`, which the
  `-CloseRound` run adds to the `/resolve-findings` row, covers only what "a
  saved review output holds".

Commit `673d4b09b` (2026-12-21) added that row form and the script's rule. The
first entry is older than it; the other two are newer. So the first entry alone
does not prove a remaining gap, and the second happened although the row form
and the every-field rule existed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:
- Client: claude
- Conversation session ID: 3bcda30a-70b0-492f-8855-319b6c61d008
- Worktree/branch UUID: cea38725-dd94-4577-9af1-e16c80ec8f26
- Session branch: claude/cea38725-dd94-4577-9af1-e16c80ec8f26
- Worktree: .claude\worktrees\BrokenEngine\cea38725-dd94-4577-9af1-e16c80ec8f26
- Review target: this Plan's path,
  `Documents/Plans/ChangeWorkflow/CiteEvidenceInResolveFindingsBriefs.md`;
  `/next-plan-review` resolves it to the commit that added this Plan. A periodic
  Plan-history squash or a landing that deletes a similar file can make that
  lookup return an unrelated commit, so review the resolved commit only when it
  is attributable to the observing session recorded above alone (its diff
  limited to that session's files); never review an aggregate or multi-session
  squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Claude review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review target>` in bounded friction mode, with the review
target the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Hypothesis to check first: `## Inputs` asks for evidence and a check in general
words, so main fills them with text where no named form applies. The author
recommends rewriting those bullets so that each kind of input has one form,
because the general prose rule already exists and was still missed:

- a proven root cause a diagnosis file holds: the file path and its `##`
  headings;
- a finding only a native handoff holds: its ID, `path:line` range, a short
  reason, and the replacement text, without quoting the source the range holds;
- the prescribed check: finding IDs plus only what no cited source states, such
  as a fixture or a rerun.

Keep one thing usable in the second form: a `/comment-review` replacement
covers exactly the sentences its finding quotes, while its range names the whole
comment block (`.agents/skills/comment-review/SKILL.md` `## Handoff`). When the
finding changes only part of a block, the brief must still say which part, for
example by a narrower line range.

If the rewritten `## Inputs` settles all three cases, leave the other two files
unchanged.

## Critical files

- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/references/subagent-reporting.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/skills/resolve-findings/SKILL.md` `## Inputs`;
  - only if the shared rule must change, the citation paragraph of
    `.agents/references/subagent-reporting.md` `## Task brief`;
  - only if the printed row must change, `$citationRule` in
    `.agents/scripts/Get-ChangeWorkflowSteps.ps1` and the header comment
    sentence that describes it.

## Out of scope

- The landed change the session produced
- The saved review finding row form and the inline `/verify-external-claims` row
  form
- What `/comment-review`, `/external-diagnose-bug`, or any other skill returns
- `.agents/skills/resolve-findings/references/worker.md` and unrelated skills or
  scripts
- Any transcript path or transcript text in the repo

## Risk tier and invariants

Tier 2: the change edits instruction files that root `AGENTS.md` Instruction
changes covers, and alters what an agent writes
(`.agents/references/risk-tiers.md`). Escalate if the fix reaches
build/bootstrap coordination. Rewrite existing text before adding any. Never
embed transcript paths or home paths.

The worker must still receive every fact it needs: evidence that no readable
file holds stays in the brief.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation: a
  brief composed from the changed text for each of the three `## Context` cases
  cites the diagnosis file sections, the finding IDs, or the source ranges, and
  copies none of the text they hold
- For the native `/comment-review` case, that brief still tells the worker which
  sentences each replacement covers
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
