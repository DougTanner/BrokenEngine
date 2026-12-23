<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T22:38:45.343Z","dependsOn":[],"tier":3} -->
# Fix: Resolve-CompileContext.ps1 — builds that must be Local time out on the bootstrap mutex

## Context

Owner: `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`. Symptom:
`shared-data.refresh-timeout` while waiting on the AgentTools bootstrap mutex,
for builds whose data mode is Local.

- 2026-12-09, `agy/7a736455-ff49-4044-b039-ba93cd58f041`:
  `Resolve-CompileContext.ps1` returned `blocked`,
  `shared-data.refresh-timeout` on 3 consecutive `/compile` runs, including
  inside `Invoke-CompileBuild.ps1`, although the mode was Local
  (`inputs-differ`). Cost: 3 retries and 2 user stop/resume turns.
- 2026-12-16, `agy/5b3c6cb6-aa5b-4eba-bc6d-1689819e475d`:
  `Resolve-CompileContext.ps1` without `-Target` returned
  `shared-data.refresh-timeout`. Cost: 4 required builds skipped and the
  builder dispatched again; the retry passed all 4. The entry does not record
  the mode the retry resolved.
- 2026-12-23, `claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71`:
  `Resolve-CompileContext.ps1 -Project BrokenEngineSandbox` exited 2 with
  `shared-data.refresh-timeout` while a peer session held the mutex; the retry
  passed and resolved Local, because three data inputs differed from the stamp.
  Cost: one repeated context resolution.

Confirmed from source:

- `Resolve-AgentSharedDataStatus` (`.agents/scripts/AgentScriptCommon.psm1:355`)
  takes the bootstrap mutex at line 372 to read the stamp, before it compares
  any data input. `Invoke-AgentBootstrapLock` (line 525) throws
  `TimeoutException` when its default wait ends, and
  `Resolve-CompileContext.ps1:381` turns that into the blocked result. So a
  worktree whose changed inputs already rule out Shared still waits, then fails.
- `Bootstrap-AgentTools.ps1:451` holds that mutex across the AgentTools and
  ThirdParty builds, the DataPacker prebuild, and every game's data export. Its
  comment at lines 493-498 accepts long holds for peer bootstrap runs. The
  static-checks WorktreeCli self-test (`StaticChecks.psm1:1136`) also holds it.
- During a refresh the holder deletes the old stamp before the export
  (`Bootstrap-AgentTools.ps1:1162`) and afterwards writes one naming the primary
  `HEAD` it recorded. The stamp a waiter finally reads is therefore the one
  present now, or one for primary `HEAD`.

The entries do not record which holder, or which phase of it, caused each
timeout.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: claude
- Conversation session ID: 7d93432f-36a0-4e01-8aef-920f45af734d
- Worktree/branch UUID: 49200d96-8e7a-4d93-90bf-840dd8a7fc71
- Session branch: claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71
- Worktree: .claude\worktrees\BrokenEngine\49200d96-8e7a-4d93-90bf-840dd8a7fc71
- Landing ref: claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71
  The recording session is the observing session, and worktree reuse moves its
  branch past its landing, so the invoker never reviews the ref itself: it
  resolves the ref to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: the review requires the conversation session ID above.

## Design

First re-confirm the source facts in `## Context` against the current tree.
Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block defines, the recorded client, and the recorded conversation
session ID.

Recommended fix, all inside `Resolve-AgentSharedDataStatus`, for its first stamp
read:

1. Try the mutex with a zero wait. When it is free, everything proceeds exactly
   as today, with no added Git scan.
2. When it is held, read the stamp without the mutex and run
   `Get-AgentDataInputChanges` against primary `HEAD` and, when the stamp names
   a commit that resolves, against that commit too.
3. When the worktree's data inputs differ from every commit compared, return at
   once: `inputs-differ` with the differences from the stamp commit, or
   `stamp-missing`/`stamp-unresolvable` with the differences from primary `HEAD`
   when there is no usable stamp commit. All of these already mean Local.
4. In every other case, including any failure of the unlocked read or of the
   primary `HEAD` lookup, take the mutex with the current wait and continue as
   today. Shared is still decided only under the mutex.

Why compare both commits: comparing with the old stamp alone would send a new
session, whose inputs equal primary `HEAD`, into a full Local export while a
peer's refresh is about to make Shared valid for it. If `HEAD` moves during the
check, the worst result is a Local build where Shared would have done.

Alternative considered: a longer wait. It leaves builds that need nothing from
the refresh waiting on it, and a missing-data export can hold the mutex for
hours.

If the fix proves to lie outside `## In scope`, surface it for re-planning
instead of expanding scope.

## Critical files

- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/skills/compile/references/runtime-data-mode.md`

## In scope

- Confirming the root cause as `## Design` states.
- `Resolve-AgentSharedDataStatus`, and `Get-AgentSharedDataStamp` only for how
  it opens the stamp file, plus the comments on these two functions and on
  `Invoke-AgentBootstrapLock` that the change makes untrue.
- `Resolve-CompileContext.ps1`: only comments or the timeout message, if the
  change makes them untrue.
- `runtime-data-mode.md`: the `Resolve-AgentSharedDataStatus` bullet in
  `## Mode selection` and the mutex sentence in
  `## Wrapper bootstrap Shared-data refresh`.

## Out of scope

- How long `Bootstrap-AgentTools.ps1` or the static checks hold the mutex, and
  the default wait.
- Builds whose inputs match the stamp or primary `HEAD`: they still wait and can
  still time out, including one that ends Local only because of a
  `thirdparty-candidate` row.
- `Test-SharedDataUnchanged` in `Invoke-CompileBuild.ps1`, which only Shared
  builds call.
- The change the observing session landed, unrelated skills and scripts, and any
  transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 3: the change alters when a build waits on the PC-global bootstrap mutex,
which is build/bootstrap coordination that can block other sessions
(`.agents/references/risk-tiers.md`). No engine code, pack format, or simulation
state changes.

- `stamp-match` is returned only after reads and the recheck made under the
  mutex.
- The unlocked read must not break the holder. `Get-AgentSharedDataStamp` reads
  the stamp with `ReadAllText`, which does not share deletes, so an unlocked
  reader could make the bootstrap's stamp deletion fail and abort its refresh.
  Open the stamp with the sharing the publish-identity read in the same function
  already uses.
- A stamp read halfway through a write must lead to step 4 or to a Local
  result, never to Shared.
- The other caller, `Invoke-AgentLinkedWorktreeSharedDataCheck`, still rejects
  the build for every reason other than `stamp-match`.
- Plan review should weigh two effects. A Local build can now start while the
  holder is building the primary ThirdParty library it links; non-game targets
  already do, since they skip the stamp read. And while the holder is exporting,
  the Local build's own DataPacker run waits, without a limit, on the
  `BrokenEngineDataPacker` mutex.

## Acceptance criteria

Check these without holding the real mutex, which would block other sessions.
The mutex name comes from the primary checkout's path, so pass
`-PrimaryCheckout` a scratch clone of the repository made under `Temp/`, with
its own stamp and publish-identity files, and hold only that clone's mutex from
a second process. The supplied evidence records no setup that reproduces the
original contention.

- Mutex held, inputs differing from the stamp commit and from the clone's
  `HEAD`: `Resolve-CompileContext.ps1` exits 0 with `dataBuildMode` `Local` and
  reason `inputs-differ`, without waiting for the holder.
- The same with the stamp file absent: exit 0, `Local`, `stamp-missing`, without
  waiting.
- Mutex held, inputs equal to the clone's `HEAD` but not to the stamp commit:
  the script waits, and once the holder writes a stamp for `HEAD` and releases,
  it resolves `Shared`.
- Mutex free: the mode and reason are the same as before the change for matching
  inputs, differing inputs, and an absent stamp.
- The stamp file can be deleted while an unlocked read has it open.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

Three workflow-incident entries for this owner and symptom produced this Plan;
`## Context` restates them, and the entry files were deleted when it was
created.
