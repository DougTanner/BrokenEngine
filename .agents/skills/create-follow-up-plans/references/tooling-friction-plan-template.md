# Tooling-friction Plan template

Draft a tooling-friction Plan body from this template. Its `Worktree` line is a
profile-relative locator, never an absolute path, and no transcript path or
transcript text ever enters the body.

```markdown
# Fix: <incident owner> — <one-line symptom>

## Context
<One line per incident entry: date, session branch, selector, observed
output/behavior, what was repeated or worked around. No transcript text.>

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:
- Client: claude | codex | agy
- Conversation session ID: <lowercase uuid on Claude (from
  CLAUDE_CODE_SESSION_ID) or agy (root ID via Resolve-AgentAgyParentSession
  from ANTIGRAVITY_CONVERSATION_ID), used as /next-plan-review's override;
  none on Codex (uses bounded commit-window discovery); never substitute the
  worktree UUID>
- Worktree/branch UUID: <lowercase uuid, the same one the Session branch and
  Worktree lines carry — selection evidence only, never production proof>
- Session branch: <claude|codex|agy>/<uuid>
- Worktree: <profile-relative locator, e.g. .claude\worktrees\<repo>\<uuid>
  or .agy\worktrees\<repo>\<uuid> — never an absolute path, so no home prefix
  enters the public repo>
- Observed in an earlier session: <omit this line entirely when the session
  recording this Plan is the session that observed the friction. Otherwise
  state that the fields above are the observing session's, and give that
  session's landed commit hash, never its branch, which worktree reuse moves
  past the landing — required on Codex for commit-window discovery.>
- Review target: when `Observed in an earlier session` is present, pass that
  line's landed commit hash to `/next-plan-review`. When it is absent (the
  recording session is the observing session), pass this Plan's path
  (`Documents/Plans/<Area>/<Name>.md` or
  `Projects/<Project>/Documents/Plans/<Area>/<Name>.md`); `/next-plan-review`
  resolves it to the commit that added this Plan in its owning repository. A
  periodic Plan-history squash or a landing that deletes a similar file can
  make that lookup return an unrelated commit, so review the resolved commit
  only when it is attributable to the observing session recorded above alone
  (its diff limited to that session's files); never review an aggregate or
  multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Codex discovery requires a registered worktree, and Claude or agy review
  requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review target>` in bounded friction mode, with the review
target the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review target only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

## Critical files
- <each concrete file involved — these files are the authorized fix boundary>

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to <the files named above, naming
  sections/functions when the observed symptom already identifies them>

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
```
