<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T20:33:41.790Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — step 3 autonomous mode requires main to read the full claimed private project AGENTS.md

## Context

- 2026-12-25, `agy/b6cd7770-9020-4eba-a7cd-2e47832f0467`: `read_file` of the
  claimed private project's `AGENTS.md` in step 3 put 14058 characters into the
  main session.
- 2026-12-26, `agy/2b9787ed-e4bd-4ff5-85cd-948885517720`: the same read put
  14115 characters into the main session.
- 2026-12-29, `claude/bb109467-6794-460a-aec1-423a7e7af659`: the same read put
  18004 characters into the main session.

The read is required by `.agents/skills/next-plan/SKILL.md` step 3 (lines
75-79): when `claim.workflowMode` is `autonomous`, main reads
`Projects/AGENTS.md` `## Autonomous Project Mode` and the claimed project's
whole `AGENTS.md`, and the step is not done until both reads are. The claim
result already states the mode, and the planner, implementer, and reviewer read
the project `AGENTS.md` for their own work.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:
- Client: claude
- Conversation session ID: fddfd040-b4a2-4bae-8d2d-83115cedba32
- Worktree/branch UUID: bb109467-6794-460a-aec1-423a7e7af659
- Session branch: claude/bb109467-6794-460a-aec1-423a7e7af659
- Worktree: .claude\worktrees\BrokenEngine\bb109467-6794-460a-aec1-423a7e7af659
- Review target: `Documents/Plans/ChangeWorkflow/BoundAutonomousProjectGuideRead.md`;
  `/next-plan-review` resolves it to the commit that added this Plan. Review
  that commit only when its diff is limited to the observing session's files;
  never review an aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Claude review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review target>` in bounded friction mode, with the review
target the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below. If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

Recommended fix: remove the project `AGENTS.md` read from step 3 and from its
`Done when` sentence, and keep the `Projects/AGENTS.md`
`## Autonomous Project Mode` read, which holds the rules main itself applies.

Check one dependency before removing it. `## Autonomous Project Mode` has an
autonomous run resolve ambiguity and plan choices from the project `AGENTS.md`
and design documents. Confirm that main can still settle such a choice by
delegating it under `.agents/references/change-workflow.md`
`### Resolving Ambiguity`, as `.agents/skills/prepare-change/SKILL.md`
`## Inputs` already directs for a decision the Plan and handoff cannot settle.
If it cannot, the smaller alternative is to have main read only the sections of
the project `AGENTS.md` that such a choice needs, when one arises.

## Critical files

- `.agents/skills/next-plan/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `.agents/skills/next-plan/SKILL.md`
  `## Steps` step 3

## Out of scope

- The landed change the session produced
- `Projects/AGENTS.md` `## Autonomous Project Mode`, any private project's
  `AGENTS.md`, and how `claim.workflowMode` is decided
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2: an instruction edit that changes agent behavior. Escalate if
the fix reaches build/bootstrap coordination. Autonomous runs keep every gate
and stop `Projects/AGENTS.md` `## Autonomous Project Mode` lists. Never embed
transcript paths or home paths, and name no private project.

## Acceptance criteria

- Following `/next-plan` step 3 on a claim whose `workflowMode` is `autonomous`
  no longer has main read the claimed project's whole `AGENTS.md`
- An autonomous run still has a stated route for a choice that needs the
  project's own rules
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
