<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T22:37:05.634Z","dependsOn":[],"tier":2} -->
# Make Plans that change many of the same files wait on each other

## Context

Two sessions can claim two Plans that change nearly the same files. The second
to finish then has to redo much of its work against the first. Nothing in the
queue prevents it: `RunClaimNext` in `Tools/WorktreeCli/PlanScheduler.cpp` skips
a Plan for its own metadata, target, CLI lock, prerequisites, or existing claim,
and never compares the files of two Plans.

The user decided the rule in these exact words, all three binding:

1. "the repo policy should be that agents just land, and then the other agent
   rebases and fixes merge conflicts"
2. "If plans overlay significantly or depend on each other, the plan files
   should be blocked from being claimed using the /next-plan system"
3. "Landing should never be blocked, plans should be blocked on each other at
   claim time by plan-depends-on (just best-effort, we can't know exactly the
   files a plan will work on)"

Commit 60c634ac8 did the landing half: a landing may now change a Plan that
another session has claimed. This Plan does the claiming half.

The blocking itself already exists. `IsBlockedByDependencies`
(`Tools/WorktreeCli/PlanMetadata.cpp:413`), used at `PlanScheduler.cpp:718` and
`:735`, keeps a Plan from being claimed while any Plan its `dependsOn` names is
still in the tree, claimed or not. What is missing is the name. Two texts tell
authors to leave it out:

- `Documents/Plans/AGENTS.md:167-170` leaves "large same-system dependencies" to
  the author without saying what is large, and accepts "minor file overlap".
- `.agents/skills/steer/SKILL.md:94-95` says the Plans of unrelated requests
  "never wait on each other".

Authors already see the overlap. `/create-follow-up-plans`, `/save-plan`, and
`/steer` all run `.agents/references/duplicate-plan-check.md` before they write a
Plan, and its script, `Find-DuplicatePlanCandidates.ps1`, returns `sharedPaths`
for every queued Plan (read by `Get-PlanSectionPaths`, line 58). Only the step
from that list to `dependsOn` is missing.

Measured on the queue at 60c634ac8 (71 Plans, 28 of them waiting on nothing),
counting the paths two Plans both name under `## Critical files` or
`## In scope`, and leaving out pairs where one already waits on the other,
directly or through others:

| Shared files | Pairs | Pairs, both waiting on nothing | Names that order every pair | Waiting on nothing after |
| ---: | ---: | ---: | ---: | ---: |
| 3 | 107 | 9 | 72 | 23 |
| 4 | 78 | 4 | 50 | 24 |
| 5 | 64 | 4 | 43 | 24 |
| 8 | 27 | 1 | 20 | 25 |

At 5, no pair is between two engine Plans; at 3, six are.

## Design

Everything here is the author's recommendation, apart from the user's words
above. Record a large overlap as an ordinary `dependsOn` name when a Plan is
written, and let the scheduler block on it as it does today. `WorktreeCli` and
the landing scripts do not change.

1. `Find-DuplicatePlanCandidates.ps1` holds the cutoff as one named constant and,
   in path mode only, returns one more field, `overlapPlans`: the paths of the
   items whose `sharedPaths` count reaches it. A program then does the counting,
   and the documents name the field instead of a number.
2. `Documents/Plans/AGENTS.md` `## Plan files` says to put the Plans in
   `overlapPlans` in `dependsOn`, next to directional prerequisites, whenever a
   Plan is written or an edit adds files to it. Smaller overlap stays accepted.
   Two kinds of Plan are left out of the names:
   - one that already waits on the Plan being written, directly or through
     others, because naming it back would form a cycle, and a cycle makes every
     Plan in it unclaimable;
   - a private project Plan, when the Plan being written is an engine Plan,
     because an engine Plan never names a private one. The private Plan may name
     the engine Plan instead.

   The existing rule that standalone standing-landing and `/save-plan` companion
   Plans keep `dependsOn` empty stays as it is.
3. `/steer` stops contradicting that rule: Plans of unrelated requests wait on
   each other only for such an overlap. Its bullet about a waiting Plan that
   "drops those `dependsOn` entries" must not drop a name that is there for an
   overlap, and such a name alone must not make a queued Plan unable to take a
   part of a request.
4. The Plans already queued get one pass. For each pair at or over the cutoff
   where neither waits on the other, the newer Plan names the older one. Work
   through the pairs one at a time and look again at who waits on whom after
   each added name, so that no cycle forms and no needless name is added. When
   one Plan of the pair is claimed, the unclaimed one names it. When both are
   claimed, leave the pair alone. In an engine and private pair the private Plan
   names the engine Plan, or the pair is left alone when the private one is
   claimed. Running the check for each queued Plan, with its own path as
   `-CompletingPlan` to leave it out of the result, gives the pairs.

The preparation of an already claimed Plan adds no names, although it knows the
files best. Another session sees a `dependsOn` name only once it has landed, and
that landing deletes the claimed Plan anyway.

Limits accepted under the user's word "best-effort":

- A Plan that turns out to change files it did not list, or two Plans written at
  the same time in different sessions, can still overlap unnoticed. The second
  to land then rebases, as the user's first words say.
- A waiting Plan passes its priority to the one it waits on (`MarkCycles` in
  `PlanMetadata.cpp`), so an older Plan can move ahead of its own number because
  a prioritized Plan overlaps it. See the third decision below.

## Unresolved decisions

1. **How many shared files are "significantly".** Recommendation: 5. It is the
   recommendation of the session that filed this Plan, taken from the
   measurement; the user has not chosen a number. It orders the pairs that share
   long file lists and lowers the number of claimable Plans only from 28 to 24. A
   cutoff of 3 also catches engine Plans that share a few files, at the price of
   72 added names instead of 43. A cutoff of 8 catches less than half as many
   pairs.
2. **Whether `New-PlanFile.ps1` adds the names itself.** Recommendation: no; the
   author passes what `overlapPlans` lists. Every authoring route already runs
   the check, and the author knows which Plan is being completed and which ones
   already wait on this one. The alternative cannot be forgotten, but the writer
   script would need all of that knowledge too, for a rule that may miss cases.
3. **Which Plan of a pair waits.** Recommendation: the one being written waits on
   the one already queued, whatever their priorities. That writes only the new
   Plan and can never touch a claimed one. The price is that work the user asked
   for with a priority first waits for an overlapping Plan nobody asked for. The
   alternative makes the Plan with the lower priority wait, which needs an edit
   of a queued Plan each time and is impossible when that one is claimed.
4. **Whether two landing stops should repair themselves.** Open for the user, not
   decided: the third quote may also mean `plans.outdated-dependency` and
   `plans.support-orphan`, the two refusals `Test-FinalizePlanDependencies`
   (`.agents/scripts/FinalizeWorkflowCommon.psm1:964`) still returns. Today the
   landing agent repairs what either one names and lands again
   (`.agents/skills/finalize-changes/references/worker.md:310-321`). The first is
   the one this Plan touches: a finished Plan's name must leave every Plan that
   waits on it, so more `dependsOn` names mean more such repairs, most of them in
   the normal landing preparation. The options:
   - leave both as they are;
   - let the landing scripts make the repair themselves and continue;
   - let the landing pass with the old name in place, because the scheduler
     already treats a missing prerequisite as done. This loses the wait when a
     Plan was moved instead of finished.

   Recommendation: ask the user, suggest the second option, and file a yes as its
   own Plan through `/create-follow-up-plans`, because it changes the landing
   scripts and nothing here needs it first.

## Critical files

- `.agents/scripts/Find-DuplicatePlanCandidates.ps1`
- `.agents/references/duplicate-plan-check.md`
- `Documents/Plans/AGENTS.md`
- `.agents/skills/steer/SKILL.md`
- `.agents/skills/save-plan/SKILL.md`

## In scope

- `.agents/scripts/Find-DuplicatePlanCandidates.ps1`: the cutoff constant, the
  `overlapPlans` field in path mode, and the header comment lines that state the
  result.
- `.agents/references/duplicate-plan-check.md`: `## Candidates`, one clause that
  sends `overlapPlans` to the rule in `Documents/Plans/AGENTS.md`
  `## Plan files`.
- `Documents/Plans/AGENTS.md` `## Plan files`: the sentence that starts "Put
  directional prerequisites and large same-system dependencies".
- `.agents/skills/steer/SKILL.md`: the first bullet of `## Rules`, and the
  "files a new Plan" bullet of `### Filing the Plans`.
- `.agents/skills/save-plan/SKILL.md` step 7: only the clause that limits a
  trimmed proposal to "the prerequisites it needs", so that it also allows the
  overlap names.
- The one pass: the `dependsOn` array in line 1 of the queued Plans, engine Plans
  and those in the session's private project clones. Edits in a clone land with
  that project's own commit, and no private name enters an engine file or commit
  message.

## Out of scope

- `Tools/WorktreeCli/`, the Plan metadata format, and any comparison of files at
  claim time.
- Every landing script and landing check, the landing mode of
  `Find-DuplicatePlanCandidates.ps1` included. The overlap rule never refuses or
  delays a landing, and a missed overlap is not looked for there.
- Changing `plans.outdated-dependency` or `plans.support-orphan`; a yes to the
  fourth decision becomes its own Plan.
- `.agents/scripts/New-PlanFile.ps1`, unless the user answers the second decision
  the other way.
- Making the file lists of queued Plans more exact, and any edit of a queued Plan
  outside its `dependsOn` array.

## Acceptance criteria

- A path-mode run of the check with exactly the cutoff number of paths from one
  queued Plan lists that Plan in `overlapPlans`; the same run with one path fewer
  does not. `sharedPaths` is unchanged in both.
- A landing-mode run returns the same fields as before.
- `Documents/Plans/AGENTS.md`, `/steer`, and `/save-plan` give an author one
  answer on whether two overlapping Plans wait on each other, and no document
  copies the cutoff number.
- After the pass, every pair of queued Plans at or over the cutoff has one Plan
  waiting on the other, except the pairs `## Design` leaves alone;
  `.agents/scripts/Invoke-PlanSchedulerStateCheck.ps1` returns `status: valid`
  with no `dependency-cycle` diagnostic; and no Plan claimed by another session
  was edited.
- The diff changes nothing under `Tools/` and no landing script.

## Notes

Tier 2 (`.agents/references/risk-tiers.md`): it changes what agents do when they
write Plans and adds one result field to a read-only script. The scheduler, its
formats, and the landing scripts stay as they are.

The pass depends on the queue at that moment, so take the pairs and the claims
right before editing and land soon after. The counts in `## Context` will have
changed by then.
