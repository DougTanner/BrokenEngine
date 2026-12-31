<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T21:20:45.595Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main prints `Temp/` evidence files whole

## Context

During `/next-plan` runs the main session prints the contents of `Temp/`
evidence files that a worker could have read from the path. One line per
incident entry of the key `main-prints-temp-evidence-file-contents`:

- 2026-12-17, `agy/7fc6eecc-8994-4674-893a-748a85abfaad`: `Get-Content` of a
  baseline hash list, size unmeasured. The implementer that needed it read the
  file itself, so a path and a count were enough.
- 2026-12-22, `claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe`: two evidence files
  read whole where a user decision and a launch needed only named sections, size
  unmeasured. In the same run a search of a JSON file for three keys returned
  13507 characters because each match carried nested records, a hash listing of
  a data cache folder returned 12151 characters where the question was whether
  two scenes were equal, and a picture batch listing, a list of recorded picks,
  and an enlarged picture also entered main.
- 2026-12-31, `claude/904beaf6-0cb4-482e-a7d6-cf4fdc9da42e`: `cat` of two
  verdict files and two handoff files with folder listings, 28530 characters in
  one result and a second result unmeasured. Citing the needed heading by path
  in the brief and reading only that heading would have been enough.

What the current tree shows:

- The rule already exists. `.agents/references/change-workflow.md`
  `### Resolving Ambiguity` limits main's direct reads to listed documents and
  to files an active step directs it to read, and routes every other read,
  including moved `Evidence` sections and file comparisons, to a `locator` or a
  bundled script. `.agents/references/subagent-reporting.md` `## Handoffs` says
  the same in its `Evidence` row.
- `.agents/skills/next-plan/SKILL.md` names single reads main must not make (the
  execution card, the snapshot, `## In scope`) but does not mention other
  `Temp/` evidence.
- No program stops such a read. `.agents/scripts/Invoke-PreToolUseHook.ps1`
  refuses only one kind of main-session print, a `git diff` patch
  (`$script:Messages.PatchDiff`, applied through `$refusePatchDiff` in
  `Get-ShellRuleViolation`).

Why main still prints these files is not confirmed; that is the investigation
part of this Plan.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:

- Client: claude
- Conversation session ID: 69fb9e7b-ea34-4a79-a3ee-408b031ff02c
- Worktree/branch UUID: 904beaf6-0cb4-482e-a7d6-cf4fdc9da42e
- Session branch: claude/904beaf6-0cb4-482e-a7d6-cf4fdc9da42e
- Worktree: .claude/worktrees/BrokenEngine/904beaf6-0cb4-482e-a7d6-cf4fdc9da42e
- Review target: this Plan's path,
  `Documents/Plans/ChangeWorkflow/StopMainPrintingEvidenceFiles.md`;
  `/next-plan-review` resolves it to the commit that added this Plan. A periodic
  Plan-history squash or a landing that deletes a similar file can make that
  lookup return an unrelated commit, so review the resolved commit only when it
  is attributable to the session recorded above alone (its diff limited to that
  session's files); never review an aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: the review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`: find which step or handoff left main needing a value that only the
file held, or whether main read a file it did not need. Only when the transcript
is genuinely needed, in a new session run
`/next-plan-review Documents/Plans/ChangeWorkflow/StopMainPrintingEvidenceFiles.md`
in bounded friction mode, supplying the recorded client and conversation session
ID. Then make the smallest fix inside the `## In scope` boundary below. If
root-causing shows the fix lies outside that boundary, surface it for
re-planning instead of expanding scope.

The author recommends a hook refusal over more prose, because the prose rule
already covers the case and root `AGENTS.md` `Instruction changes` asks for a
script wherever a program can decide. The suggested shape mirrors the
`PatchDiff` check: in a Claude Code main session, refuse a shell command that
prints a whole file under `Temp/` (`cat`, `Get-Content`, and their aliases)
unless it is piped, redirected, or bounded to a line range, with a message that
names the two correct forms: cite path plus heading to the worker, or ask a
`locator`. Settle these facts before choosing it:

- Some documented steps have main read a `Temp/` file directly:
  `.agents/skills/finalize-changes/references/scripts.md` (the complete
  `Temp/finalize-primary-movement-result.json`),
  `.agents/skills/sweep/SKILL.md` (`Temp/Sweep/Status.txt`), and
  `.agents/skills/refactor-candidates/SKILL.md` (its log). Search for others.
  Each must still work.
- The hook is registered for shell, write, and `Agent` calls, not for the `Read`
  tool (`.claude/settings.json`), so a whole-file `Read` would still pass.
- The hook treats no Antigravity CLI call as a main-session call (it passes
  `$false` for `$IsMainSession` there), so the first entry's client would be
  covered only by prose.

If those facts make a refusal wrong more often than right, the fallback is to
rewrite the existing sentence at its owner so it names `Temp/` evidence files,
without adding a second copy of the rule.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/change-workflow.md`
- `.agents/references/subagent-reporting.md`
- `.agents/scripts/Invoke-PreToolUseHook.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/scripts/Invoke-PreToolUseHook.ps1`: the header list, one
    `$script:Messages` entry, and the main-session check in
    `Get-ElementViolation` and `Get-ShellRuleViolation`
  - `.agents/references/change-workflow.md` `### Resolving Ambiguity`: the
    bullet on main's direct reads
  - `.agents/references/subagent-reporting.md` `## Handoffs`: the `Evidence` row
  - `.agents/skills/next-plan/SKILL.md`: the step or rule the investigation
    names as the cause

## Out of scope

- The landed change the session produced
- Reads of plan snapshots, `AGENTS.md` files, references, source, or Git output
  by main, which other incident keys record
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior, or an instruction edit that changes agent
behavior); escalate if the fix reaches build/bootstrap coordination. Never embed
transcript paths or home paths. The hook keeps failing open on its own errors,
and subagent calls stay unaffected.

## Acceptance criteria

- The recorded symptom no longer reproduces: with a hook fix, a main-session
  `cat` or `Get-Content` of a whole `Temp/` evidence file, supplied to
  `Invoke-PreToolUseHook.ps1` as hook JSON on stdin, exits `2` with the message;
  with a prose fix, the owning sentence names `Temp/` evidence files and the
  form to use instead
- With a hook fix, the same command carrying an `agent_id`, and every documented
  main read of a `Temp/` file, still exits `0`
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing

## Notes

- `Documents/Plans/ChangeWorkflow/DocumentSharedBranches.md` also edits
  `.agents/references/change-workflow.md`, in a different section; the two Plans
  are independent.
