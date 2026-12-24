<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T03:14:21.069Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/over-engineering-review and .agents/skills/coherence-review — clean review handoffs list every passed item in Decisive checks

## Context

Two workflow-incident keys report the same waste: a review that found little or
nothing still filled `Decisive checks` with the reasoning behind each item that
passed, and main had no use for it.

Owner `.agents/skills/over-engineering-review`, symptom "finder handoff with
zero candidates restates every kept check in Decisive checks":

- 2026-12-10, `claude/9f082500-6a6e-4117-9f3b-e7342bebf155`: a finder handoff
  with zero candidates listed each kept check with its justification.
- 2026-12-23, `claude/efa1885e-24e9-4996-b8e2-30d1e32873e8`: a finder handoff
  with zero candidates listed every kept check inline.
- 2026-12-23, `claude/f557aeb3-484b-4192-8843-d82f6c696923`: two finder
  dispatches with zero candidates each returned a justification per kept check.
- 2026-12-23, `claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99`: both finder
  handoffs of the run, zero candidates each, returned per-check reasoning.

Owner `.agents/skills/coherence-review`, symptom "handoff Decisive checks
enumerate source facts instead of citing path:line":

- 2026-12-10, `claude/c127c108-dad2-49f1-a720-594c77854adc`: a combined-mode
  handoff of about 4055 characters whose row for one acceptance criterion listed
  every fingerprint input instead of citing the fingerprint function.
- 2026-12-21, `claude/20016e29-7643-4f5d-8abd-317047f1aaf6`: a combined-mode
  round 1 handoff repeated the before/after wording comparison the implementer
  handoff already carried.
- 2026-12-23, `claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99`: both coherence-mode
  handoffs returned per-sentence proofs, for one Low finding and then a clean
  verdict.

The instruction text leaves the field open in all three places that govern it:

- `.agents/references/subagent-handoff.md` `## Handoffs` defines the field as
  `<command/read, observed verdict (exit code/counts if helpful)>`. It does not
  say how many rows a check takes, or that passed items stay out.
- `.agents/skills/over-engineering-review/SKILL.md` `## Handoff` states what the
  finder puts in every other shared field, but not in `Decisive checks`.
- `.agents/skills/coherence-review/SKILL.md` `## Handoff` mentions the field
  only for the triggered cleanup skills' "required decisive evidence".

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, and the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: 89ce23a1-c337-4c7f-9580-53ce1162c2b1
- Worktree/branch UUID: f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Session branch: claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Worktree: .claude\worktrees\BrokenEngine\f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Landing ref: claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99. Worktree reuse moves
  this branch past its landing, so never review the ref itself. Resolve it to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  and omit `<ref>` when the ref is gone or the command prints nothing. Review
  the result only when that commit is attributable to this session alone, never
  an aggregate or multi-session squash commit.
- Run any review before `/cleanup-worktrees` removes the worktree above.

## Design

First confirm that the three passages in `## Context` still read as described.
Only when the transcript is genuinely needed, run
`/next-plan-review <review ref>` in a new session in bounded friction mode, with
the review ref the provenance block defines, the client, and the conversation
session ID.

The author recommends one edit in the shared form, because both skills return
that form and the gap is in its field definition. In
`.agents/references/subagent-handoff.md` `## Handoffs`, rewrite the
`Decisive checks` line of the fenced form so that it says:

- one row per command, review pass, or criterion;
- the row holds what was checked, the observed verdict with counts, and the
  `path:line` ranges or output path that hold the detail;
- the row does not list the items that passed or the source facts behind them.

Row forms a skill's own `## Handoff` declares, such as one row per proposition,
stay as declared. The rule that a failure, timeout, or comparison carries its
observed value inline also stays.

The alternative is one sentence in each skill's `## Handoff`. It touches fewer
workers, but states the same rule twice and leaves other reviewers with the same
gap.

If root-causing shows that the fix lies outside `## In scope`, surface it for
re-planning instead of expanding scope.

## Critical files

- `.agents/references/subagent-handoff.md`

## In scope

- Confirming the cause as `## Design` states
- `.agents/references/subagent-handoff.md` `## Handoffs`: the `Decisive checks`
  line of the fenced form

## Out of scope

- The other fields of the shared form, the character cap, and the overflow rule
- `.agents/scripts/Invoke-SubagentStopHook.ps1` and
  `.agents/scripts/Invoke-Codex.ps1`, which match the field by its name
- The `## Handoff` sections, review steps, and finding rules of every skill
- The landed change the observing session produced
- Any transcript path or transcript text in the repository

## Risk tier and invariants

Tier 2: the trigger is an edit to an instruction file that changes agent
behavior, here what every delegated worker returns. The field keeps its name and
its place in the form, and every review still judges every region it judges now.

## Acceptance criteria

- An `/over-engineering-review` finder run over a session C++ change that yields
  zero candidates returns a handoff whose `Decisive checks` gives the inventory
  verdict and the regions searched with counts, names no individual kept check,
  and cites the inventory path under `Evidence`.
- A coherence-mode `/coherence-review` run over a clean instruction-file change
  returns a handoff whose `Decisive checks` has one row per review pass with its
  verdict and the reviewed line ranges, and no per-sentence proof.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The incident entries record no reproducing fixture. Any session change that
gives the two reviews nothing to report serves for the first two criteria.

`Documents/Plans/ChangeWorkflow/BoundCommentReviewHandoff.md` fixes a different
symptom, out-of-scope comments returned by `/comment-review`, and leaves the
shared form out of its scope. The two Plans can land in either order.
