<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-30T21:21:01.692Z","dependsOn":["Documents/Plans/ChangeWorkflow/AlignReviewLoopSkillsWithRounds.md","Documents/Plans/ChangeWorkflow/CutReviewRoundCost.md","Documents/Plans/ChangeWorkflow/FixCodexBridgeAndHostParity.md","Documents/Plans/ChangeWorkflow/FixLandingAndPlanLifecycleContracts.md","Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md","Documents/Plans/ChangeWorkflow/FixReviewRoundRuleDefects.md","Documents/Plans/ChangeWorkflow/FixSessionAndSideWorkflowSkills.md"]} -->
# Clean up Change Workflow step citations, command form, and dense prose

## Context

A user-requested audit of the unchanged Change Workflow at `e1c6ef90f` found
three mechanical problems that cut across many files. Each was re-confirmed
from source at that commit; line numbers below are at that commit. This Plan
depends on the eight Change Workflow Plans named in its metadata, which rewrite
content in many of the same files, so by the time it runs every line number
here will have moved: find each site again by its quoted text or by the search
given, never by line number. The three groups share this Plan because the user
directed that the audit's issues be combined into shared Plan files; the
author orders it after the eight dependency Plans so its edits run once over
settled text.

1. **A false citation rule.** The `Step and stage` definition in
   `.agents/references/change-workflow.md` (lines 187-191) says "outside this
   file a step is cited by its heading name (`the Plan review step`), so
   renumbering here changes nothing elsewhere". Outside that file, steps are
   cited by number:
   - `#### Step 5 — Run targeted pre-review checks` at
     `agent-harness/references/command-reference.md:51`,
     `analyze-gpu-stall/references/capture.md:45`,
     `code-style-review/references/worker.md:286`,
     `create-follow-up-plans/references/tooling-friction-plan-template.md:89`,
     `create-follow-up-plans/references/worker.md:102`,
     `external-diagnose-bug/references/worker.md:87`, and
     `plan-audit/references/worker.md:147` (all under `.agents/skills/`);
   - Markdown links whose text is `#### Step 6 — Review and resolve
     correctness` and whose anchor is `#step-6--review-and-resolve-correctness`
     at `.agents/references/subagent-reporting.md:144`,
     `coherence-review/references/worker.md:52`, and
     `finalize-changes/references/worker.md:114`;
   - `#### Step 3 — Plan review` at `next-plan/SKILL.md:109` and `:119`;
     `#### Step 2 — Prepare and explore alternatives` at
     `prepare-change/SKILL.md:93`;
   - bare numbers: "Step 3 pre-edit dispatch" (`prepare-change/SKILL.md:103`),
     "main's Step 5 work" (`create-follow-up-plans/references/worker.md:106`),
     "after Step 6 fix-and-retest" (`finalize-changes/SKILL.md:234`), and
     "Steps 4-8" in the header comment at
     `.agents/scripts/Get-ChangeWorkflowSteps.ps1:1`;
   - the `Pre-edit checks` row values `step-3` and `defer-step-4`
     (`prepare-change/SKILL.md:94`, `:101`; `change-workflow.md:261`, `:265`).
     A repository search finds no script that parses them.

   Found by searching `#### Step [0-9]` and `\bStep [1-9]\b|step-3\b|defer-step-4`
   under `.agents/`. Other matches cite the citing file's own numbered steps
   (for example `codex-bridge.md:131`, `code-style-review/references/worker.md:111`,
   `next-plan-review/references/worker.md`, and the `step-3` table of
   `finalize-changes/references/worker.md`) and are not Change Workflow
   citations. Records under `Documents/Investigations/` also cite steps by
   number, as history.
2. **The old command form.** Root `AGENTS.md` `### Directives` `Bundled scripts`
   gives the canonical form `pwsh -NoProfile -NonInteractive -File ...`, then
   adds an exception (lines 121-124): pass `-NonInteractive` "including when
   executing older documented `pwsh -NoProfile -File ...` examples with their
   script and arguments unchanged (`Invoke-PreToolUseHook.ps1` stays
   permissive)". `git grep -c -e 'pwsh -NoProfile -File' -- '*.md'` counts 113
   occurrences in 48 tracked Markdown files, including
   `change-workflow.md:50` (part 1 of the session-start context) and `:310`
   (main's step-script call; `:333` already uses the canonical form),
   `codex-bridge.md:42`, `:93`, and `:105`, `new-plan-file.md:18`, and
   `Documents/Plans/AGENTS.md` (two). Two script messages print the old form
   as a command to run (`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1:203`,
   `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1:27`), and two
   script comments quote it as the documented invocation
   (`.agents/skills/update-vcxproj/scripts/Resolve-VcxprojMembership.ps1:7`,
   `Update-EngineVcxprojItem.ps1:7`). The PreToolUse hook does not enforce the
   flag: its messages (`.agents/scripts/Invoke-PreToolUseHook.ps1:40-41`) cover
   only `-ExecutionPolicy Bypass` and absolute script paths. The parenthetical
   "(`Invoke-PreToolUseHook.ps1` stays permissive)" can be read either as "the
   hook does not enforce the flag" or as "the hook's own command line keeps the
   old form".
3. **Dense paragraphs.** These paragraphs each pack several rules into one
   sentence or bullet; readers misapply them. Each exists as described at
   `e1c6ef90f`:
   - `.agents/references/execution-card.md` `## Template` `Acceptance checks`
     bullet (lines 22-70): one bullet covering baseline naming, red runs, the
     `before the first edit` mark, the Local form, general-rule inputs,
     performance cohorts, harness command choice, and visual checks.
   - `change-workflow.md` Step 2, the `/plan-alternatives` bullet's brief and
     blindness rules (lines 225-241, from "Each brief is the shared task-brief
     form").
   - `change-workflow.md` Step 3, the `before the first edit` checks bullet
     (lines 258-275).
   - `change-workflow.md` Step 4, the `Order:` paragraph (lines 299-303), one
     sentence holding five check states.
   - `change-workflow.md` Step 6, the round paragraph "The step script drives
     review rounds" (lines 365-376) and the harness-hold paragraph "While a
     post-edit `runner /agent-harness` is live" (lines 378-387).
   - `Get-ChangeWorkflowSteps.ps1` header, the since-point sentence (lines
     43-48, from "Each key k has a since point"), and the `-CloseRound` row's
     `Tail` string in `Get-RoundLines` (line 246), one sentence of about 400
     characters printed for main.
   - `.agents/skills/finalize-changes/SKILL.md` `### Landing confirmation`:
     the launch-row paragraph (lines 104-120; lines 107 and 117 also run past
     80 columns) and the `**Standing confirmation**` paragraph (lines 180-194).
   - `.agents/skills/finalize-changes/references/worker.md`, the overlap
     recovery `Exit 0 (clean)` bullet (lines 342-367).
   - `.agents/skills/next-plan/SKILL.md` `### Implementation approval` (lines
     205-253), one paragraph.
   - `.agents/skills/next-plan/references/claim-results.md`, the dirty-worktree
     paragraph "Any other claim run, bare or targeted" (lines 35-55).
   - Root `AGENTS.md` `Bundled scripts` bullet (lines 116-132).

   The Step 4 paragraph "When the slices return, main runs" (`change-workflow.md`
   lines 309-324) was also named by the audit; dependency
   `FixReviewRoundRuleDefects.md` (Design items 7 and 10) deletes the cardless
   Tier-1 clause and the span from "Main passes the handoff's" through
   "matching-build condition.", leaving short sentences, so it needs no split
   here (only its command form, item 2).

All three groups are pre-existing at `e1c6ef90f`; none was caused by a session
change.

## Design

The author's recommendations follow; the executing session may choose otherwise
where it states why.

1. **Citations.** The audit offered two fixes: drop the false clause, or drop
   the numbers from the nine step headings so name-only citation is the only
   form. The author recommends the first: delete ", so renumbering here
   changes nothing elsewhere" from the `Step and stage` definition, and make
   every outside citation follow the rule that remains.
   - Rewrite each prose citation in Context item 1 to the heading-name form the
     definition gives (for example "the Run targeted pre-review checks step"),
     keeping its path.
   - In the three links, change only the link text to the name form; keep the
     numbered anchor, because the static-checks link row fails a link whose
     anchor no longer matches a heading, so a renumber cannot break it silently.
   - Rename the `Pre-edit checks` values `step-3` and `defer-step-4` to
     name-based values (a recommended pair: `plan-review` and
     `defer-implement`) at every site, and rewrite "Steps 4-8" in the step
     script header as the step names it already gives in parentheses.
   - Rationale: dropping the heading numbers would rewrite about two dozen
     in-file `Step N` references across the budgeted session-context parts, the
     three anchors, and the same outside sites, for the same guarantee. The
     clause is deleted rather than kept because the kept link anchors still
     carry step numbers.
2. **Command form.** Replace every `pwsh -NoProfile -File` in tracked Markdown
   with `pwsh -NoProfile -NonInteractive -File`, excluding Plan files under
   `Documents/Plans/<Area>/` (their bodies belong to their own sessions), and
   the same in the two script messages and two script comments in Context item
   2. Recount with the `git grep -c` search first; the dependency Plans may
   have added or removed occurrences. Then delete the "including when
   executing older documented ... unchanged" clause from root `AGENTS.md`
   `Bundled scripts`. Before rewording the parenthetical, find what it meant
   from the commit that added it (`git log -S 'stays permissive' -- AGENTS.md`)
   and state that one meaning plainly; drop it if the deleted clause was its
   only subject.
3. **Dense paragraphs.** Split each paragraph in Context item 3 into one rule
   per sentence, or into sub-bullets with one case each, without changing what
   any rule says: no rule added, dropped, narrowed, or widened, and no new
   term. Split the text as the dependency Plans left it; where one of them
   deleted or replaced a named paragraph outright, leave it. For the
   `-CloseRound` `Tail` string, split sentences inside the same printed string.
4. **Session-context budget.** Change Workflow parts are measured by
   `.agents/scripts/Write-SessionWorkflowContext.ps1`, which owns the limit
   (`$script:MaximumPartCharacters`). Part 1 (from the first
   `session-context-part` marker to the second, lines 1-149 at `e1c6ef90f`) sat
   28 characters under it. Any edit inside part 1 — including the
   `-NonInteractive` flag at the `-ListRoutes` example and any split there —
   must not grow the part past the limit; if it would, stop and report it to
   the user rather than rewording other part-1 text. Every other part stays
   within the limit too.
5. Rewrap only edited paragraphs, per root `AGENTS.md` `Prose wrapping`.

Exposure: Change Workflow instruction Markdown, two script comments, two
printed script messages, and the step script's header comment and printed
`-CloseRound` tail. No determinism/CRC, serialization, `.pack`, replay, wire,
affinity, threading, allocation, shader, or build exposure; no live
verification.

## Critical files

- `AGENTS.md` (root)
- `.agents/references/change-workflow.md`
- `.agents/references/execution-card.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/skills/finalize-changes/SKILL.md`, `references/worker.md`
- `.agents/skills/next-plan/SKILL.md`, `references/claim-results.md`
- `.agents/skills/prepare-change/SKILL.md`
- every tracked Markdown file the command-form search finds

## In scope

- `change-workflow.md`: the `Step and stage` definition clause; the
  `step-3`/`defer-step-4` values; the `pwsh` examples; the paragraphs Context
  item 3 names.
- The outside step citations Context item 1 lists, and any further one the
  same searches find at execution time in `.agents/`, root `AGENTS.md`,
  `.claude/`, or `.codex/`.
- Every `pwsh -NoProfile -File` occurrence in tracked Markdown outside Plan
  files; the messages at `Invoke-NextPlanClaim.ps1` and
  `Reset-AgentWorktree.ps1` that print the command; the comments at
  `Resolve-VcxprojMembership.ps1` and `Update-EngineVcxprojItem.ps1`.
- Root `AGENTS.md` `Bundled scripts`: the exception clause and parenthetical,
  and splitting the bullet.
- `Get-ChangeWorkflowSteps.ps1`: line 1 header comment, the since-point header
  sentence, and the `-CloseRound` `Tail` string only.
- The other paragraphs Context item 3 names.

## Out of scope

- Any change to what a rule says; every content fix belongs to the dependency
  Plans or a new Plan.
- Renumbering, renaming, or reordering the nine step headings, and in-file
  `Step N` references inside `change-workflow.md`.
- Hook command lines in `.agents/hooks.json`, `.claude/settings.json`, and
  `.codex/config.toml`; the child `pwsh` launches in
  `.agents/scripts/Build-WorktreeTarget.ps1` and
  `Invoke-CodeQualityMetricsHistory.ps1`; making the PreToolUse hook enforce
  `-NonInteractive`.
- Records under `Documents/Investigations/` (including `WorkflowIncidents.md`
  rows) and Plan files under `Documents/Plans/<Area>/`.
- Freeing session-context headroom, and splitting any paragraph Context item 3
  does not name.
- `Projects/Coretide/`.

## Acceptance criteria

- `git grep -n -e 'pwsh -NoProfile -File' -- '*.md'` matches nothing outside
  Plan files under `Documents/Plans/<Area>/`, and the four script sites print
  or quote the canonical form; root `AGENTS.md` no longer mentions older
  documented examples. When Design 4's stop fires for the part-1 `-ListRoutes`
  example, that site stays unchanged and is reported to the user, and the
  criterion holds for every other site.
- Searching `#### Step [0-9]` and `\bStep [1-9]\b|step-3\b|defer-step-4` under
  `.agents/`, root `AGENTS.md`, `.claude/`, and `.codex/` finds, outside
  `change-workflow.md`, only link anchors and files citing their own steps.
- The `Step and stage` definition no longer claims renumbering is local.
- Each split paragraph states the same rules as before; a coherence review of
  the diff finds no change of meaning.
- `Write-SessionWorkflowContext.ps1 -Part <n>` exits 0 for parts 1-4.
- The static-checks runner reports no failure, including `line-length`, links,
  and `review-round-scenarios`.

## Notes

Change Workflow tier: **Tier 1**. Trigger: mechanical documentation and
behavior-preserving wording (citations, command form in examples and printed
messages, sentence structure); the renamed `Pre-edit checks` values are read
only by agents, which a search confirmed. One stage: every edit is independent
of the others and the tree has nothing to build between them.

Source: a user-requested Change Workflow audit at `e1c6ef90f`, whose step
citation, command-form, and dense-paragraph findings this Plan records. The
user directed that the audit's issues be combined into shared Plan files;
running this Plan after the eight dependency Plans is the author's ordering.
