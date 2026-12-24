<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T02:35:45.180Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/comment-review — its handoff returns changed regions and out-of-scope comments to main

## Context

`/comment-review` reviews the comment blocks a session changed. Three sessions
report handoffs that also carried material main had no use for:

- 2026-12-10, `claude/9f082500-6a6e-4117-9f3b-e7342bebf155`: for a session scope
  of one block, the handoff carried the full changed-region list, history
  trigger-word hits on out-of-scope blocks, and a routing note about reuse.
- 2026-12-11, `claude/ddf5955a-927e-4945-a074-f29097927039`: a round 3 `PASS`
  listed eight pre-existing out-of-scope blocks under `Residuals`, none an
  actionable blocker, and restated earlier decisions.
- 2026-12-23, `claude/237f78e2-c3b3-473f-b474-de05b6de36d3`: a closing handoff
  returned per-sentence checks and six out-of-range blocks.

No entry measured the character cost.

Two parts of the skill's text explain this:

- `.agents/skills/comment-review/references/worker.md` `## Rules` tells the
  worker to "Report a pre-existing comment outside them as a residual", where
  "them" is the blocks step 2 kept. Step 2 has already dropped every session
  block without `overlapsRegion` true, so this rule brings the dropped blocks
  back into the handoff. It also disagrees with the shared form in
  `.agents/references/subagent-handoff.md` `## Handoffs`, whose `Residuals`
  field is an actionable blocker or `none`.
- `.agents/skills/comment-review/SKILL.md` `## Handoff` declares the
  `Blocks scanned` line and the `Findings` row, but does not say what
  `Decisive checks` and `Residuals` hold. Nothing there excludes changed-region
  lists or per-sentence checks.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, and the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: c47f2432-b1a2-493f-ad2d-5af8b3f31726
- Worktree/branch UUID: 237f78e2-c3b3-473f-b474-de05b6de36d3
- Session branch: claude/237f78e2-c3b3-473f-b474-de05b6de36d3
- Worktree: .claude\worktrees\BrokenEngine\237f78e2-c3b3-473f-b474-de05b6de36d3
- Landing ref: claude/237f78e2-c3b3-473f-b474-de05b6de36d3. Worktree reuse moves
  this branch past its landing, so never review the ref itself. Resolve it to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  and omit `<ref>` when the ref is gone or the command prints nothing. Review
  the result only when that commit is attributable to this session alone, never
  an aggregate or multi-session squash commit.
- Run any review before `/cleanup-worktrees` removes the worktree above.

## Design

First confirm that the two passages in `## Context` still read as described.
Only when the transcript is genuinely needed, run
`/next-plan-review <review ref>` in a new session in bounded friction mode, with
the review ref the provenance block defines, the client, and the conversation
session ID.

The author recommends these two edits, because the first removes the instruction
that causes the out-of-scope rows and the second states what the open fields
hold:

1. In `references/worker.md` `## Rules`, replace the bullet that starts "Raise
   fresh findings only on the blocks step 2 kept" with one rule: classify and
   report only the blocks step 2 kept, and leave every other scanner row out of
   the handoff.
2. In `SKILL.md` `## Handoff`, extend the closing sentence about
   `Changed files` and `Build required` to cover the other two fields:
   `Decisive checks` holds one scanner row with its `status` and the count of
   blocks step 2 kept, plus, on a retest, one verdict row per earlier finding;
   `Residuals` holds a blocker or `none`. Longer check detail goes to a cited
   `Temp/` file under the shared form's overflow rule.

The trade-off is that a defective comment the session did not touch is no longer
mentioned. A caller-supplied sweep still finds it, because `WholeFile` mode
keeps every block.

If root-causing shows that the fix lies outside `## In scope`, surface it for
re-planning instead of expanding scope.

## Critical files

- `.agents/skills/comment-review/SKILL.md`
- `.agents/skills/comment-review/references/worker.md`

## In scope

- Confirming the cause as `## Design` states
- `.agents/skills/comment-review/references/worker.md` `## Rules`: the bullet on
  fresh findings and pre-existing comments
- `.agents/skills/comment-review/SKILL.md` `## Handoff`: what `Decisive checks`
  and `Residuals` hold

## Out of scope

- `scripts/Find-CommentBlocks.ps1`, its result schema, and which blocks step 2
  keeps
- The `Findings` row form, the comment classes, and their severities
- The shared handoff form and the `Residuals` definitions of other review skills
- The landed change the observing session produced
- Any transcript path or transcript text in the repository

## Risk tier and invariants

Tier 2: the trigger is an edit to skill instruction files that changes agent
behavior, here what the reviewer returns. Every block step 2 keeps is still
classified, and every finding on one is still reported.

## Acceptance criteria

- A session-changed `/comment-review` run over a change to one comment, in a
  file that also holds an unchanged comment with a history trigger word, returns
  a handoff that names no block outside step 2's kept set, lists no changed
  regions, and has `Residuals` `none`.
- The same run still reports a finding for a defect placed in the changed
  comment.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The incident entries record no reproducing fixture. The first criterion's setup
follows from the scanner's `overlapsRegion` filter, not from a recorded run.
