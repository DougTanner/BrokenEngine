<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T02:26:27.991Z","dependsOn":[]} -->
# Fix: `.agents/scripts/Invoke-StaticChecks.ps1` — passing run prints all 12 per-check JSON records to main stdout

## Context

Three sessions recorded the same friction — passing runs of
`.agents/scripts/Invoke-StaticChecks.ps1` printing all 12 per-check JSON
records to main stdout on every call:

- 2026-12-04, `agy/ba4ef7a2-2e33-445b-99bb-cd6b24aa0773`:
  `Invoke-StaticChecks.ps1 -IncludeUntracked` (13 passing runs) delivered all 12
  per-check records per run; recorded bounding: return status, triggered count,
  and failed rows, keeping the full report in a receipt.
- 2026-12-04, `agy/6e0a5bfd-e542-4f94-bb76-57daa0a7dec3`:
  `Invoke-StaticChecks.ps1 -IncludeUntracked` (passing run) printed all 12
  per-check records to main stdout; recorded bounding: return verdict, triggered
  count, token delta, and failed or blocked rows while keeping full check rows
  in a receipt.
- 2026-12-04, `agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b`:
  `Invoke-StaticChecks.ps1 -IncludeUntracked` (9 passing calls) printed all 12
  check records inline on each run; recorded bounding: return status, triggered
  count, and failing rows while keeping all 12 check records in a receipt.

In the current tree, `.agents/scripts/Invoke-StaticChecks.ps1:58-60` documents
that the result document on stdout holds one `checks` row per check (triggered
or not), lines `1515-1530` unconditionally populate `$result.checks` with all
12 check rows, and `Complete-StaticChecks` (`:125-134`) writes the full
`$result` JSON to stdout on every exit, including passing runs (`:1538`).

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 5bd548aa-98c5-44fc-a30e-a97fba7a722e
- Worktree/branch UUID: ae61c632-8e8a-4c46-a109-e3c7e2415f0b
- Session branch: agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b
- Worktree: .agy\worktrees\BrokenEngine\ae61c632-8e8a-4c46-a109-e3c7e2415f0b
- Landing ref: agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b, which survives exactly
  as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review: the recording session
  is the observing session, and worktree reuse moves its branch past its
  landing, so the invoker never reviews the ref itself: it resolves the ref to
  the commit that added this Plan with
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
the provenance block above defines, supplying the recorded client (`agy`) and
the recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below (for example, returning concise summary fields and
any failing, blocked, or report-only token-delta rows on stdout while writing
the full per-check report to a gitignored receipt path when needed, preserving
existing exit codes and caller contracts). If root-causing shows the fix lies
outside that boundary, surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/scripts/Invoke-StaticChecks.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/scripts/Invoke-StaticChecks.ps1` (header documentation,
  `Complete-StaticChecks`, and the result assembly block around lines
  `1515-1539`)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — `.agents/scripts/Invoke-StaticChecks.ps1`
output contract); escalate if the fix reaches build/bootstrap coordination.
Never embed transcript paths or home paths. Preserve read-only-sandbox safety
and existing exit codes (`0` pass, `1` fail/error, `2` blocked). No C++,
shader, determinism/CRC, serialization, wire, build, or live `/agent-harness`
exposure.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  a passing `Invoke-StaticChecks.ps1 -IncludeUntracked` run no longer prints
  all 12 per-check JSON records to stdout, while preserving the run verdict,
  triggered check count, any report-only token delta, and full details for any
  failing or blocked rows
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- Independent minor file overlap with
  `Documents/Plans/ChangeWorkflow/HardenChangeWorkflowGuardrails.md` and
  `Documents/Plans/ChangeWorkflow/SweepStaticCheckClassification.md` (which
  touch `.agents/scripts/Invoke-StaticChecks.ps1` for different checks); no
  directional dependency exists.
- `.agents/skills/sweep/scripts/Invoke-Sweep.ps1:356-357` checks only
  `$LASTEXITCODE` and prints stdout on non-zero exit.
