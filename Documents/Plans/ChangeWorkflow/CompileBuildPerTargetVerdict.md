<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T01:54:59.263Z","dependsOn":[],"tier":2} -->
# Emit a per-target build verdict from /compile instead of deriving it in the worker

## Context

`/compile` builds run through
`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`, which forwards each
WorktreeCli `broken-engine-build-result/v1` envelope to stdout unchanged (one
per build, Client first for `-Target ClientServer`). When a step after a build
fails, the script's top-level `catch` writes a
`post-build failure <target> <code> - <message>` line to stderr, naming
`$script:ActiveBuildTarget`, and exits with the first nonzero build code, else
`1`; for `ClientServer` that can stop the call before the Server envelope.

`.agents/skills/compile/references/worker.md` step 10 then has the compile
worker compute each requested target's outcome in prose from three inputs: the
requested targets, the emitted envelopes, and the target named in that stderr
line. The attribution the worker applies: the named target fails even when its
envelope reports `status: success`; each pair target left without an envelope
fails; each failure is reported as a failing-build row carrying that target's
own envelope fields unchanged (none for a target without an envelope), plus the
call's exit code and the stderr line. A failed DataPacker Release build that a
Local generation build runs first is reported as each requested build's
failing-build row citing that envelope.

Originating finding: a `/progressive-disclosure-review` pass over the compile
skill's session changes reported a Medium misplacement at the step 10
`post-build failure` bullet in `.agents/skills/compile/references/worker.md`:
the per-target verdict is a rule a program can decide, so under the root
`AGENTS.md` Instruction-changes directive (make a rule a script or tool result
wherever a program can decide it) the compile tooling should emit it. The
change that surfaced the finding deferred it at the Review and resolve
correctness wrap-up as added machinery beyond its scope; the attribution above
was approved in that change and is preserved here unchanged.

## Design

Recommended: `Invoke-CompileBuild.ps1` writes one final
`broken-engine-compile-verdict/v1` JSON line to stdout, after every forwarded
envelope, on every exit path once any build has run (the success path through
`Complete-CompileBuild` and the `$script:BuildStreamed` branch of the top-level
`catch`). It carries one entry per requested build target, in request order,
with that target's name, `status` (`success` or `fail`), and the cause of a
failure (its envelope's failing status, the `post-build failure` code naming
it, no envelope after a stopped pair, or a failed DataPacker Release
prerequisite), applying exactly the attribution in `## Context`. The script
keeps forwarding each envelope byte-verbatim and keeps the stderr line and exit
codes unchanged. Rationale: a distinct schema on stdout is captured by the
worker's existing step 9 block-per-line envelope file without new plumbing,
`.agents/skills/optimize-build-time/scripts/Measure-BuildTrace.ps1` already
ignores fenced blocks whose `schemaVersion` is not
`broken-engine-build-result/v1`, and the "no build ran" case still prints only
`broken-engine-compile-invoke-result/v1`, so classification by schema name
holds.

Step 10 of `.agents/skills/compile/references/worker.md` then reads each
target's outcome from the verdict entry and reports it with that target's
verbatim envelope (or none), the call's exit code, and the stderr line, and
the prose derivation in the `post-build failure` and `ClientServer` bullets is
replaced by that instruction. The script's header comment states the new final
stdout line as part of its stdout contract.

Tier 2 trigger: one skill's tool output contract plus an instruction edit that
changes the compile worker's behavior. No build/bootstrap coordination,
determinism/CRC, wire, serialization, `.pack`/`kiVersion`, replay, threading,
or trust-boundary exposure; envelope bytes, exit codes, and locking are
unchanged.

## Critical files

- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
- `.agents/skills/compile/references/worker.md`

## In scope

- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`: the header stdout
  contract comment; computing the per-target verdict from the requested
  targets, forwarded envelopes, and `$script:ActiveBuildTarget`; writing it as
  the final stdout line from `Complete-CompileBuild` and from the
  `$script:BuildStreamed` branch of the top-level `catch`.
- `.agents/skills/compile/references/worker.md` step 10: the `ClientServer`
  and `post-build failure` bullets and the DataPacker Release sentence, rewritten
  to report the verdict entries; step 9's sentence listing the stdout schemas,
  adding the verdict schema.

## Out of scope

- The `broken-engine-build-result/v1` and
  `broken-engine-compile-invoke-result/v1` schemas, their bytes, and WorktreeCli.
- Exit codes, the `post-build failure` stderr line format, locking, and data
  mode selection.
- `Measure-BuildTrace.ps1`, `/finalize-changes`, and other envelope consumers,
  beyond confirming they still read the envelopes unchanged.
- The compile skill's `SKILL.md` handoff shape.

## Acceptance criteria

- By code reading: every exit path of `Invoke-CompileBuild.ps1` after a build
  ran ends stdout with exactly one `broken-engine-compile-verdict/v1` line whose
  entries match the attribution in `## Context`, including a `ClientServer` call
  stopped by a `post-build failure` before the Server envelope (Client and
  Server both `fail`) and a failed DataPacker Release prerequisite.
- A successful `/compile` of `-Target ClientServer` prints both envelopes
  unchanged followed by a verdict with both entries `success`, and the worker's
  handoff reports those verdicts.
- `/external-skill-creator` validation of the compile skill passes.

## Notes

- No live `/agent-harness` run applies; the supplied evidence records no
  reproduced failing run, only the source and instruction trace above.
- Other Plans also edit `Invoke-CompileBuild.ps1` and `worker.md` in different
  regions; the overlap is minor and needs no ordering.
