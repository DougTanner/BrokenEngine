# AgentTools Landing

Load only when the landing-commit/landed diff changes a non-Markdown path under
`Tools/WorktreeCli/`, `Tools/AgentHarness/`, or `Tools/ToolCommon/`, or changes
`Common/Sha256Hasher.h`, `Common/ProcessPriority.h`, or `Common/DebugDefines.h`,
which the tools compile by path. This is the exhaustive authoritative
shared-artifact trigger; ordinary Git changes, Markdown in those trees,
landing-commit build outputs, data reads, locks, and claims do not qualify.

These trigger paths are shared tool infrastructure: every linked worktree
consumes the same authoritative binaries. When a change to them could break
another live worktree — a changed CLI contract, a changed lock, claim, or
tracked Plan marker format, or a behavior other sessions depend on mid-run —
main relays a pause warning to the user before primary advances. For a tracked
format-version bump (such as a Plan marker bump), warn that peer sessions must
stop starting scheduler operations (`plan claim-next`, `plan validate`) and
landings ([`worker.md`](worker.md) steps 9-10) and let in-flight ones finish
before acknowledging the pause, stay paused through verified promotion
(including any failure and retry) so the unpromoted binary cannot heal live
claims against migrated primary files, and reconcile their checkouts with the
migrated primary before resuming any command that parses local Plans
(`plan list`, `plan claim-next`, `plan validate`, `plan complete`,
`plan reject`). Once the pause is acknowledged, compare the live primary Plan
trees with `candidate.parent` (per private project, its prepared commit's
parent, or its session clone's `HEAD` when it has none); on any difference,
prepare this landing again (sync, migrate, and rerun the Executable Plan check)
before advancing. Peer sessions
prepare again any landing they prepared before the migration landed (sync,
migrate, and rerun its acceptance table) before it runs. When a change cannot
affect another live worktree, continue without a pause.

Before the landing summary, run `../scripts/Wait-AgentToolsQuiescence.ps1` using
the canonical invocation in [`scripts.md` Invocation](scripts.md#invocation).
`shared-quiescence` is a typed retry with no user authority: wait only
for its retry interval, then reconcile because primary may have advanced.
Invalid exclusion-ledger state requires authority and is never bypassed.

The summary states that landing replaces the authoritative AgentTools binaries
consumed by every linked worktree and names changed CLI contracts.

Wrapper bootstrap is the only in-place shared-Output build path. It runs in
session setup at each worktree creation or `/reset-worktree` under its global
mutex, incrementally rebuilds WorktreeCli, AgentHarness, and ThirdParty, and
best-effort prebuilds DataPacker and ModelViewer Release for worktree seeds; it
also runs on demand with `-SharedDataOnly`, which builds only the DataPacker
prebuild and refreshes Shared data. Routine builds consume immutable primary
outputs and never promote or copy tools.

## Post-landing AgentTools promotion

After a triggered landing, main dispatches a `/compile` `builder` for the
`WorktreeCli` and `AgentHarness` Release candidates from the landed commit
([`/compile` worker Steps](../../compile/references/worker.md#steps)), then a
fresh `implementer` to pass them via `-WorktreeCliCandidate` and
`-AgentHarnessCandidate` to `../scripts/Invoke-AgentToolsPromotion.ps1`
([`scripts.md`](scripts.md#invocation)), which backs up the previous pair and
rolls back on failure. Main withholds `SESSION COMPLETE` and
`/reset-worktree?` until promotion exits 0 with `status: pass` and
`promoted: true`. Promotion failure never rewinds the landed Git change: on any
failure, block, or rollback, report whether the previous pair was restored, a
verified pair remains, a retryable idle wait applies, or rollback failed with
its named backup.
