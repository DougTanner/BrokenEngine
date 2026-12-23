<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T14:58:54.848Z","dependsOn":[],"tier":2} -->
# Fix: /comment-review — handoff reproduces whole comment blocks for term-only findings

## Context

Three sessions recorded the same friction against
`.agents/skills/comment-review`:

- 2026-12-11, `claude/e906c07a-55e1-4312-8be9-736ee93549ea`: finding F3, class
  `term`, reproduced a full five-line comment for a one-term change.
- 2026-12-19, `claude/1a3a1c02-94bb-42f3-9c3c-6146c2dea095`: one `term` finding
  on `DataPacker/Source/ExportJobs/Texture/Texture.h:67-73` returned the full
  current block and a full replacement block though one phrase changed.
- 2026-12-23, `claude/efa1885e-24e9-4996-b8e2-30d1e32873e8`: a second-round
  review returned findings F1 and F2 on the five-line comment at
  `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:130-134`. Both rows, F2
  a `term` finding, repeated the whole comment.

Each time the main session, which reads the handoff, received text the finding
did not concern, up to two copies per finding.

Root cause, confirmed in the current text: the workers followed the skill.

- `.agents/skills/comment-review/SKILL.md:63-66` (`## Handoff`) requires every
  finding's evidence slot to open with the flagged block's whole current
  comment text, whatever the class and however little changes.
- `.agents/skills/comment-review/references/worker.md:47-49` (step 4) defines
  the replacement as text that keeps every preserved fact, without saying which
  text it replaces, so a worker rewrites the whole block to be safe.

What uses the quote: only the main session. Commit
`816cad9d93199d472d1402937db65c8f77eb151c` added it because main had to open the
source file to judge a finding, which also loaded that directory's `AGENTS.md`
files. No script parses the quote or the replacement, and no other skill or
reference names either. `Find-CommentBlocks.ps1` is cited by the rule only for
how to strip the `//` marker, and does not read the handoff.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: claude
- Conversation session ID: 01d3abd1-8b28-4e3e-9515-c56d753a0ebb
- Worktree/branch UUID: efa1885e-24e9-4996-b8e2-30d1e32873e8
- Session branch: claude/efa1885e-24e9-4996-b8e2-30d1e32873e8
- Worktree: .claude\worktrees\BrokenEngine\efa1885e-24e9-4996-b8e2-30d1e32873e8
- Landing ref: claude/efa1885e-24e9-4996-b8e2-30d1e32873e8. The observing
  session records and lands this Plan itself, so resolve the review ref to the
  commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when the branch is gone or the command prints nothing.
  Review the result only when that commit's diff is limited to the observing
  session's files, never an aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above; it requires the conversation session ID above.

## Design

The author's recommendation is to make the quote and the replacement cover the
same text, and only the text the finding changes:

- In `SKILL.md` `## Handoff`, rewrite the evidence-slot paragraph so the slot
  opens with the current text of only the whole sentences the finding rewrites
  or deletes, in double quotes, with the `//` markers stripped as today, then
  gives the reason. The replacement stands in for exactly the quoted sentences,
  and `delete` removes exactly them.
- In the same paragraph, a finding whose sentences an earlier row already
  quotes names that row's ID in place of the quote.
- In `references/worker.md` step 4, state that the replacement covers the quoted
  sentences only, and keep the preserved-fact requirement.

Whole sentences are recommended over the bare term the first incident suggested,
because main must still judge the replacement without opening the source, which
is why the quote exists. A finding that concerns a whole block, such as a
`dense` rewrite or a full deletion, still quotes the whole block, because every
sentence in it changes. A rule limited to `term` findings is not recommended:
the same waste occurs for any class that changes one sentence of a long block.

The existing example row quotes a whole block that is wholly replaced, so it
stays correct under this form and needs no change.

Rewrite the existing sentences instead of adding a second rule beside them, as
root `AGENTS.md` `Instruction changes` directs. The transcript is not needed for
this fix; `/next-plan-review` with the provenance above is the fallback if the
confirmed cause is disputed.

## Critical files

- `.agents/skills/comment-review/SKILL.md`
- `.agents/skills/comment-review/references/worker.md`

## In scope

- `SKILL.md` `## Handoff`: the evidence-slot paragraph.
- `references/worker.md` `## Steps` step 4: what text the replacement covers.

## Out of scope

- The `Findings` row's slots, order, classes, and severities, and the
  `path:start-end` range, which keeps naming the whole block.
- `scripts/Find-CommentBlocks.ps1`, `references/comment-classes.md`, and every
  other skill's handoff.
- The code comments named in `## Context`.
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 2. The trigger is an edit to instruction files that changes agent behavior
(`.agents/references/risk-tiers.md` `### Risk tiers`). It does not reach a
script, a build, or another skill's contract.

Invariant: main can still accept or decline each finding from its row alone,
without opening the source file.

## Acceptance criteria

- One `/comment-review` dispatch, with a caller-supplied scope of a scratch
  header under `Temp/` holding one comment block of at least four true sentences
  of which exactly one uses a coined term, returns a `term` finding whose quote
  and replacement hold only that sentence. The incidents record no other setup.
- `SKILL.md` and `worker.md` agree on what text the quote and the replacement
  cover, and a full-block deletion or `dense` rewrite still quotes the whole
  block.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

- `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` owns the
  incident key this Plan replaces: owner `.agents/skills/comment-review`,
  symptom `handoff reproduces whole comment blocks for term-only findings`. Its
  three entry files were deleted when this Plan was created.
- No determinism, serialization, wire, threading, shader, or build exposure.
