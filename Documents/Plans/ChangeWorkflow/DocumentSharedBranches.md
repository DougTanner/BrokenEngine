<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T18:09:31.728Z","dependsOn":["Documents/Plans/ChangeWorkflow/LandOnSharedBranches.md"],"tier":2} -->
# Document Shared Branches

## Context

After the four Plans before this one, sessions can start on a pushed
`shared/<name>` branch, claim its Plans, be reviewed, land there, and bring main
in. No instruction tells an agent when to do that, how the user judges the
result, or how it reaches main. This Plan adds that and so puts the policy into
use. The approved design is
`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/Design.txt`.

## Design

Add one reference, `.agents/references/shared-branch.md`, with the decisions no
script can make. Every other document gets a pointer or a corrected statement.

The reference covers: when to use a shared branch; starting one, where the agent
first checks that local main is pushed and otherwise stops and asks the user to
push it; that its Plans are written on it; when to bring main in, with the
builds and the review the merge needs; evaluating; shipping, whole or in parts;
ending; and that a changed AgentTools source takes effect only after shipping.
It leaves out what scripts print or enforce: the order of landing steps, the
result codes, the list of reviews, the prefix rule, and the table of shared
outputs.

In `.agents/references/change-workflow.md`, keep the `Primary` definition and
add one sentence: a session whose target is a `shared/<name>` branch lands there
instead, without the landing gate, with a pointer to the reference. Do not
redefine `Primary` as either branch. The `Landing gate` definition applies
whenever primary will be changed and would then ask the user at every shared
landing.

That file reaches sessions in parts, each limited by
`$script:MaximumPartCharacters` in
`.agents/scripts/Write-SessionWorkflowContext.ps1`. When this was written, the
part with the definitions had about 1,000 characters left and the last part
almost none, so the numbered steps get no text.

The change is Tier 2 (`.agents/references/risk-tiers.md`): it edits instruction
files that change what agents do and touches no script.

## Critical files

- `.agents/references/shared-branch.md` (new)
- `.agents/references/change-workflow.md`
- `.agents/skills/finalize-changes/SKILL.md`
- `README.md`

## In scope

- `shared-branch.md`, about 1,300 tokens.
- `change-workflow.md`: the one sentence at the `Primary` definition.
- `finalize-changes/SKILL.md` `## When to use`: a shared target follows
  `shared-branch.md` instead of the rest of the skill.
- `README.md`: `-TargetBranch` and `-CreateTargetBranch` in the paragraph about
  the shared launcher.
- Together at most +1,550 tokens in the `instruction-size` check. Cut text above
  the limit instead of accepting it.

## Out of scope

- Every script, and every document the earlier Plans changed.
- `/modernize`, `/optimize`, and renderer switches between approaches.
- Creating a real shared branch or pushing anything.
- Pushing main, and automatic deletion of any branch.

## Acceptance criteria

The fixture is `Design.txt` `## Check fixture`.

- Shipping, followed from the new reference alone. `shared/check` has main
  brought in, two landings with one `Evaluate:` line each, one open Plan, and a
  recorded evaluated commit; then `primaryB` lands one more commit and a main
  session fetches. The two `Evaluate:` lines are listed; `git merge --squash
  <evaluated commit>` stages exactly the difference between pushed main and that
  commit, not the newer tip; the later landing is named; the step script prints
  the full review rows; and the open Plan is `eligible` once it is on main.
- By reading, the reference states each point in `## Design`, contradicts none
  of the user's decisions in `Design.txt` `## Decisions`, and repeats nothing a
  script prints.
- `Write-SessionWorkflowContext.ps1` with `-Part 1` to `-Part 4` stays within
  its limit for each.
- `Invoke-StaticChecks.ps1` reports no failure and `instruction-size` stays
  within the limit above.
- The message after landing tells the user, in plain words, to push main to
  GitHub before the first shared branch is started: the branch is cut from the
  main GitHub holds, and no agent pushes main.

## Notes

- Origin: the approved second part of shared branches, documents.
- Invariants this Plan can break: INV-1 in `Design.txt`, through a pointer that
  sends a main session to the shared path.
- Before the first real shared branch, the user must have pushed the main that
  holds all five changes, and `Design.txt` `## Decisions` must hold the user's
  answer about the trial push.
- `Design.txt` and `SharedClaimCases.ps1` in this Plan's support folder go away
  with this Plan. Keep in the reference whatever a later session still needs.
- Exposure: no game code, determinism, network protocol, or save data.

## Coordination

The support folder `DocumentSharedBranches/` also serves
`Documents/Plans/Tools/NameMainForSharedClaims.md` and, beside this file,
`StartSharedBranchSessions.md`, `RouteSharedBranchReviews.md`, and
`LandOnSharedBranches.md`. Do not complete, reject, or move this Plan before
them.
