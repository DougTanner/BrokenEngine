<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T01:14:08.632Z","dependsOn":[],"tier":2} -->
# Decode Compile Build Output as UTF-8 in the Worker Capture

## Context

`.agents/skills/compile/references/worker.md` step 9 has the compile worker run
`Invoke-CompileBuild.ps1` in a child `pwsh` and pipe it to
`Tee-Object -Variable buildOutput`, then write each captured line into the
dispatch's build envelope file with `Add-Content`. The child's stdout reaches
the outer PowerShell as native-command output, which PowerShell decodes with
`[Console]::OutputEncoding`. `Invoke-CompileBuild.ps1` forwards its result
bytes unchanged as UTF-8, so on a console whose code page is not UTF-8 the
captured lines, the envelope blocks, and the lines echoed to stdout are
corrupted. A read-only probe through the same pipeline on code page 437
decoded U+2014 (UTF-8 `E2 80 94`) as U+0393 U+00C7 U+00F6 (`ΓÇö`), the code
page 437 reading of those three bytes.

Repository scripts that read UTF-8 from a child process already set the
decoding explicitly, for example `[Console]::OutputEncoding =
[Text.UTF8Encoding]::new($false)` in
`.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1`.

## Design

Recommended: prefix the step 9 build command with
`[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false);` so the outer
shell decodes the child's UTF-8 stdout correctly before `Tee-Object` and
`Add-Content` see it, and keep the rest of the command and its prose unchanged
apart from naming why the prefix is there. Rationale: it is the decode point
the probe implicates, it reuses the existing repository pattern, and it leaves
the script, which already emits correct bytes, unchanged.

Tier 2 trigger: an instruction-file edit that changes agent behavior (the
command the compile worker runs) inside one skill. No determinism/CRC, wire,
serialization, build/bootstrap coordination, or trust-boundary exposure.

## Critical files

- `.agents/skills/compile/references/worker.md`

## In scope

- The step 9 build-call command block and the sentence introducing it in
  `.agents/skills/compile/references/worker.md`.

## Out of scope

- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` and every other
  compile script.
- The envelope block format, fence literals, and the other step 9 bullets.
- Other skills' capture commands.

## Acceptance criteria

- On a console whose code page is 437, running the documented step 9 command
  shape with a child that writes U+2014 as UTF-8 captures and writes U+2014 to
  the envelope file and stdout, not `ΓÇö`.
- `/external-skill-creator` validation of the compile skill passes.

## Notes

No live `/agent-harness` run applies; the supplied evidence records the code
page 437 probe only, without its exact command lines.
