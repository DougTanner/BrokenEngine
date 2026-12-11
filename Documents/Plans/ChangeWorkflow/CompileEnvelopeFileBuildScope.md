<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T00:51:35.425Z","dependsOn":[],"tier":2} -->
# Fix: /compile handoff — envelope file scope omits the DataPacker Release prerequisite build

## Context
2026-12-10, session branch claude/e906c07a-55e1-4312-8be9-736ee93549ea, a
`builder` `/compile` dispatch at the Run targeted pre-review checks step. The
dispatch ran Local generation game builds, ModelViewer included, in a linked
worktree. Before each one, `Invoke-CompileBuild.ps1` built DataPacker Release.
Each successful DataPacker build envelope appeared only as a
`compile-build: DataPacker Release build result: {...}` stderr line. The
dispatch's envelope file held only the three game build envelopes. The
ModelViewer call's DataPacker envelope existed only in inline host output. No
build failed.

Confirmed cause: the script and the handoff text disagree about which builds
the envelope file covers.
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`, in its header
  stdout contract and in the Local generation block: a successful prerequisite
  DataPacker Release build's envelope is added to `$script:Summary`, which
  `Write-CompileDiagnostic` writes to stderr with the `compile-build:` prefix.
  Only a failed DataPacker build's envelope goes to stdout, replacing the
  requested builds' envelopes.
- `.agents/skills/compile/references/worker.md` step 9 pipes only stdout into
  the envelope file. Its `Done when` asks for "each envelope's block".
- `.agents/skills/compile/SKILL.md` `## Handoff` `Evidence` row says the
  envelope file "holds each build's envelope block". Read literally, that
  includes the prerequisite DataPacker Release build, whose successful envelope
  can never reach the file.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 647d2a99-d181-4952-a58c-973230a987bf
- Worktree/branch UUID: e906c07a-55e1-4312-8be9-736ee93549ea
- Session branch: claude/e906c07a-55e1-4312-8be9-736ee93549ea
- Worktree: .claude\worktrees\BrokenEngine\e906c07a-55e1-4312-8be9-736ee93549ea
- Landing ref: claude/e906c07a-55e1-4312-8be9-736ee93549ea. The review ref the
  invoker passes to /next-plan-review is the commit that added this Plan,
  resolved with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  (with `<ref>` omitted when the recorded ref is gone or the command prints
  nothing). Review it only when that commit belongs to the observing session
  above alone; never review an aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design
The mismatch above is confirmed from current source, so no transcript review is
needed. Recommended fix: make the handoff text match the script's existing
stdout contract, not the reverse. In `.agents/skills/compile/SKILL.md`
`## Handoff`, scope the `Evidence` row's "each build's envelope block" to the
stdout envelopes. Those are the requested builds' envelopes, or a failed
DataPacker Release build's envelope in their place. State that a successful
prerequisite DataPacker Release build is reported only as its stderr
`compile-build:` line. If the wording of `references/worker.md` step 9 also
implies that envelope belongs in the file, adjust it the same way.

Rationale: moving the successful DataPacker envelope to stdout would break the
script's contract that stdout carries only the requested builds' envelopes.
Step 10's ClientServer classification depends on that contract. No handoff row
consumes a successful DataPacker Release envelope. If the fix session finds a
consumer that does need it, surface that for re-planning instead of changing
the script.

## Critical files
- `.agents/skills/compile/SKILL.md`
- `.agents/skills/compile/references/worker.md`

## In scope
- The `Evidence` row of `.agents/skills/compile/SKILL.md` `## Handoff`
- The envelope-file wording of step 9 in
  `.agents/skills/compile/references/worker.md`, only where it implies the
  successful DataPacker Release envelope belongs in the file

## Out of scope
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` and its stdout
  contract
- WorktreeCli's `broken-engine-build-result/v1` schema
- Every other `/compile` handoff row and worker step
- Any transcript path or transcript text in the repository

## Risk tier and invariants
Tier 2: an instruction-file edit that changes what a `builder` must place in
its envelope file and likely adds net text. It changes no build behavior.

## Acceptance criteria
- `.agents/skills/compile/SKILL.md` `## Handoff` and `references/worker.md` step
  9 describe envelope-file contents that `Invoke-CompileBuild.ps1`'s stdout
  contract can actually produce for a linked-worktree Local generation build.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.
