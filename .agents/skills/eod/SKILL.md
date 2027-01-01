---
name: eod
description: End the day for the current wrapper session - stop new work, stop running subagents and record their continuation capsules, leave the worktree in a stable state without landing, and give the user the exact command that reattaches the worktree and resumes the session. Use only when the user explicitly invokes this skill.
disable-model-invocation: true
---

# End of Day

## Purpose

Stop the session at a stable point, save what the next session needs in the
worktree, and give the user the command that reattaches the worktree and
resumes the work.

## When to use

- The user explicitly invokes this skill to stop for the day and resume the
  session later.

## Steps

1. Limit the rest of the turn to the steps below, leaving every new dispatch,
   edit, build, harness run, and user question to the resumed session. Done
   when no new work has started.
2. Stop every running subagent and background command with the host's stop,
   except a `/finalize-changes` worker, which may be changing primary: let it
   finish and keep its landing outcome for steps 5 and 7. Done when the host
   reports nothing running.
3. Build each stopped worker's continuation capsule from its partial evidence,
   as [`subagent-reporting.md`](../../references/subagent-reporting.md)
   `## Whether a worker is still running, and interruption` describes. Done
   when every stopped worker has one.
4. Inside a `/next-plan` run, take `Worktree`, `Branch`, `PrimaryRoot`, and the
   recorded `Baseline` from context as
   [`subagent-reporting.md`](../../references/subagent-reporting.md)
   `## Task brief` directs; otherwise, from the worktree root, run
   `Get-AgentWorktreeSessionContext` as that file's `## Session baseline`
   shows. Run `git status --porcelain` either way. Done when `Worktree`,
   `Branch`, `PrimaryRoot`, `Baseline`, and the uncommitted files are in
   context.
5. Write `Temp/eod-resume.md` in the worktree, replacing any earlier copy. Open
   it with: "Resume from this file: take the current `Baseline` from the
   `/next-plan` run's recorded context when this conversation holds it,
   otherwise run `Get-AgentWorktreeSessionContext` as
   `.agents/references/subagent-reporting.md` `## Session baseline` shows. If
   that `Baseline` differs from the one recorded here, record the new one and
   rerun every build and check recorded at the old one. Then redispatch each
   stopped worker as a fresh worker of the same role carrying its capsule, then
   take the next action." Then import
   `./.agents/scripts/AgentWorktreeSession.psm1` and run
   `Confirm-AgentWorktreeSave '<Worktree>' '<PrimaryRoot>'`. Done when the file
   holds every item listed next, or `none` for it, and that call returned the
   local time until which `/cleanup-worktrees` keeps the worktree, or its error.
   - Objective and current Change Workflow step.
   - Each stopped worker's role and continuation capsule.
   - The finished `/finalize-changes` worker's landing outcome.
   - Uncommitted files, and builds or checks still open.
   - `Baseline`, as the commit every recorded build and check ran against.
   - Each pending user question, verbatim.
   - The next action.
6. If `Branch` starts with `claude/`, `codex/`, or `agy/`, call
   `Format-AgentWorktreeReattachCommand` (from
   `./.agents/scripts/AgentWorktreeSession.psm1`) with that client, `Worktree`,
   and `-Resume` from `$env:CLAUDE_CODE_SESSION_ID`, `$env:CODEX_THREAD_ID`, or
   `$env:ANTIGRAVITY_CONVERSATION_ID` when set, for PowerShell 7 at
   `PrimaryRoot`. Conversation note: `-Resume` resumes directly; otherwise
   `claude/` opens the picker and `codex/` or `agy/` starts a new conversation.
   Done when built, or no prefix matches.

7. End the turn. Done when its final message names what stopped, step 5's
   landing outcome, uncommitted files, open builds or checks, pending questions,
   the resume file, until when the worktree and a held Plan claim are kept, or
   step 5's error, the command, where to run it, its Conversation note, and the
   prompt `Read Temp/eod-resume.md and resume the session from it.`

## Rules

- Leave every change uncommitted in the retained worktree; landing,
  committing, and worktree removal wait for the resumed session, apart from
  what a `/finalize-changes` worker left running in step 2 completes.
- Write the final message under
  [`change-workflow.md`](../../references/change-workflow.md)
  `### User Interaction`.
