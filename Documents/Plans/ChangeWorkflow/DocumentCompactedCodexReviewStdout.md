<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T15:58:54.901Z","dependsOn":[],"tier":2} -->
# Fix: codex-bridge.md — compacted review stdout is mistaken for malformed

## Context

Incident key: owner `.agents/references/codex-bridge.md`; symptom "Compact PASS
stdout omits Decisive checks by design, causing main to misclassify completed
results as malformed". Its three recorded entries:

- 2026-12-13, session branch `agy/b5debd65-315f-4505-996f-e49e6e00b3a0`,
  `Invoke-Codex.ps1 -Skill external-skill-creator -Mode validate`: both
  completed PASS receipts omitted `Decisive checks` from stdout while the saved
  handoffs held it at line 4; main judged them malformed and redispatched two
  native reviewers.
- 2026-12-17, session branch `agy/7d510055-568c-4ced-affd-1a6e3fb7986a`, same
  selector: three completed PASS receipts omitted `Decisive checks` from stdout
  while the out file held it at line 4; main ran three unnecessary native
  reviewer fallbacks.
- 2026-12-19, session branch `claude/a855f087-b0ce-4d18-9972-41739560c1d2`,
  `Invoke-Codex.ps1 -Skill repo-code-review`: a completed PASS printed a handoff
  without `Decisive checks` and `Evidence`; main read the whole saved out file
  and searched the launcher to confirm the result was complete.

Root cause, confirmed in the current tree:

- The launcher compacts on purpose. `.agents/scripts/Invoke-Codex.ps1` `.NOTES`
  (lines 31-40) states that review routes compact shared-handoff results that
  pass or request changes, that the full handoff stays verbatim at `outFile`,
  and that a dropped section, such as a `Decisive checks` row, is read there
  when a kept row cites it. `Format-CodexStdout` implements this: it always
  drops `Changed files`, `Build required`, and `Evidence`, and drops
  `Decisive checks` except in the cases `.NOTES` lists.
- `.agents/references/codex-bridge.md`, the document main follows, never says
  so. `## Steps` step 3 says only that `.NOTES` owns stdout, step 5 says to
  proceed on `completed`, and the first `## Rules` bullet counts a `completed`
  result main judges malformed as a run failure, with "leaked notes or wrong
  task" as its only examples. The shared form in
  `.agents/references/subagent-handoff.md` `## Handoffs` calls its fenced fields
  "the whole return", so a result missing some of them looks malformed, and the
  single-run fallback then dispatches a native `reviewer`.

Session provenance (machine-local; not reproducible after cleanup). These fields
name the session that observed the third entry and recorded this Plan:

- Client: claude
- Conversation session ID: 6e163530-5d3e-4da3-b3de-814676747ce0
- Worktree/branch UUID: a855f087-b0ce-4d18-9972-41739560c1d2
- Session branch: claude/a855f087-b0ce-4d18-9972-41739560c1d2
- Worktree: .claude\worktrees\BrokenEngine\a855f087-b0ce-4d18-9972-41739560c1d2
- Landing ref: claude/a855f087-b0ce-4d18-9972-41739560c1d2, which survives
  exactly as long as the worktree above. Worktree reuse moves that branch past
  its landing, so never review the ref itself: resolve the commit that added
  this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and pass that commit to `/next-plan-review`. When the ref is gone or the
  command prints nothing, run it with `<ref>` omitted. Review the result only
  when its diff is limited to the observing session's files, never an aggregate
  or multi-session squash commit.
- Run any review before `/cleanup-worktrees` removes the worktree above; it
  requires the conversation session ID above.

## Design

Recheck the root cause above against the current tree; the transcript should not
be needed. Only if it is, run `/next-plan-review <review ref>` in bounded
friction mode in a new session, with the review ref, client, and conversation
session ID from the provenance block.

Recommended fix: correct the gap where main decides whether a result is usable,
by rewriting existing text in `.agents/references/codex-bridge.md` rather than
adding a section.

- In `## Steps` step 5, state that `completed` review stdout is compacted by
  design, so shared-handoff fields missing from it (such as `Decisive checks` or
  `Evidence`) are expected and the result is complete; accept it as printed, and
  read a missing field from the receipt's `outFile`, that field only, when a
  kept row cites it.
- In the first `## Rules` bullet, make the "malformed" judgment exclude fields
  missing through that compaction, by pointing at step 5 instead of repeating
  it.

Leave which fields are kept or dropped to `Invoke-Codex.ps1` `.NOTES`, cited and
not copied, because the launcher owns that list. Write-capable worker routes
print the out file verbatim, so the new wording covers review runs only. The
alternative of printing the full handoff is not recommended: compaction is the
launcher's documented behavior and keeps review output out of main's context.

If root-causing shows the fix lies outside `## In scope`, surface it for
re-planning instead of expanding scope.

## Critical files

- `.agents/references/codex-bridge.md`
- `.agents/scripts/Invoke-Codex.ps1` (`.NOTES` and `Format-CodexStdout`;
  read-only contract the new wording must agree with)

## In scope

- Confirming the root cause as `## Design` states
- `.agents/references/codex-bridge.md` `## Steps` step 5 and the first bullet of
  `## Rules`, plus step 3's sentence naming what `.NOTES` owns if the statement
  fits better there

## Out of scope

- Any change to `Invoke-Codex.ps1`, including which fields it keeps or drops
- `.agents/references/subagent-handoff.md` and
  `.agents/references/subagent-reporting.md`
- The fallback rules for runs that really are `failed` or `malformed`, or that
  return leaked notes or the wrong task
- The landed change the observing session produced
- Unrelated skills and scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants

Tier 2. Trigger: an edit to an instruction file covered by root `AGENTS.md`
`Instruction changes` that changes agent behavior (main stops treating a
compacted result as a run failure). Escalate if the fix reaches build/bootstrap
coordination.

- The document and `Invoke-Codex.ps1` `.NOTES` agree on what review stdout holds
  and when to read `outFile`.
- A result with leaked notes or the wrong task still counts as a failure.

## Acceptance criteria

- `.agents/references/codex-bridge.md` states that `completed` review stdout is
  compacted by design, that missing shared-handoff fields do not make it
  malformed, and that a missing field is read from `outFile` by field only when
  a kept row cites it.
- The recorded symptom no longer follows from the text: applying the edited
  `## Steps` and `## Rules` to a `completed` PASS result without
  `Decisive checks` and `Evidence` leads to proceeding, with no native
  `reviewer` fallback, no whole read of the out file, and no launcher search.
- The document copies no list of kept or dropped fields from the launcher.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

- No determinism/CRC, serialization, wire, replay, shader, or build exposure; no
  build is required.
- `Documents/Plans/ChangeWorkflow/Agent3dAssetPipelineSkills.md` cites
  `codex-bridge.md` only as a referenced input, so no dependency is needed.
