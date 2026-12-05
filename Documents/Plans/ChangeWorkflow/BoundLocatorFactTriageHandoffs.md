<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T16:38:34.384Z","dependsOn":[]} -->
# Fix: `.agents/skills/next-plan` — `locator` handoff returns lengthy excerpts instead of shortest settling quotes and citations

## Context

Three distinct session branches received oversized `locator` handoffs carrying
multi-line source blocks or lengthy excerpts instead of the shortest settling
quotes and `file:line` citations when main delegated finding-triage lookups:

- 2026-12-04, `agy/f505ada9-d076-4ad9-a826-c771716c5809`, selector: `locator`
  for `ADV001`; observed: 7,323 chars entered main; bounding: return shortest
  excerpts establishing the continuity contract and acceptance criterion, with
  `file:line` citations for the two origin calculations.
- 2026-12-05, `agy/c9df3e6c-d08d-4a43-8d12-e71925c6b9f9`, selector: `PA-F-001`
  `locator` lookup; observed: 3,270 chars entered main; bounding: return
  decisive stdout condition at `Common/Log/Log.cpp:126-132` and `file:line`
  citations for flush and callers.
- 2026-12-05, `agy/b4104aa2-fc3f-41d9-9931-f781b2e50706`, selector: Plan-review
  fact `locator` for `PA-F-001`, `PA-F-004`, `PA-F-008`; observed: 5,287 chars
  of multi-line source blocks entered main; bounding: return one verdict per
  finding ID with decisive `file:line` citations.

In the current tree, `.agents/agents/locator.md:9-13` (and its parallel
definitions `.claude/agents/locator.md:9-13` and `.codex/agents/locator.toml:3`)
already ask for one shortest settling quote with `file:line` and no caller
lists or source blocks, but `.agents/references/subagent-handoff.md:10-12`
exempts `locator` from the shared handoff form and its 4,000-character cap, and
`.agents/references/change-workflow.md:160-163` (`### Resolving Ambiguity`)
gives no compact per-finding return shape for multi-finding fact-triage
lookups.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: 931c66cc-e118-48e8-9079-30a9646c0972
- Worktree/branch UUID: b4104aa2-fc3f-41d9-9931-f781b2e50706
- Session branch: agy/b4104aa2-fc3f-41d9-9931-f781b2e50706
- Worktree: `.agy\worktrees\BrokenEngine\b4104aa2-fc3f-41d9-9931-f781b2e50706`
- Landing ref: `agy/b4104aa2-fc3f-41d9-9931-f781b2e50706`
  The review ref the invoker passes to `/next-plan-review` resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- Documents/Plans/ChangeWorkflow/BoundLocatorFactTriageHandoffs.md`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: `agy` review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below so `locator` fact-triage handoffs stay bounded (under the shared
cap or with a concise per-finding verdict/quote-plus-citation contract) and do
not paste multi-line source blocks into main. If root-causing shows the fix
lies outside that boundary, surface it for re-planning instead of expanding
scope.

## Critical files

- `.agents/agents/locator.md`
- `.claude/agents/locator.md`
- `.codex/agents/locator.toml`
- `.agents/references/subagent-handoff.md`
- `.agents/references/change-workflow.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/agents/locator.md`, `.claude/agents/locator.md`, and
    `.codex/agents/locator.toml` (kept parallel for the `locator` role's return
    constraint)
  - `.agents/references/subagent-handoff.md` (`## Handoffs` `locator` cap or
    overflow rule if needed)
  - `.agents/references/change-workflow.md` (`### Resolving Ambiguity`
    `locator` fact-triage brief requirement if needed)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo
- `/verify-external-claims` handoff format (owned separately by
  `FixVerifyExternalClaimsHandoffRepeatsProof.md`)

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior across role definitions and workflow
handoff references); escalate if the fix reaches build/bootstrap coordination.
Never embed transcript paths or home paths. Keep the three client role
definitions (`.agents/agents/locator.md`, `.claude/agents/locator.md`,
`.codex/agents/locator.toml`) parallel.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  the `locator` role contract and finding-triage brief instructions bound
  `locator` returns to shortest settling quotes (or one verdict per finding ID)
  plus `file:line` citations within the shared handoff character cap, rejecting
  multi-line source blocks unless explicitly requested
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- No harness, determinism, serialization, or build exposure; role definitions
  and workflow instructions only.
