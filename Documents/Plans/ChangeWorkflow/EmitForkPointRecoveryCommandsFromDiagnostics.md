<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-28T18:01:14.951Z","dependsOn":[]} -->
# Emit fork-point recovery commands from the repair diagnostics

## Context

`.agents/scripts/Repair-SessionForkPoint.ps1` replays a session branch onto the
primary tip, in its plain mode after primary was rewritten and in its
`-Advance` mode as the step script's pre-round catch-up, the Coretide clone
first. Its shared helper `Repair-AgentWorktreeForkPoint`
(`.agents/scripts/AgentWorktreeSession.psm1:208-274`) stashes local work under
a unique tag, replays, and restores the stash with its index, never dropping
it. Every failure diagnostic appends one pointer (the `$procedure` string,
line 222) to `.agents/skills/finalize-changes/references/scripts.md`
`### Session fork-point repair`, whose recovery procedure (`scripts.md:457-482`)
lists the commands by hand.

Gap: accepted review findings the landing session deferred at the user's
direction. The section drew findings in both of that session's review rounds,
so patching its text again is not the fix.

- Plain-mode abort failure leaves the stash unapplied with no step to apply
  it (two High findings, the same defect): when the replay fails and the
  automatic `git rebase --abort` also fails, the diagnostic says no saved work
  was applied and directs a manual abort (`AgentWorktreeSession.psm1:254`).
  The procedure's index-refusal and partial-restore bullets
  (`scripts.md:461-467`) assume an apply already ran, and its only initial
  `stash apply --index` is inside the stopped-replay bullet, which is limited
  to `-Advance` (`scripts.md:468-474`).
- The continue command can block on an editor (High): the stopped-replay
  bullet says to finish with `git rebase --continue` (`scripts.md:469`), which
  opens the configured editor for the commit message; a worktree whose editor
  resolves to a GUI program blocks an unattended worker. The repository's own
  scenario continues with `git -C <worktree> -c core.editor=true rebase
  --continue` (`.agents/scripts/ReviewRoundScenarios/SessionSync.ps1:177`).
- Duplicated command (Medium): the bullet restates the baseline-recording
  command `git config --worktree --replace-all brokenengine.session.baseline
  <tip>` (`scripts.md:473`), which the script already formats with the
  worktree and tip (`Repair-SessionForkPoint.ps1:95`, `:114`).
- Over-broad reference (High): the sync worker is told to resolve conflicts
  under the whole `Reconciliation conflict` bullet of
  `.agents/skills/finalize-changes/references/worker.md`
  (`scripts.md:476-482`), but that bullet
  (`worker.md:313-327`) also directs returning changed paths under landing
  step 3 and following `SKILL.md` `### Landing confirmation`, which do not
  apply to a pre-review catch-up.
- Size: the landing change grew `### Session fork-point repair` by about 600
  `bt-token-v1` and the change overall by about 685, as the static-checks
  `instruction-size` row measured against the pre-change tree, where its Plan
  had estimated about +120 words in that file and about +200 overall.

The diagnostics already know each situation the procedure enumerates: the
worktree (session or Coretide clone), the mode, whether a stash exists and its
SHA, whether the replay stopped, whether the abort or the restore failed, and
the primary tip (`AgentWorktreeSession.psm1:226-271`,
`Repair-SessionForkPoint.ps1:79-97`).

The change that added the catch-up landed without its review rounds ending on
a clean round, so this Plan's own review rounds are the first to cover this
rework together with that landed code.

## Design

Recommended (the author's choice; rationale: a program can decide every
command, so it moves out of prose per the root `AGENTS.md` instruction-changes
directive, and each finding above disappears with the text it was in):

1. Each failure diagnostic of `Repair-AgentWorktreeForkPoint`, and each
   blocked message of `Repair-SessionForkPoint.ps1` that wraps one, ends with
   the exact ordered recovery commands for the situation it detected, each as
   `git -C '<worktree>' ...` with the worktree it names, the stash SHA only
   when a stash exists, and the mode:
   - stopped replay (`-Advance`): stage the resolved paths, a continue command
     that cannot open an editor (recommended form: the scenario's
     `-c core.editor=true rebase --continue`; the executing session confirms
     it also holds when `GIT_EDITOR` is set, else uses a form that does), then
     `stash apply --index <sha>`, then, for the session worktree only, the
     baseline-recording command with the result's primary tip, and for the
     Coretide clone, the rerun of the `-Advance` command;
   - abort failed (plain mode): `rebase --abort`, then
     `stash apply --index <sha>`;
   - an abort of a stopped replay to return a blocker: `rebase --abort`, then
     `stash apply --index <sha>`;
   - restore failed: the index-refused fallback `stash apply <sha>`, the
     staged-only bytes at `<sha>^2`, and the untracked session copies at
     `<sha>^3`.
   The commands go into the existing `message` field; the
   `broken-engine-fork-point-repair/v1` JSON fields are unchanged.
2. `scripts.md` `### Session fork-point repair` drops the command list and
   keeps only the rules that need judgment: run the commands the diagnostic
   emits; resolve conflicts under only the hunk-resolution, binary-conflict,
   and abort rules of the `Reconciliation conflict` bullet; mark a resolved
   restore conflict with `git reset -q -- <path>` and keep primary's bytes for
   an untracked path primary also added; the stash is never dropped.
3. Cases in `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1` that run
   the emitted commands verbatim for the stopped engine replay, the stopped
   Coretide clone replay, and the plain-mode abort failure, and assert the
   local work is restored and the stash retained.

Change Workflow tier: Tier 2 — the trigger is scoped behavior of one tool:
the repair script's diagnostic text and its contract prose, with the result
schema, replay, stash, and baseline behavior unchanged. No C++, shader,
build, `.pack`, replay, wire, or live-verification exposure.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`
- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`

## In scope

- `Repair-AgentWorktreeForkPoint`: the text of its thrown diagnostics and its
  `$procedure` and `$recovery` strings.
- `Repair-SessionForkPoint.ps1`: the `message` text of its blocked results in
  both modes.
- `scripts.md` `### Session fork-point repair`: the recovery procedure and the
  paragraph after it, rewritten to the judgment rules in Design 2, with a net
  size reduction of that section.
- New or rewritten cases in `SessionSync.ps1` per Design 3.

## Out of scope

- The result schema and its version, the exit codes, and the caller-action
  table rows other than the recovery cross-reference.
- Replay, stash, restore, and baseline-recording behavior.
- `.agents/skills/finalize-changes/references/worker.md` `## Recovery`.
- Behavior the landing session recorded as the user's choice, which stays:
  the catch-up reuses the fork-point replay helper with no separate sync
  script; a conflicting session commit's replay stays stopped for the same
  worker under the landing conflict rules; recovery stash entries are kept,
  never dropped.

## Acceptance criteria

- Each scenario case in Design 3 passes by running only the commands the
  diagnostic emitted, with no editor opened, and the stash entry still listed
  afterward.
- `scripts.md` `### Session fork-point repair` names no recovery `git` command
  a diagnostic emits, and its reference to the `Reconciliation conflict`
  bullet is limited to the hunk-resolution, binary-conflict, and abort rules.
- The static-checks `instruction-size` row reports a net reduction for
  `scripts.md` against the executing session's baseline.
- `/external-skill-creator` validation passes for `finalize-changes`, and the
  static-checks runner passes for the changed files.

## Notes

- The line numbers above are the code and prose as the catch-up change landed
  them.
