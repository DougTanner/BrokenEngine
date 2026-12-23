<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T01:21:04.050Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — no bounded way to pick a Plan by kind

## Context

Recorded symptom: "Main reads the whole Plan queue when the user asks for a kind
of Plan, such as a cleanup".

- 2026-12-22, `claude/6a016ffa-0030-4941-a0f7-a043048ca0b6`:
  `Get-NextPlanList.ps1 -Top 77` returned 9046 characters and a `git grep`
  listed every Plan's tier, while the selected Plan was row 17 of 77. Main also
  read the opening lines of every Engine, Game, and Tools Plan, another 15759
  characters.
- 2026-12-22, `claude/9077a0b4-0378-4a18-9d4f-c820702eb77f`:
  `Get-NextPlanList.ps1 -Top 76` with a header read per Plan returned 10197
  characters to pick one refactor Plan.
- 2026-12-22, `claude/f557aeb3-484b-4192-8843-d82f6c696923`: main dispatched a
  `locator` to classify the queue before the claim. Its brief lacked `Role` and
  `Governing paths`, and it returned rows for all 26 candidates when five were
  refactor or cleanup Plans.

Cause confirmed in the current tree, in two parts:

- `.agents/skills/next-plan/SKILL.md` `## Inputs` documents only bare, tier,
  full-path, and partial-path selection, and `## Steps` step 2 allows the
  listing only when the user asks to see the queue. A request for a kind of Plan
  has no documented route, so each session made one up.
- `.agents/skills/next-plan/scripts/Get-NextPlanList.ps1` builds each row from
  `path`, `state`, and the optional `agentCli`, `blockedBy`, `diagnostic`, and
  `claim`. It carries neither tier nor title, so the kind has to come from the
  Plan files. `-Top` always starts at the first row, so widening repeats every
  row already read.

Session provenance (machine-local; not reproducible after cleanup):

- Client: claude
- Conversation session ID: 7efa3c22-b7a2-4509-a265-78bfef961c36
- Worktree/branch UUID: f557aeb3-484b-4192-8843-d82f6c696923
- Session branch: claude/f557aeb3-484b-4192-8843-d82f6c696923
- Worktree: .claude\worktrees\BrokenEngine\f557aeb3-484b-4192-8843-d82f6c696923
- Landing ref: claude/f557aeb3-484b-4192-8843-d82f6c696923. Resolve it to the
  commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and review that commit, only when its diff is limited to that session's files.
  When the ref is gone or the command prints nothing, run it without `<ref>`.
- Run any review before `/cleanup-worktrees` removes that worktree.

## Design

The cause is confirmed above, so the transcript is not needed. Only if it proves
necessary, run `/next-plan-review <review ref>` in bounded friction mode with
the client and conversation session ID above.

Recommended: let the listing carry what decides the kind, and give the skill one
route that uses it. Titles in the current queue already say what each Plan does
("Remove duplicated protocols and unused state from WorktreeCli", "Use one
shader file for both wind spread pipelines"), so main can judge the kind from
them without opening a Plan or dispatching a `locator`.

1. `Get-NextPlanList.ps1`:
   - Add `tier` and `title` to every emitted row, read from the session
     worktree's copy of the Plan. Take the tier from `Split-FinalizePlanBytes`
     (`.agents/scripts/FinalizeWorkflowCommon.psm1`), as
     `Get-PlanSectionMetadata` in `Invoke-NextPlanClaim.ps1` does, and the title
     from the Plan's first `# ` heading without the `# `. Either is `null` when
     the file is absent or does not hold it. Read only the emitted rows' files.
   - Add `-Skip <n>`, default 0, which passes over that many visible rows before
     `-Top` applies. It is recommended over widening `-Top` alone because a
     second page then repeats nothing. Make `message` name the range shown, and
     `truncated` true only when visible rows remain after the page.
   - Bump `schemaVersion` to `broken-engine-next-plan-list/v3`. No script parses
     the current value.
2. `SKILL.md`:
   - `## Inputs`: add the kind selection ahead of the partial-match bullet.
     Words that describe a kind of Plan, such as a cleanup or a refactor, rather
     than part of a path, select the first `eligible` Plan in selection order
     whose listed title is of that kind. Reflect it in `argument-hint`.
   - `## Steps` step 2: also run the listing for a kind selection, with
     `-Top 20`, and go to the next page with `-Skip` only when no eligible row
     on this one fits. Main judges from `title` and `tier` alone, reads no Plan
     file, and dispatches no worker for it. Then step 3 claims that path with
     `-Plan`. When no page has a match, report that and claim nothing.
3. `references/claim-results.md` `## Reading the queue listing`: describe the
   two new row fields and `-Skip`.

Following root `AGENTS.md` `Instruction changes`, rewrite the existing sentences
instead of adding beside them. If the fix turns out to need a file outside
`## In scope`, surface it for re-planning.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/scripts/Get-NextPlanList.ps1`
- `.agents/skills/next-plan/references/claim-results.md`

## In scope

- `SKILL.md`: the `argument-hint` value, the `## Inputs` selection list, and
  `## Steps` step 2.
- `Get-NextPlanList.ps1`: the parameters, the module import the tier read needs,
  the row projection, and the `schemaVersion`, `message`, and `truncated` values
  of the success result.
- `claim-results.md`: the first paragraph of `## Reading the queue listing`.

## Out of scope

- WorktreeCli's `plan list` output and the scheduler's selection order.
- `Invoke-NextPlanClaim.ps1` and the bare, tier, path, and partial selections.
- A stored kind or category in Plan metadata, and any script that guesses the
  kind from words.
- The landed change the recording session produced.

## Risk tier and invariants

Tier 2: scoped tool behavior in one skill and its listing script, plus
instruction text that changes what agents do. It does not touch build or
bootstrap coordination; escalate if it does.

- The listing stays read-only apart from its existing private clone fetch, and
  keeps its failure codes, state counts, row order, and hiding of Plans locked
  to another CLI.
- No transcript path, transcript text, or home path enters the repository.

## Acceptance criteria

- `Get-NextPlanList.ps1` with no arguments returns the same rows as before, each
  with the `tier` and `title` its Plan file holds.
- Two pages, `-Top 20` and `-Skip 20 -Top 20`, together return the same paths in
  the same order as `-Top 40`, with no path repeated. A `-Skip` past the last
  row returns an empty `plans` array with `truncated` false.
- A row whose Plan file is missing from the worktree still appears, with `tier`
  and `title` `null`.
- Read from `SKILL.md` alone, a request for "a cleanup Plan" leads to one
  listing page at a time and one `-Plan` claim, with no Plan file read and no
  `locator`.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The preparation step still reads the claimed Plan in full, and the approval
summary shows it to the user before any edit, so a title that misleads is caught
there.
