<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T16:33:38.978Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main searches source itself to settle a review finding instead of a locator row

## Context
Three workflow-incident entries recorded the same symptom during `/next-plan`
runs: while deciding review findings, main ran its own searches, diffs, or
repeat reads of repository source instead of getting one evidence row per
finding from a `locator`, so the raw output entered the main context.

- 2026-12-10, session branch `claude/9f082500-6a6e-4117-9f3b-e7342bebf155`:
  main ran Grep over `Engine/Source/Main.cpp` for allocation suppression and
  over `Engine/Source/AGENTS.md` for allocation rules while deciding a C++
  review finding (two searches plus a bounded read). Bounding noted: one
  locator evidence row citing the `Main.cpp` and `AGENTS.md` lines.
- 2026-12-10, session branch `claude/eef2e9df-5d8f-4afa-8208-d3f4274680fb`:
  main ran Grep for publish-identity variable setters and path-formatting calls
  in DataPacker `Main.cpp` while deciding round-2 and round-3 C++ findings; the
  search output entered main context. Bounding noted: a locator returning the
  setter, format, restore, and prevailing-pattern sites as `file:line` rows.
- 2026-12-11, session branch `claude/e906c07a-55e1-4312-8be9-736ee93549ea`:
  main ran `git diff`/`git show` over the Water shader `AGENTS.md`,
  `CameraBase.cpp`, `WaterDisplacement.comp`, and `RenderTargetTextures.cpp`,
  and made second bounded reads of the Water `AGENTS.md` and
  `WaterDisplacement.comp`, during review round 1-2 decisions; the diffs and
  repeat reads entered main context. Bounding noted: rely on the review
  handoffs and have a locator return one baseline-to-round-head comparison per
  unresolved finding.

The general rule already exists:
`.agents/references/change-workflow.md` `### Resolving Ambiguity` limits main
to one small bounded read per path per checkpoint span and directs every other
read, search, diff, or comparison of repository source to a `locator`. The
`/next-plan` steps whose Change Workflow runs carry review rounds (step 5 Plan
review, and step 8 implementation, which reaches the Review and resolve
correctness step) neither mention `locator` nor route to that section, and
nothing there names the per-finding locator row as the expected settling
evidence. Which of these is
the actual cause is unconfirmed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: b0f45ec9-b282-4d7c-a325-93c9b08b6ef4
- Worktree/branch UUID: e906c07a-55e1-4312-8be9-736ee93549ea
- Session branch: claude/e906c07a-55e1-4312-8be9-736ee93549ea
- Worktree: .claude\worktrees\BrokenEngine\e906c07a-55e1-4312-8be9-736ee93549ea
- Landing ref: claude/e906c07a-55e1-4312-8be9-736ee93549ea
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
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The author recommends first checking whether a script or step result can make
the locator route the default when main decides a review finding (per the root
`AGENTS.md` Instruction changes directive, preferring a program-decided rule
over prose), and otherwise rewriting the existing `/next-plan` review-round
text rather than adding a parallel rule.

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/change-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `.agents/skills/next-plan/SKILL.md`
  `## Steps` steps 5 and 8 and `.agents/references/change-workflow.md`
  `### Resolving Ambiguity`

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo
- The review skills' own finding formats and the `locator` role definition

## Risk tier and invariants
Expected Tier 2 (instruction-file edit that changes agent behavior, per
`.agents/references/risk-tiers.md`); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  a `/next-plan` run deciding review findings gets settling evidence from
  review handoffs or per-finding `locator` rows, with no main-session search,
  diff, or repeat read beyond what `### Resolving Ambiguity` permits
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
