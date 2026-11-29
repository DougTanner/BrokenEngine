<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T19:47:30.280Z","dependsOn":[]} -->
# Fix: `.agents/skills/adversarial-review` — handoff restated in brief

## Context
Workflow-incident key (owner `.agents/skills/adversarial-review`, symptom
"main restates the implementation handoff and changed files inline in the
brief instead of citing inventory entries and frozen heads") reached three
session branches:

- 2026-11-28, claude/f4c2a322-2cae-41de-894b-34e80e6cdbe1: round 1 and round 2
  `/adversarial-review` briefs repeated the changed-file summary inline;
  bounding proposed: cite inventory entries and frozen heads and pass only new
  focus and check verdicts inline.
- 2026-11-29, claude/03dd7015-0c12-473a-8bd6-c601e3573dc6: round-1 and round-2
  `/adversarial-review` bridge briefs repeated the changed-file list and a wrong
  pass tally inline; bounding proposed: cite the inventory file and scenario
  log, keeping only reviewer focus inline.
- 2026-11-29, claude/9048da54-2f75-44ce-9205-09983922d74c: the round-1
  `/adversarial-review` bridge brief restated both implementation slices'
  details inline (size unmeasured), labeled "summarized by main", and cited no
  `/implement-plan` handoff file; bounding proposed: cite the plan snapshot's
  `## Mechanism` section and the frozen region inventory, keeping the disputed
  finding and review focus inline.

Current text the fix session starts from:

- `.agents/skills/adversarial-review/SKILL.md:29` requires "the implementation
  handoff and complete changed-artifact list" and names no form for supplying
  the implementation handoff.
- `.agents/skills/adversarial-review/SKILL.md:34-47` already makes the
  changed-artifact list the `entries` rows of the JSON inventory file that
  `Get-SessionChangeInventory.ps1` writes at `-OutputPath`, which the caller
  hands the reviewer as a file, and ends "Never enumerate the changed artifacts
  inline."
- `.agents/references/subagent-handoff.md:32-43` is overflow handling: when a
  handoff may reach its character cap, the material of the fields that push it
  over moves to a file the handoff cites. It is not the only way a handoff
  cites a file (`Evidence` at `:19`;
  `.agents/skills/implement-plan/references/worker.md:41-47`).
- `.agents/references/subagent-reporting.md:69-73` has a brief cite a plan
  snapshot by path plus `##` selectors, never repeating planned mechanism.
- `.agents/references/change-workflow.md:21-25` (`### Subagents`) has
  write-in and `/resolve-findings` briefs cite readable review outputs by path
  and selector; it does not name the `/adversarial-review` brief.
- `.agents/references/change-workflow.md:364-366` has each review row name the
  frozen snapshot as the `Head` the review reads.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 791942cc-d120-4e3d-aeae-2af077b2b694
- Worktree/branch UUID: 9048da54-2f75-44ce-9205-09983922d74c
- Session branch: claude/9048da54-2f75-44ce-9205-09983922d74c
- Worktree: .claude\worktrees\BrokenEngine\9048da54-2f75-44ce-9205-09983922d74c
- Landing ref: claude/9048da54-2f75-44ce-9205-09983922d74c, which survives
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

The author's recommendation, from the cited text: the changed-file part of the
symptom is already prohibited at `SKILL.md:47`, so a repeat of it alone is the
brief author's conduct; the gap the text leaves is the implementation-handoff
input, which `SKILL.md:29` requires with no citation form, and for which the
recorded round-1 brief cited no handoff file. The likely smallest fix states,
in `## Inputs`, what stands in for the implementation handoff — the plan
snapshot path plus `##` selectors, the inventory file, and the round's frozen
`Head` — and what of that material stays inline (the handoff's results, deltas
from the plan, disputed findings, and review focus), leaving the other
`## Inputs` items as they are and reusing the existing citation rules rather
than adding a new one.

## Critical files
- `.agents/skills/adversarial-review/SKILL.md`
- `.agents/references/change-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/adversarial-review/SKILL.md` `## Inputs` and, only if the
  fix belongs in the shared citation rule, the readable-output citation bullet
  of `.agents/references/change-workflow.md` `### Subagents`

## Out of scope
- The landed change the session produced
- `.agents/scripts/Get-SessionChangeInventory.ps1` and the inventory format
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` review-row text
- Making implementation handoffs file-backed
  (`.agents/references/subagent-handoff.md` `## Handoffs`)
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior): one skill's brief-input text; trigger:
a change to what main supplies the adversarial reviewer. Escalate if the fix
reaches build/bootstrap coordination. Never embed transcript paths or home
paths. No C++, shader, build, `.pack`, replay, wire, or live-verification
exposure.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  following `.agents/skills/adversarial-review/SKILL.md` `## Inputs` as
  written, a brief supplies the implementation handoff by citation, and the
  implementation-handoff material it keeps inline is limited to results,
  deltas, disputed findings, and focus; every other input that `## Inputs`
  requires stays required as it is, and a brief following it still supplies
  the relevant prior findings, not only disputed ones, by citation
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes
- No dependencies; no Coordination with another live Plan was found (search of
  `Documents/Plans` for the symptom terms and `adversarial-review` matched no
  Plan owning this boundary).
