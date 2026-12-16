<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T16:26:07.960Z","dependsOn":[],"tier":2} -->
# Add -NonInteractive to remaining skill bundled-script commands

## Context

During preparation of a Change Workflow skill update to add `-NonInteractive`
to `Measure-Tokens.ps1` invocations, four pre-existing sibling skill files
outside that change's scope were found to document bundled repository script
calls using `pwsh -NoProfile -Command` without `-NonInteractive`:

- `.agents/skills/agent-harness/references/private-lan-firewall.md:36` (fenced
  block lines 35-37):
  `pwsh -NoProfile -Command "& '.agents/skills/agent-harness/scripts/Invoke-PrivateLanFirewallReadinessCheck.ps1' -ExecutablePath '<exact client executable path>','<exact server executable path>'"`
- `.agents/skills/code-style-review/SKILL.md:42` (`## Inputs`, lines 39-46):
  `pwsh -NoProfile -Command "& '.agents/scripts/Find-SessionCandidates.ps1' -RepositoryRoot '<absolute repository toplevel>' -Path '<file>','<file>'"`
- `.agents/skills/code-style-review/references/worker.md:129` (`## Steps` step
  6, rule 47 bullet, lines 127-137):
  `pwsh -NoProfile -Command "& '.agents/scripts/Invoke-IncludeOrderCheck.ps1' -RepositoryRoot '<absolute repository toplevel>' -Path '<file>','<file>' -Fix"`
- `.agents/skills/sweep/references/types/style-guide.md:20,27` (`## Find rules`,
  Procedure steps 1 and 2, lines 17-32):
  - line 20:
    `pwsh -NoProfile -Command "& '.agents/scripts/Find-SessionCandidates.ps1' -RepositoryRoot '<repository root>' -Path <scanner path arguments>"`
  - line 27:
    `pwsh -NoProfile -Command "& '.agents/scripts/Invoke-IncludeOrderCheck.ps1' -RepositoryRoot '<repository root>' -Path <scanner path arguments>"`

Root `AGENTS.md` `Bundled scripts` (lines 115-132) requires agents to run every
repository script as documented, to pass `-NonInteractive` so an omitted
mandatory parameter fails instead of blocking stdin, and to invoke array
parameters with:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '<repo-relative path>' -Param 'a','b'"
```

Confirmed root cause: all five documented invocations omit `-NonInteractive`
when calling bundled scripts that declare mandatory parameters:

- `.agents/skills/agent-harness/scripts/Invoke-PrivateLanFirewallReadinessCheck.ps1:3-4`
  declares `[Parameter(Mandatory = $true)] [string[]] $ExecutablePath`.
- `.agents/scripts/Find-SessionCandidates.ps1:10,15` declares
  `[Parameter(Mandatory)][string] $RepositoryRoot` and
  `[Parameter(Mandatory, ParameterSetName = 'WholeFile')][string[]] $Path`.
- `.agents/scripts/Invoke-IncludeOrderCheck.ps1:30` declares
  `[Parameter(Mandatory)][string] $RepositoryRoot`.

Following any of these five documented commands verbatim runs PowerShell
interactively and blocks waiting on stdin if a mandatory parameter is omitted.

Pre-existing and out-of-scope proof: all four files are unchanged from baseline
commit `58351c95b0cb7f1ac527e289b8cc3394c60bfbea` and sat outside the
`Measure-Tokens.ps1` caller update's approved scope.

## Design

Recommended fix: insert `-NonInteractive` immediately after `-NoProfile` in
each of the five documented `pwsh -NoProfile -Command` invocations across the
four files, keeping the `-Command` array-parameter form, script paths,
arguments, and surrounding prose intact (rewrapping only an edited paragraph if
needed per root `AGENTS.md` `Prose wrapping`):

1. `.agents/skills/agent-harness/references/private-lan-firewall.md:36`:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '.agents/skills/agent-harness/scripts/Invoke-PrivateLanFirewallReadinessCheck.ps1' -ExecutablePath '<exact client executable path>','<exact server executable path>'"
```

2. `.agents/skills/code-style-review/SKILL.md:42`:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '.agents/scripts/Find-SessionCandidates.ps1' -RepositoryRoot '<absolute repository toplevel>' -Path '<file>','<file>'"
```

3. `.agents/skills/code-style-review/references/worker.md:129`:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '.agents/scripts/Invoke-IncludeOrderCheck.ps1' -RepositoryRoot '<absolute repository toplevel>' -Path '<file>','<file>' -Fix"
```

4. `.agents/skills/sweep/references/types/style-guide.md:20,27`:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '.agents/scripts/Find-SessionCandidates.ps1' -RepositoryRoot '<repository root>' -Path <scanner path arguments>"
pwsh -NoProfile -NonInteractive -Command "& '.agents/scripts/Invoke-IncludeOrderCheck.ps1' -RepositoryRoot '<repository root>' -Path <scanner path arguments>"
```

Rationale: this brings all four remaining bundled-script `-Command` sites in
`.agents/skills/` into compliance with root `AGENTS.md` `Bundled scripts`
without altering any script's parameter contract or any other skill guidance.

## Critical files

- `.agents/skills/agent-harness/references/private-lan-firewall.md`
- `.agents/skills/code-style-review/SKILL.md`
- `.agents/skills/code-style-review/references/worker.md`
- `.agents/skills/sweep/references/types/style-guide.md`
- `.agents/skills/agent-harness/scripts/Invoke-PrivateLanFirewallReadinessCheck.ps1`
  (read only)
- `.agents/scripts/Find-SessionCandidates.ps1` (read only)
- `.agents/scripts/Invoke-IncludeOrderCheck.ps1` (read only)
- `AGENTS.md` (read only)

## In scope

- `.agents/skills/agent-harness/references/private-lan-firewall.md` (lines
  35-37): add `-NonInteractive` to the documented
  `Invoke-PrivateLanFirewallReadinessCheck.ps1` `pwsh` invocation.
- `.agents/skills/code-style-review/SKILL.md` (`## Inputs`, lines 39-46): add
  `-NonInteractive` to the documented `Find-SessionCandidates.ps1` whole-file
  `pwsh` invocation and rewrap only that edited paragraph if needed.
- `.agents/skills/code-style-review/references/worker.md` (`## Steps` step 6,
  rule 47 bullet, lines 127-137): add `-NonInteractive` to the documented
  `Invoke-IncludeOrderCheck.ps1` `pwsh` invocation and rewrap only that edited
  bullet if needed.
- `.agents/skills/sweep/references/types/style-guide.md` (`## Find rules`,
  Procedure steps 1 and 2, lines 17-32): add `-NonInteractive` to the
  documented `Find-SessionCandidates.ps1` and `Invoke-IncludeOrderCheck.ps1`
  `pwsh` invocations and rewrap only those edited steps if needed.

## Out of scope

- Every other section and line of the four edited skill files.
- All other files in `.agents/skills/agent-harness/`,
  `.agents/skills/code-style-review/`, and `.agents/skills/sweep/`.
- `.agents/skills/agent-harness/scripts/Invoke-PrivateLanFirewallReadinessCheck.ps1`,
  `.agents/scripts/Find-SessionCandidates.ps1`,
  `.agents/scripts/Invoke-IncludeOrderCheck.ps1`, and `AGENTS.md`.
- Non-bundled inline PowerShell commands such as
  `.agents/skills/analyze-diagsession/references/capture-forensics.md:9`.

## Risk tier and invariants

Tier 2 (`.agents/references/risk-tiers.md`): edits instruction files under
`.agents/` covered by root `AGENTS.md` `Instruction changes` in a way that
changes agent behavior (adds `-NonInteractive` to documented script invocations
executed by workers, adding net text), with no Tier-3 surface touched.

No determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire,
client/server affinity, threading, allocation, shader, build, or
live-verification exposure.

Invariants preserved:

- Each of the five updated commands keeps its existing `-Command` array
  invocation form, repo-relative script path, and parameter list while
  conforming to root `AGENTS.md` `Bundled scripts` (lines 115-132).
- No script parameter contract or unrelated skill rule changes.

## Acceptance criteria

- `git diff` against session baseline shows only the five `pwsh` command
  invocations (plus any required paragraph rewrap) changed across
  `.agents/skills/agent-harness/references/private-lan-firewall.md:36`,
  `.agents/skills/code-style-review/SKILL.md:42`,
  `.agents/skills/code-style-review/references/worker.md:129`, and
  `.agents/skills/sweep/references/types/style-guide.md:20,27`, and each uses
  `pwsh -NoProfile -NonInteractive -Command`.
- `pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path <skill>`
  exits 0 and reports `VALID` for `.agents/skills/agent-harness`,
  `.agents/skills/code-style-review`, and `.agents/skills/sweep`.
- The static-checks runner (`.agents/scripts/Invoke-StaticChecks.ps1`), invoked
  as `.agents/references/change-workflow.md` documents it, exits 0 with every
  triggered check passing.

## Notes

- A scan of all `.agents/**/*.md` files at baseline
  `58351c95b0cb7f1ac527e289b8cc3394c60bfbea` found no other bundled-script
  `pwsh -NoProfile -Command` or `pwsh -NoProfile -File` invocation omitting
  `-NonInteractive`.
