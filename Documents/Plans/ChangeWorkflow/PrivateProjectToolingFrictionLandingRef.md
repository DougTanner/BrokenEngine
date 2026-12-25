<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-25T04:01:19.253Z","dependsOn":[],"tier":2} -->
# Support Private-Project Plans in Tooling-Friction `Landing ref` Lookup

## Context

`.agents/skills/create-follow-up-plans/references/tooling-friction-plan-template.md`
(lines 35–55) documents the `Landing ref` provenance field for tooling-friction
follow-up Plans. When `Observed in an earlier session` is absent, lines 43–50
instruct resolving `<ref>` to the commit that added the Plan by running:

`git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`

(or the same command with `<ref>` omitted when the recorded ref is gone or
prints nothing).

Under `Documents/Plans/AGENTS.md` `## Plan files` and
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`, tooling-friction
Plans for private-project owners (`Projects/<Project>/...`) live inside that
project's gitignored nested Git repository at
`Projects/<Project>/Documents/Plans/<Area>/<Name>.md`. Two repository facts
break the documented lookup for those Plans:

1. Running `git log --follow --diff-filter=A` at the engine repository root
   cannot see files under `Projects/<Project>/`, because that directory is
   ignored by the root Git repository and tracked only in the nested repository.
2. `.agents/scripts/Initialize-AgentWorktreeSession.ps1` (lines 92–119) clones
   each private project repository onto its own branch rather than the engine
   `<claude|codex|agy>/<uuid>` session branch, so passing the engine session
   branch as `<ref>` to `git -C Projects/<Project> log` also fails to resolve a
   ref inside the nested repository.

This gap was reported by `/external-skill-creator` validation during the
generic autonomous-project-mode change, which updated
`.agents/skills/create-follow-up-plans/references/worker.md` for
private-project `WorkflowIncidents/` entry deletion while leaving
`tooling-friction-plan-template.md` out of scope.

## Design

The author recommends updating the `Landing ref` bullet in
`.agents/skills/create-follow-up-plans/references/tooling-friction-plan-template.md`
(lines 35–55) to cover both repository locations in one place:

- Keep the existing engine-root command (`git log --follow --diff-filter=A -n 1
  --format=%H <ref> -- <this plan path>`, falling back to omitting `<ref>`) for
  engine Plans under `Documents/Plans/<Area>/<Name>.md`.
- Add the nested-repository case for private-project Plans under
  `Projects/<Project>/Documents/Plans/<Area>/<Name>.md`: run
  `git -C Projects/<Project> log --follow --diff-filter=A -n 1 --format=%H`
  against the project-relative path (`Documents/Plans/<Area>/<Name>.md`), using
  a ref valid in that nested repository (such as that repository's recorded
  landing commit hash) or omitting `<ref>` because session clones do not carry
  the engine `<claude|codex|agy>/<uuid>` session branch.
- Preserve the existing single-session attribution check against aggregate or
  multi-session squash commits for both cases.
- Keep all phrasing strictly engine-generic (`Projects/<Project>/...`), with
  zero private project names or details, and tighten existing wording where
  practical to stay within the `instruction-size` budget.

Rationale: `tooling-friction-plan-template.md` is the single owner of the
`Landing ref` lookup instructions. Adding the nested-repo `-C` and
project-relative path form directly beside the engine-root form fixes the
broken lookup without adding a second template or duplicating provenance prose.

## Critical files

- `.agents/skills/create-follow-up-plans/references/tooling-friction-plan-template.md`

## In scope

- `.agents/skills/create-follow-up-plans/references/tooling-friction-plan-template.md`:
  the `Landing ref` bullet (lines 35–55) covering engine-root and nested
  private-project Plan lookup.

## Out of scope

- `.agents/skills/create-follow-up-plans/SKILL.md` and
  `.agents/skills/create-follow-up-plans/references/worker.md`.
- `.agents/skills/next-plan-review/` and
  `.agents/skills/next-plan-review/scripts/Find-AgentSessionTranscript.ps1` (if
  passing a nested private-project commit hash to `/next-plan-review` needs
  script support, file a separate Plan).
- `.agents/skills/next-plan/references/follow-up-provenance.md` and
  `.agents/scripts/Add-WorkflowIncident.ps1`.
- Any private project repository file, name, path, or design detail.

## Risk triggers and invariants

- **Tier 2** (`.agents/references/risk-tiers.md`): edits an instruction file
  under `.agents/` covered by root `AGENTS.md` `Instruction changes` that
  changes agent behavior for private-project `Landing ref` resolution; touches
  no Tier 3 surface (no determinism/CRC, wire/protocol, serialization/data
  layout, save/replay, threading, trust boundary, build/bootstrap coordination,
  or independently owned subsystems).
- Zero private project names, paths, or details appear in any public file.
- No transcript path or home-directory prefix enters the template.
- Engine-root lookup and the single-session attribution guard remain intact.

## Acceptance criteria

1. `.agents/skills/create-follow-up-plans/references/tooling-friction-plan-template.md`
   documents both the engine-root lookup for `Documents/Plans/...` and the
   nested-repository lookup (`git -C Projects/<Project> log --follow
   --diff-filter=A -n 1 --format=%H ... -- Documents/Plans/...`) for
   `Projects/<Project>/Documents/Plans/...`, accounting for nested clones not
   carrying the engine session branch ref.
2. `/external-skill-creator` (`mode: validate`) passes on
   `.agents/skills/create-follow-up-plans/`.
3. `Invoke-StaticChecks.ps1`, invoked as `.agents/references/change-workflow.md`
   Run targeted pre-review checks documents it, reports every triggered row
   passing, and zero private project names or details appear in the diff.

## Notes

No build or live `/agent-harness` run is needed; skill validation,
`Invoke-StaticChecks.ps1`, and checking the documented `git -C` command form
against a nested repository settle the acceptance criteria.
