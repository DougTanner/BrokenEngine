<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:00:13.842Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/scripts/Get-ChangeWorkflowSteps.ps1` — nothing signals wrap-up when main's context grows past 300k, so long sessions end only when the user stops them

## Context
- 2026-12-05 to 2026-12-06, four Claude Code wrapper sessions (worktrees
  16858ab0, e31f1b2f, ff96043d, b7b04f2a; six main runs) peaked at 337k-463k
  tokens of main-session context. Every one ended only when the user wrote:
  "This session is going on too long, prepare it for landing and save any
  remaining work for followup plans."
- Measured from the main-session transcripts: each run's baseline context was
  50-56k; context grew about 1-2k per turn and almost no turn added 8k or more,
  so the number of review rounds, not single large reads, drove the size.
- Nothing in the Change Workflow tracks main's context size. The only stop
  signal is the `-CloseRound` diagnosis trigger: `Get-ChangeWorkflowSteps.ps1`
  header (`:98-109`), `Get-DiagnosisRow` (`:324-339`, with
  `$escalationTrigger = 3` at `:325`), and `SessionChangeInventory.psm1`
  `Get-ReviewRoundKeyFold` (`:960-996`). It counts only a review key whose
  Critical or High results repeat three or more rounds in a row: trigger #1
  prints "assess deferrals", #2 "favor wrap-up", #3 a user escalation row.
  Rounds whose highest result is Medium or Low never count, so a long run of
  them never signals wrap-up. `.agents/references/change-workflow.md` Step 6
  (`:410-415`) defines what main does on `favor wrap-up`.
- The model has no live token gauge. Claude Code records per-turn usage in the
  main transcript, `~/.claude/projects/<encoded worktree path>/<session
  id>.jsonl`: main's context is `input_tokens + cache_read_input_tokens +
  cache_creation_input_tokens` of the latest assistant entry's `usage`.
  Subagent transcripts live in subdirectories and are not main's context.
- User decisions recorded by the session that filed this Plan: the user
  rejected a hook that runs every turn for context tracking, and chose 300k
  main-session context as the wrap-up trigger. On crossing it, main lands the
  verified core and files the rest as follow-up Plans, asking the user only
  when the core cannot land cleanly.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- 16858ab0, one run — Client: claude;
  Conversation session ID: 0a07e7cb-af9d-4d18-b65d-d3bf20d4ae9c;
  Worktree/branch UUID: 16858ab0-db14-4272-8192-03e779e90333;
  Session branch: claude/16858ab0-db14-4272-8192-03e779e90333;
  Worktree: .claude\worktrees\BrokenEngine\16858ab0-db14-4272-8192-03e779e90333
- e31f1b2f run 1 — Client: claude;
  Conversation session ID: 4af5b797-5221-41aa-ac98-7d1f4d911eeb;
  Worktree/branch UUID: e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Session branch: claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Worktree: .claude\worktrees\BrokenEngine\e31f1b2f-796d-4401-bc7d-49712a5b0eda
- e31f1b2f run 2 — Client: claude;
  Conversation session ID: 8a09199e-1d3e-4ec2-80d3-5c7462d11b42;
  Worktree/branch UUID: e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Session branch: claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda;
  Worktree: .claude\worktrees\BrokenEngine\e31f1b2f-796d-4401-bc7d-49712a5b0eda
- ff96043d, one run — Client: claude;
  Conversation session ID: df61b2d4-fa37-4381-8d7e-8931a6703e32;
  Worktree/branch UUID: ff96043d-3b73-4029-8fef-e581c519b7ee;
  Session branch: claude/ff96043d-3b73-4029-8fef-e581c519b7ee;
  Worktree: .claude\worktrees\BrokenEngine\ff96043d-3b73-4029-8fef-e581c519b7ee
- b7b04f2a run A — Client: claude;
  Conversation session ID: 3ecd56d4-8114-447f-90c2-452954b454e4;
  Worktree/branch UUID: b7b04f2a-1867-4010-b1b6-6e22790dec7f;
  Session branch: claude/b7b04f2a-1867-4010-b1b6-6e22790dec7f;
  Worktree: .claude\worktrees\BrokenEngine\b7b04f2a-1867-4010-b1b6-6e22790dec7f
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
First confirm from the current tree that no existing step measures or reacts
to main's context size. Only when a transcript is genuinely needed, in a new
session run `/next-plan-review <review ref>` in bounded friction mode, with the
review ref the provenance block above defines, supplying the recorded client
and conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below; if the fix lies outside it, surface it for
re-planning instead of expanding scope.

Where the measurement runs is pre-staged for the claiming session's
preparation to compare and put to the user:

- Option 1 (the user's suggestion): a Change Workflow subagent's skill
  instructs it to measure main's context from main's transcript and report to
  main when it exceeds 300k. Preparation names which already-dispatched
  subagent carries it, so no dispatch is added.
- Option 2: `Get-ChangeWorkflowSteps.ps1 -CloseRound`, which main already runs
  once per review round (not per turn), measures main's latest usage and, at or
  above 300k, prints a wrap-up row beside its other close rows.

The author recommends Option 2: root `AGENTS.md` asks for a rule to be a
script wherever a program can decide it, and the close already runs at the
point where wrap-up is decided. Either way, the 300k value lives once, in the
measuring script or skill, and the wrap-up disposition reuses Step 6's
`favor wrap-up` sentence: land the verified core, file the rest through
`/create-follow-up-plans`, and ask the user only when the core cannot land
cleanly. Open for preparation: how the measurement finds main's own transcript
(session ID and worktree path encoding), and whether Codex and Antigravity CLI
hosts record comparable usage; on a host without it, the recommendation is to
print no row rather than guess.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/references/change-workflow.md`
- Under Option 1 only: the chosen subagent skill's `SKILL.md` or worker file

## In scope
- Root-cause confirmation as `## Design` states
- The smallest resulting fix, confined to: the `-CloseRound` branch and header
  text of `Get-ChangeWorkflowSteps.ps1` (Option 2) or the chosen skill's
  instructions (Option 1); and the `favor wrap-up` sentence in
  `change-workflow.md` `#### Step 6 — Review and resolve correctness`

## Out of scope
- Any hook that runs every turn (the user rejected it)
- The diagnosis trigger's counting rule and `$escalationTrigger`
- Adding usage capture to a host that records none
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the step script and the
Change Workflow's wrap-up rule). Never embed transcript paths or home paths.

## Acceptance criteria
- With main's latest assistant usage summing to 300k or more, the chosen
  mechanism tells main to wrap up per the Step 6 disposition; below 300k it
  prints or reports nothing.
- No per-turn hook is added.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
