---
name: steer
description: >-
  Turn the user's requests for a project under `Projects/` into prioritized
  Plans in that project's queue, the engine Plans they wait on, and, when a
  request states a lasting rule, a rule in the project's `AGENTS.md`, then land
  them for `/next-plan`. Use only when the user explicitly invokes `/steer`.
disable-model-invocation: true
argument-hint: "<project> <one or more requests>"
allowed-tools: [Read, Write, Edit, PowerShell, Agent, AskUserQuestion]
---

# Steer

## Purpose

File the user's requests about a project as prioritized Plans, plus a project
rule when a request states one, and land them so `/next-plan` does that work
ahead of agent-filed Plans.

## When to use

- Only when the user invokes `/steer`, in a session whose worktree and private
  project clones hold no other unlanded change.
- The run files Plans and rules only; `/next-plan` does the requested work.

## Inputs

- Requests: the user's own words, one or more in the same message.
- Project: the directory under `Projects/` (root `AGENTS.md` `## Acronyms`
  included) that the user names as the destination of a request or of the whole
  message; one only mentioned in a request, or guessed from it, does not count.
- Priority: `1`, unless the user names another queue priority. A quantity in the
  request, such as 20 ships, is never one.

## Steps

1. Split the message into requests by `## Rules`. When any has no project, stop
   and ask the user for it before any other tool call. Done when every request
   has one.
2. Sync the session with the `-Advance` run of
   [`session-fork-point-repair.md`](../../references/session-fork-point-repair.md),
   then read `Projects/AGENTS.md` and each project's `AGENTS.md`. Done when the
   sync returns `pass` and each of those files that exists is read.
3. Decide for each part of each request whether it is a rule or a one-off, by
   `## Rules`. Done when every part has a decision and a one-sentence reason.
4. Take the requests one at a time: write the request's rules into the project's
   `AGENTS.md`, then dispatch one `planner` to file its Plans by
   `### Filing the Plans`. Done when every request's rules are written and its
   handoff names each Plan it filed, edited, or left alone, and why.
5. Run `.agents/scripts/Get-ChangeWorkflowSteps.ps1` with `-Tier 1 -Landing` as
   [`change-workflow.md`](../../references/change-workflow.md) Implement and
   propagate states, and dispatch what it prints. Done when it reports the review
   rounds done or none owed and the static checks pass.
6. Land every changed path as one landing set through
   [`/finalize-changes`](../finalize-changes/SKILL.md): the preparation
   dispatch, then the landing dispatch its `### Landing confirmation`
   authorizes. Done when it lands or blocks. A run that changed nothing skips
   steps 5 and 6.

## Handoff

Tell the user in plain words, in one report, request by request:

- each part of the request, whether it became a rule or a one-off, and why;
- each rule as written, the file it is in, and any rule it replaced;
- each Plan filed or edited: path, tier, what it will do, and what it waits on;
- each overlapping Plan left alone, why, and any new Plan filed instead;
- each queued Plan the request cancels, which stays queued until the user sends
  `/next-plan <Plan path>` together with the words that they reject it;
- for an engine Plan, that its run stops for the user's decisions even when the
  project's own Plans run without them.

Close with the landing result as [`/finalize-changes`](../finalize-changes/SKILL.md)
`## Handoff` states it.

## Rules

- Requests that are related, or likely to change much of the same code, count as
  one request. Unrelated ones stay separate, and their Plans never wait on each
  other.
- A rule also applies to things added to the project later: "Ships should fly
  like their model looks". A one-off changes only what exists now and edits no
  `AGENTS.md`: "That one ship's blasters are too bright".
- Decide rule or one-off from the request itself. Ask the user only when it reads
  equally well as either.
- A rule goes into the section of the project's `AGENTS.md` that holds the user's
  rules, or a new `## User Directives` section when there is none. State only
  what the user said, and rewrite an existing rule it replaces instead of adding
  a second one.
- This run never deletes a Plan. Repeat step 4 for a request when the landing
  drops its edit of a Plan because another session finished that Plan first, or
  stops with `plans.claimed-by-peer`, which
  [`landing-recovery.md`](../finalize-changes/references/landing-recovery.md)
  routes.

### Filing the Plans

Main gives the `planner` the request in the user's own words, the project, the
step 3 decisions, the rules written, and the priority. The `planner` reads
[`Documents/Plans/AGENTS.md`](../../../Documents/Plans/AGENTS.md) whole, then:

- lists the work: only what the request asks for, plus the fix for whatever the
  project already has that breaks a new rule;
- before deciding on any Plan, runs
  [`duplicate-plan-check.md`](../../references/duplicate-plan-check.md) once for
  all of that work, plus any rerun that file requires. A queued Plan of the
  project, or of the engine for engine work, overlaps each part of the work that
  it does, contradicts, or shares a feature with;
- puts each part into the best-fitting overlapping Plan that can take it,
  keeping that Plan's path and changing only what the part needs: rewrites what
  the request replaces, adds what is missing, and raises a project Plan's lower
  priority; leaves alone and reports a Plan the request only cancels;
- files a new Plan, placed and split into stages by `Documents/Plans/AGENTS.md`
  `## Plan files`, only for a part no overlapping Plan can take, because each is
  claimed or waits on Plans that neither the part nor queued work it builds on
  needs. A waiting Plan that holds only the request's work takes the part and
  drops those `dependsOn` entries instead; from any other, the part moves to the
  new Plan;
- gives engine work its own engine Plan, which every project Plan that needs it
  names in `dependsOn`; when the engine does all the work, one project Plan still
  puts it to use and checks it in the project;
- writes the priority on the project Plans only, because engine Plans take it
  from the Plans that wait on them;
- for a private project, states a general engine need in each engine Plan it
  writes or edits, with none of the project's names, paths, or design, and
  searches the finished Plan for the project's name and acronym;
- edits no Plan another session on this computer has claimed, because that
  session is working on it; what the request still needs becomes a new Plan that
  depends on it. Right before an edit, it runs `git fetch` in each private
  project clone and then the lines below from the worktree root, and it edits
  only when `status` is `ok` and no `claim` shows for the Plan:

  ```powershell
  $listing = Tools/WorktreeCli/Platforms/VisualStudio2026/Output/WorktreeCli.exe plan list --repo (git rev-parse --path-format=absolute --git-common-dir) --worktree $PWD.Path | ConvertFrom-Json
  $listing.status; $listing.plans | Where-Object path -cin '<Plan path>','...' | Select-Object path, claim
  ```

- writes each new Plan with the script
  [`new-plan-file.md`](../../references/new-plan-file.md) documents, engine Plans
  first;
- puts a design document update that the project's own rules ask for into the
  Plan's `## In scope`, because this run files only Plans and rules.

## References

- [`Documents/Plans/AGENTS.md`](../../../Documents/Plans/AGENTS.md) — Plan
  metadata, priority, placement, and required sections.
- [`new-plan-file.md`](../../references/new-plan-file.md) — the Plan writer
  script's arguments and result.
- [`duplicate-plan-check.md`](../../references/duplicate-plan-check.md) — finding
  and judging queued Plans that already cover the work.
- [`session-fork-point-repair.md`](../../references/session-fork-point-repair.md)
  — the session sync's command and results.
