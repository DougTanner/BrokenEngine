<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T00:07:09.188Z","dependsOn":[],"tier":2} -->
# Fix: .agents/scripts/Invoke-Codex.ps1 — CheckModels passes while the Codex usage limit is exhausted, so launches fail afterward

## Context
- 2026-12-06, claude/98cfa112-29de-41d3-92fc-d5900cbafcd6, selector
  `Invoke-Codex.ps1 -CheckModels` then `-Skill plan-audit` and
  `-Skill plan-simplicity-review` launches: `-CheckModels` returned status
  `pass`, then both launches returned `failed` with reason `codex exited 1:
  usage limit` and `noRetry` false; cost: two launch-plus-`-Wait` cycles and a
  `.agents/references/codex-bridge.md` `## Rules` read before the native
  `reviewer` fallback.
- 2026-12-07, claude/7a73b731-747a-45c1-ad01-f1e90d7aa7fd, selector
  `-CheckModels` then `-Skill glsl-review` and
  `-Skill coherence-review -Mode coherence`: `-CheckModels` returned status
  `pass` with both model slugs available; both launches returned `failed`,
  reason `codex exited 1` usage limit; cost: three `Temp/` brief files, two
  launches, two waits, and a `codex-bridge.md` `## Rules` read before the
  native `reviewer` fallback.
- 2026-12-07, claude/134b5f15-dd4e-48a2-8ad1-5665009182bc, selector
  `-CheckModels` then both Plan review launches: `-CheckModels` returned status
  `pass`, then both launches failed with usage limit reached; cost: two
  launches, two background `-Wait` cycles, and two receipt reads before the
  native `reviewer` fallback.

Observed behavior in the current tree: the `-CheckModels` branch of
`.agents/scripts/Invoke-Codex.ps1` (the `if ($PSCmdlet.ParameterSetName -ceq
'CheckModels')` block) runs only `codex debug models` and compares each
`$presets` slug against that catalog; nothing in it observes the account's
usage limit, so `status: pass` says nothing about whether a launch can run.
`.agents/references/codex-bridge.md` `## Steps` step 1 proceeds on `pass`, and
`## Rules` recognizes an exhausted usage limit only after a launch fails, from
the run and stderr records.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 3197b2ab-9d69-488c-acfd-2849b1c9470d
- Worktree/branch UUID: 134b5f15-dd4e-48a2-8ad1-5665009182bc
- Session branch: claude/134b5f15-dd4e-48a2-8ad1-5665009182bc
- Worktree: .claude\worktrees\BrokenEngine\134b5f15-dd4e-48a2-8ad1-5665009182bc
- Landing ref: claude/134b5f15-dd4e-48a2-8ad1-5665009182bc, which survives
  exactly as long as the worktree recorded above.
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

The author recommends first establishing whether the Codex CLI exposes the
account's remaining usage without spending a model turn; whether
`-CheckModels` can detect an exhausted limit cheaply, or whether the bridge
should instead fall back at once on the first launch failure whose reason
names the usage limit, is the executing session's decision from that evidence.

## Critical files
- `.agents/scripts/Invoke-Codex.ps1`
- `.agents/references/codex-bridge.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the `-CheckModels` branch and its
  `.NOTES` description in `.agents/scripts/Invoke-Codex.ps1`, and to
  `## Steps` step 1 and `## Rules` in `.agents/references/codex-bridge.md`

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  with the Codex usage limit exhausted, the bridge detects it no later than the
  first launch and sends every routed review to the native `reviewer` without
  further Codex launches or `-Wait` cycles
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
