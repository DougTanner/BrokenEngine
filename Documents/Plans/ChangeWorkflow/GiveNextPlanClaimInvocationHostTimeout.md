<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T23:52:26.221Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/next-plan` — documented `Invoke-NextPlanClaim.ps1` invocation gives no host timeout though the claim runs past the 120 s shell default

## Context
Incident key: owner `.agents/skills/next-plan`, symptom "documented
`Invoke-NextPlanClaim.ps1` invocation gives no host timeout though the claim
runs past the 120 s shell default". Rows:

- 2026-12-06, `claude/9ee39260-9b87-48ef-aae4-8b844637dbe4`: `/next-plan` step 3
  `Invoke-NextPlanClaim.ps1 -Plan` at the default host timeout moved to the
  background after 120 s and finished at about 173 s; the final claim refresh,
  run with an explicit 600000 ms timeout, took about 134 s. Worked around with
  an empty output read and an idle turn waiting for the background
  notification.
- 2026-12-06, `claude/b9a8de05-cef7-4a1b-bd67-1a32f4e503d8`: step 3
  `Invoke-NextPlanClaim.ps1 -Plan` ran about 138 s, past the 120 s default
  foreground timeout, and moved to the background; an early output read came
  back empty and one turn was lost waiting. Later refreshes with an explicit
  600000 ms timeout ran 32 s and 83 s.
- 2026-12-06, `claude/98cfa112-29de-41d3-92fc-d5900cbafcd6`: step 3
  `Invoke-NextPlanClaim.ps1 -Plan` at the default 120 s host timeout moved to
  the background. Cost: an empty output read, a tool load, and an extra turn;
  the retry needed timeout 600000.

Current source: `.agents/skills/next-plan/SKILL.md` step 3 gives the claim
invocation (bare, `-Tier N`, or `-Plan '<path>'`) with no host shell timeout.
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` sets
`$landingWaitBudgetMs=300000` (about line 262) as its landing-lock wait budget,
so one claim call can legitimately run longer than the 120 s shell default
before it adds any other work.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 7f26f82e-83ca-4706-ad27-dd1d93fbfbc0
- Worktree/branch UUID: 98cfa112-29de-41d3-92fc-d5900cbafcd6
- Session branch: claude/98cfa112-29de-41d3-92fc-d5900cbafcd6
- Worktree: .claude\worktrees\BrokenEngine\98cfa112-29de-41d3-92fc-d5900cbafcd6
- Landing ref: claude/98cfa112-29de-41d3-92fc-d5900cbafcd6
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

The author recommends first deciding whether the claim's run time is expected
(landing-lock wait plus primary synchronization inside `$landingWaitBudgetMs`)
or avoidable. When expected, the likely fix is a host timeout on step 3's
documented invocation that covers the script's worst-case run, named by
reference to the owning script variable rather than copying its value; when
avoidable, the fix lies in the script's wait path instead.

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `.agents/skills/next-plan/SKILL.md`
  step 3 (the claim invocation and its timeout guidance) and the landing-wait
  path of `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
  (`$landingWaitBudgetMs` and `Wait-ForLandingLockClear` callers)

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo
- Other claim-refresh call sites outside step 3 unless the root cause shows
  they share the same fix

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: the `/next-plan` claim invocation and
possibly its script's wait path); escalate if the fix reaches build/bootstrap
coordination or the scheduler lock contract. Never embed transcript paths or
home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  a step 3 claim run as documented completes in the foreground without being
  moved to the background by the host shell timeout
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes
- A fourth row under owner `.agents/skills/next-plan`, dated 2026-12-06 from
  session `claude/340a7040-d3cd-4457-99c2-f1edf66b49bd`, records the same
  observation under the differently worded symptom "Claim call exceeds the host
  default shell timeout and moves to the background".
