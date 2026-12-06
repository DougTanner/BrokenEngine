<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:01:44.446Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/next-plan` — main reads the whole `WorkflowIncidents.md` to record one incident row, and no rule bans main reading a whole large file

## Context
- 2026-12-06, b7b04f2a run B: to append one row, main read the whole
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` (about 42k
  characters entered main, about 21k tokens of context). The file is about
  138 KB at d2d7902ff and grows by one row per incident.
- The same symptom was recorded twice before under the incident key
  `.agents/skills/next-plan` / "main reads full WorkflowIncidents.md to match
  keys instead of querying counts and appending at tail": 2026-11-26 on
  agy/b4fa1a59-32a9-406a-bc97-2a13634c6bdc (about 38k characters read) and
  2026-11-28 on claude/96fc49bb-8822-409c-925b-79307fb67929 (7,161 characters
  read with a line limit). b7b04f2a is the third distinct session branch.
- What routes main there: `.agents/skills/next-plan/references/run-checkpoint.md`
  `## Follow-up routing` and `.agents/skills/next-plan-review/SKILL.md`
  `## Handoff` have main record each accepted finding "as its header directs".
  The ledger header has main add its own row, reuse a matching symptom
  verbatim, update its own session's existing row in place, and dispatch
  `/create-follow-up-plans` at a key's third row. Each of those needs the
  existing rows, and no script returns them, so main reads the file. The
  static-checks `workflow-incidents` row (`Invoke-StaticChecks.ps1`
  `Invoke-WorkflowIncidentsCheck`) only validates the table after the edit.
- No existing rule bans it: `.agents/references/change-workflow.md`
  `### Resolving Ambiguity` delegates reads to a `locator` only "to settle a
  finding, residual, ambiguity, or check result", and root `AGENTS.md`
  bounded reading covers only a citation that names a `##` section. Nothing
  says main never reads a whole large file. The user, recording this
  occurrence, called main reading large files directly a bug that the
  repository should already ban explicitly.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- b7b04f2a run B — Client: claude;
  Conversation session ID: fcfed1c4-8d55-46a7-ad7f-4bcf4b9ec74b;
  Worktree/branch UUID: b7b04f2a-1867-4010-b1b6-6e22790dec7f;
  Session branch: claude/b7b04f2a-1867-4010-b1b6-6e22790dec7f;
  Worktree: .claude\worktrees\BrokenEngine\b7b04f2a-1867-4010-b1b6-6e22790dec7f
- Observed in an earlier session: every entry above is an observing session's,
  not the recording session's. The recording session did not attribute each
  observing session's landed commit hash; the reviewing session resolves it
  from that session's landings on primary and passes that hash as the review
  ref, never the observing branch, which worktree reuse moves past its
  landing.
- Landing ref: the recording session's branch
  claude/dfd806c6-114c-4c20-81ae-eabf93bd0e71, which survives exactly as long
  as its worktree. To find the commit that added this Plan, run
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when the ref is gone or the command prints nothing; review a
  result only when it is attributable to one session alone, never an aggregate
  or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktrees recorded
  above: Claude review requires the conversation session IDs above.

## Design
First confirm from the current tree that the ledger header and the two routing
sentences above are the only instructions that send main into the file. Only
when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below; if the fix lies outside it, surface it for re-planning instead
of expanding scope.

The author recommends two parts:

1. Make the wrong action unnecessary: a repository script under
   `.agents/scripts/` that takes owner, symptom, date, session branch, and
   evidence, appends the row or updates the session's own row for that key in
   place, lists the existing symptoms for that owner when no symptom matches
   (so main can reuse one verbatim), and returns the key's distinct-branch row
   count, which tells main when the third row triggers
   `/create-follow-up-plans`. The ledger header and the two routing sentences
   send main to the script instead of the file.
2. Add one explicit ban where every main session reads it: main never reads a
   whole large file (ledgers, logs, transcripts, review outputs, or source);
   it reads one bounded section, or has a `locator` or a script return the
   rows it needs. The size threshold, if one is needed, lives once in the
   owning file. Preparation chooses the owning place, recommended
   `change-workflow.md` `## Main-session conduct`, and whether a hook can
   refuse such reads.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` (header only)
- `.agents/skills/next-plan/references/run-checkpoint.md`
- `.agents/skills/next-plan-review/SKILL.md`
- `.agents/references/change-workflow.md`
- The new append script under `.agents/scripts/`

## In scope
- Root-cause confirmation as `## Design` states
- The smallest resulting fix, confined to: the ledger header paragraphs above
  `## Entries`; `run-checkpoint.md` `## Follow-up routing`;
  `next-plan-review/SKILL.md` `## Handoff` recording sentence; one ban in
  `change-workflow.md` `## Main-session conduct`; the new append script

## Out of scope
- The ledger's existing rows, key rules, and table format
- The static-checks `workflow-incidents` row
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (a new Change Workflow script
and main's reading rules). Never embed transcript paths or home paths.

## Acceptance criteria
- Recording an incident row needs no read of the ledger in main: the script
  adds or updates the row and reports the key's row count.
- `change-workflow.md` states that main never reads a whole large file.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
