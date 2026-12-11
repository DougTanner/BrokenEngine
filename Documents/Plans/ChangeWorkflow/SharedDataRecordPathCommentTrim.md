<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T16:14:46.180Z","dependsOn":[],"tier":1} -->
# Trim the Get-AgentSharedDataRecordPath comment to the record's location

## Context

The comment above `Get-AgentSharedDataRecordPath` in
`.agents/scripts/AgentScriptCommon.psm1` restates which builds write the Shared
data record ("every successful /compile Client or Server build of Target and
Configuration writes, selective builds included") and the record's contents
(format marker, `GameDataDirectory`, and for a Shared build only the
directory's listing). `.agents/skills/compile/references/runtime-data-mode.md`
already owns that rule: its paragraph on Shared data provenance states that
every successful `/compile` Client or Server build, selective included, writes
the record from `Engine.props` target `PublishSharedDataRecord`, and lists the
same contents. The two copies can drift, against the root `AGENTS.md`
progressive-disclosure directive.

Originating finding: a progressive-disclosure review (Medium, duplication) at
the Review and resolve correctness step of the change that moved Shared data
record publication into WorktreeCli's build lock, accepted and deferred as a
separable item. Reviewed source revision: baseline
`20c83d7fa8b95af5e9e084998fdded75616b8a9a` plus that change's session edits.
Root cause is the duplicated text itself, proven by reading both sites.

## Design

Rewrite the comment above `Get-AgentSharedDataRecordPath` so it states only
the record's location: the per-target, per-configuration record file under the
gitignored per-worktree game `Output` directory. Leave the Client/Server
eligibility rule (selective builds included) and the record contents in
`runtime-data-mode.md` only. Recommendation: drop the contents list too, since
`Write-AgentSharedDataRecord` and the reference both carry it; keep one short
line.

## Critical files

- `.agents/scripts/AgentScriptCommon.psm1`

## In scope

- `.agents/scripts/AgentScriptCommon.psm1`: the comment lines directly above
  `function Get-AgentSharedDataRecordPath`.

## Out of scope

- `.agents/skills/compile/references/runtime-data-mode.md`, which keeps the
  rule unchanged.
- Code in `Get-AgentSharedDataRecordPath`, `Write-AgentSharedDataRecord`,
  `Get-AgentSharedDataRecord`, `$SharedDataRecordFormat`, and every other
  comment in the module.
- `Engine/Platforms/VisualStudio2026/Engine.props` and the `/compile` scripts.

## Risk triggers and invariants

- Tier 1: comment-only edit in one script module; no behavior, signature, or
  invariant exposure.
- No determinism, CRC, wire, `.pack`, `kiVersion`, threading, or build
  exposure; no live verification.

## Acceptance criteria

- The diff is decisive: the `Get-AgentSharedDataRecordPath` comment names only
  the record's location, and the Client/Server eligibility and selective-build
  wording appears only in `runtime-data-mode.md`.

## Notes

- Found by `/progressive-disclosure-review`; no further diagnosis needed.
