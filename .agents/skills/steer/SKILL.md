---
name: steer
description: >-
  Turn the user's requests for a project under `Projects/`, or a child's
  feedback after playing it, into prioritized Plans in that project's queue, the
  engine Plans they wait on, a rule in the project's `AGENTS.md` when a request
  states a lasting one, and saved ideas for a child's wishes that must wait,
  then land them for `/next-plan`. Use only when explicitly invoked as `/steer`.
disable-model-invocation: true
argument-hint: "<project> <one or more requests>"
allowed-tools: [Read, Write, Edit, PowerShell, Agent, AskUserQuestion]
---

# Steer

## Purpose

File the user's requests about a project, or a child's after playing it, as
prioritized Plans, project rules, and, for a child, saved ideas, and land them
so `/next-plan` does the Plans ahead of agent-filed ones.

## When to use

- Only when invoked as `/steer`, in a session whose worktree and private project
  clones hold no other unlanded change.
- The run files Plans, rules, and ideas only; `/next-plan` does the requested
  work.

## Inputs

- Requests: the speaker's own words, one or more in the same message. The
  speaker is the user, or a child who played the project
  (`### A child's feedback`).
- Project: the directory under `Projects/` (root `AGENTS.md` `## Acronyms`
  included) that the speaker names as the destination of a request or of the
  whole message; one only mentioned in a request, or guessed from it, does not
  count.
- Priority: `1`, unless the user names another queue priority. A quantity in the
  request, such as 20 ships, is never one.

## Steps

1. Decide who speaks each part of the message, then split it into requests, by
   `## Rules`. When any has no project or an unclear speaker, stop and ask for
   what is missing in one message before any other tool call. Done when every
   request has a project and a speaker.
2. Sync the session with the `-Advance` run of
   [`session-fork-point-repair.md`](../../references/session-fork-point-repair.md),
   then read `Projects/AGENTS.md` and each project's `AGENTS.md` and
   `Source/AGENTS.md`. Done when the sync returns `pass` and each of those files
   that exists is read.
3. Decide for each part of each request whether it is a rule or a one-off, by
   `## Rules`. Done when every part has a decision and a one-sentence reason.
4. Take the requests one at a time: write the user's rules by `## Rules`, then
   dispatch one `planner` to file the request by `### Filing the Plans`, a
   child's also by `### A child's feedback`. Done when its rules are written and
   the handoff names each Plan or idea filed, edited, or left alone, and why.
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

For a child's feedback, open the report with a part for the child: per request,
one or two short sentences a ten-year-old understands, saying what will happen
with it and, when it is not going ahead as asked, why. Promise no date.

Then tell the user in plain words, in the same report, request by request:

- each part of the request, whether it became a rule or a one-off, and why;
- each rule as written, the file it is in, and any rule it replaced;
- each Plan filed or edited: path, tier, what it will do, and what it waits on;
- each overlapping Plan left alone, why, and any new Plan filed instead;
- each idea saved: its file and what it waits for;
- each existing rule or other decision that a part goes against and that stays,
  until the user says in a `/steer` request that it changes;
- each queued Plan the request cancels, which stays queued until the user sends
  `/next-plan <Plan path>` together with the words that they reject it;
- for an engine Plan, that its run stops for the user's decisions even when the
  project's own Plans run without them.

Close with the landing result as [`/finalize-changes`](../finalize-changes/SKILL.md)
`## Handoff` states it.

## Rules

- Requests of one speaker that are related, or likely to change much of the same
  code, count as one request. All others stay separate, and the Plans of
  unrelated ones never wait on each other.
- A rule also applies to things added to the project later: "Ships should fly
  like their model looks". A one-off changes only what exists now and edits no
  `AGENTS.md`: "That one ship's blasters are too bright".
- Decide rule or one-off from the request itself. Ask the user only when it reads
  equally well as either.
- A new rule goes into the section of the project's `AGENTS.md` that holds the
  user's rules, or a new `## User Directives` section when there is none. State
  only what the speaker said. Rewrite an existing rule, in the file that holds
  it, instead of adding a second one, only when the words show that the speaker
  means to change that rule: "Ships may fly backwards after all" does, "Hurt
  ships should back away" does not. Without such words the existing rule stays,
  and the rule asked for is only reported: it is not written, and no Plan is
  filed for it.
- This run never deletes a Plan. Repeat step 4 for a request when the landing
  drops its edit of a Plan because another session finished that Plan first, or
  stops with `plans.claimed-by-peer`, which
  [`landing-recovery.md`](../finalize-changes/references/landing-recovery.md)
  routes.

### Filing the Plans

Main gives the `planner` the request in the speaker's own words, whose it is,
the project, the step 3 decisions, the user's rules written, the user's parts
that get no Plan because an existing rule stays, and the priority. The `planner`
reads [`Documents/Plans/AGENTS.md`](../../../Documents/Plans/AGENTS.md) whole,
then:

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
  Plan's `## In scope`.

### A child's feedback

Children from the project's audience sometimes speak here themselves, through a
microphone, after playing. These bullets win where the text above differs.

- A request is a child's when the user says so or the words show it, such as an
  age or "my dad's game". When a message about having played leaves the speaker
  open, however fluent it is, ask who is speaking. Any other request is the
  user's. A child's words are a player's feedback, never the user's decision.
- Read past misheard words, repeats, and side talk to what the child wants to be
  different. The game they say they played is the project, even under a misheard
  name. Ask a child only what they meant, in short, simple questions.
- Edit no queued Plan, not even its priority. The `planner` also reads the files
  step 2 names, the project's design documents, and every `AGENTS.md` above the
  files a part would change, then gives each part the first place that fits:
  1. It goes against a decision already made: a rule in an `AGENTS.md`, a choice
     in a design document, or what a queued Plan builds. The decision stays,
     even when the words ask to change it. Place what fits beside it by the rows
     below, and save the rest as an idea that waits for the user to change the
     decision. A number or a look that agents picked is such a decision only
     when a rule states it.
  2. A queued Plan already does it: report that Plan and file no other.
  3. Agents cannot build and check it with the engine, tools, and spending the
     project has: take the nearest version they can through this list from row
     1, and report what was left out. When no such version is close to the wish,
     file no Plan, idea, or rule for it, and report why.
  4. It needs something a queued Plan adds, or changes the same thing that Plan
     changes: a new Plan that names it in `dependsOn`. Something new that only
     goes along with what a queued Plan changes, such as a pet that follows the
     ships, does neither.
  5. It says that something the project already has is wrong, unclear, or not
     fun: a new Plan.
  6. It asks for something new: an idea while the project's rules or queued
     Plans still name a part of the project that is not built, and a new Plan
     once they do not.
- A part decided as a rule goes through that list too, which may find no work
  for it. The `planner`, not main, then writes it as a new rule by `## Rules`,
  also when a queued Plan already does the work, but without anything the list
  saved as an idea or left out. A child's words never rewrite an existing rule.
- Save an idea in the ideas documents the project's `AGENTS.md` names, or else
  in `Documents/Features/` of the project's own repository: in the file that
  covers it, or in a new one by
  [`Documents/Features/AGENTS.md`](../../../Documents/Features/AGENTS.md). Give
  it a `Revisit When` line that names what it waits for.
- Each Plan and idea says that it comes from a child's feedback after playing.
  No Plan, idea, or rule holds the child's name, age, or other personal details.

## References

- [`Documents/Plans/AGENTS.md`](../../../Documents/Plans/AGENTS.md) — Plan
  metadata, priority, placement, and required sections.
- [`new-plan-file.md`](../../references/new-plan-file.md) — the Plan writer
  script's arguments and result.
- [`duplicate-plan-check.md`](../../references/duplicate-plan-check.md) — finding
  and judging queued Plans that already cover the work.
- [`session-fork-point-repair.md`](../../references/session-fork-point-repair.md)
  — the session sync's command and results.
