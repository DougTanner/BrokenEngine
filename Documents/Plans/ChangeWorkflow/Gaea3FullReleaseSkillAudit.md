<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-13T02:44:34.421Z","dependsOn":[],"tier":2} -->
# Audit Gaea 3 Skills Against Gaea 3.0.0.3000 Full Release

## Context

The installed Gaea 3 binaries under `C:\Program Files\QuadSpinner\Gaea 3\`
(`Gaea.exe`, `Gaea.Swarm.exe`, `Gaea.SwarmHost.exe`, `Diagnostics.exe`, and
`Gaea.Protocol.exe`) were upgraded from Public Beta `3.0.0.2820` to full
release `3.0.0.3000+d432f9da0f5203c6faecec593cb50df1063761cd`. All Gaea 3
skills (`gaea3-load`, `gaea3-modify`, `gaea3-save`, `gaea3-diagnose`,
`gaea3-shared`) and the Gaea 3 paths in `gaea-run` and `gaea2-shared` were
authored against Public Beta `3.0.0.2820`.

A live probe against `3.0.0.3000` on `2026-12-12` found three concrete gaps:

1. **Lost Swarm stdout diagnostics**:
   `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1:757-760` launches
   `Gaea.Swarm.exe` via `Start-Process -WindowStyle Hidden` with no stdout or
   stderr capture. When `Gaea.Swarm.exe` exits early with code `45` and writes
   no log file, `Invoke-Gaea.ps1` returns `status: error`, `code: swarm.failed`,
   `exitCode: 45`, `logPath: null`, and `logTail: ""`. Running `Gaea.Swarm.exe`
   directly reveals the actual stdout message:
   `Build Swarm only works with Professional Edition and higher. Use the Build
   command in the Build menu in Gaea.`
2. **Obsolete Public Beta handling**:
   `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1:222-250,802-808`,
   `.agents/skills/gaea-run/SKILL.md:50-51`, and
   `.agents/skills/gaea2-shared/references/wrapper-contract.md` still carry
   `Get-Gaea3BetaNotice` and `beta-export-disabled` detection for `3.0.0.2820`.
3. **Full-release CLI and node-catalog drift**:
   `Gaea.Swarm.exe --help` on `3.0.0.3000` exposes `--Operation` (`Build`,
   `Statistics`, `Preflight`, `Profile`, `Compare`), `--Filename`,
   `--BuildPath`, `--Resolution`, `--Silent`, `--Vars`, `--V`, `--Va`,
   `--Profile`, `--Region`, `--Seed`, `--TargetNode`, `--IgnoreCache`,
   `--DetailedDiagnostics`, `--SafeMode`, `--Baseline`, `--Current`,
   `--Budget`, and `--Report`. The Gaea 3 scripts, `Gaea3Common.psm1`, node
   conventions, and edit-operation references have not yet been audited against
   `3.0.0.3000` `Nodes.json`, `.terrain` schema, and runtime logs.

## Design

Recommend auditing and updating the Gaea 3 skill suite and `gaea-run` wrapper
in three passes:

1. **Inspect and verify `3.0.0.3000` schema, node catalog, and scripts**:
   - Run `Invoke-Gaea3InspectNodes.ps1`, `Invoke-Gaea3Load.ps1`,
     `Invoke-Gaea3Validate.ps1`, `Invoke-Gaea3Save.ps1` (round-trip output
     under `Temp/`), and `Invoke-Gaea3DecodeErr.ps1` against installed
     `3.0.0.3000` `Nodes.json`, sample `.terrain` files, and
     `%LOCALAPPDATA%\QuadSpinner\Gaea\3.0\Logs`.
   - Reconcile `Gaea3Common.psm1` (`$script:NodeStructuralKeys`,
     `$script:Gaea3RequiredInputTypes`, version/doc drift detection, cache
     invalidation, passthrough preservation, and `.terrain` JSON validation)
     with any `3.0.0.3000` changes.
   - Update `.agents/skills/gaea3-shared/references/node-conventions.md` and
     `.agents/skills/gaea3-modify/references/edit-operations.md` against
     `3.0.0.3000` `Nodes.json` (including `Dunes`, `Sand`, `Mask`, `Colorize`,
     `Wizard`, `Adjust`, `Gradient`, `Mountain`, and export nodes).
2. **Update `Invoke-Gaea.ps1` and `gaea-run` for `3.0.0.3000`**:
   - Capture or surface `Gaea.Swarm.exe` stdout/stderr when safe with its
     console-handle requirements so early exits without a log file retain their
     CLI message in the `broken-engine-gaea-run/v1` envelope.
   - Remove obsolete Public Beta `Get-Gaea3BetaNotice` / `beta-export-disabled`
     logic and documentation per root `AGENTS.md` (no backward compatibility),
     and classify edition-gated Swarm exit `45` as a structured `blocked`
     envelope carrying the captured message.
   - Verify `-Mode Swarm` and `-Mode Gui` flags, log discovery, screenshot
     capture, and process teardown against `3.0.0.3000`.
3. **Sync skill manifests and contracts**:
   - Keep `SKILL.md`, `agents/openai.yaml`, and `references/wrapper-contract.md`
     across `gaea-run`, `gaea2-shared`, and `gaea3-*` aligned with the scripts
     and root `AGENTS.md` progressive-disclosure rules.

## Critical files

- `.agents/skills/gaea-run/SKILL.md`
- `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1`
- `.agents/skills/gaea2-shared/references/wrapper-contract.md`
- `.agents/skills/gaea3-load/SKILL.md`
- `.agents/skills/gaea3-load/agents/openai.yaml`
- `.agents/skills/gaea3-modify/SKILL.md`
- `.agents/skills/gaea3-modify/agents/openai.yaml`
- `.agents/skills/gaea3-modify/references/edit-operations.md`
- `.agents/skills/gaea3-save/SKILL.md`
- `.agents/skills/gaea3-save/agents/openai.yaml`
- `.agents/skills/gaea3-diagnose/SKILL.md`
- `.agents/skills/gaea3-diagnose/agents/openai.yaml`
- `.agents/skills/gaea3-shared/references/node-conventions.md`
- `.agents/skills/gaea3-shared/references/wrapper-contract.md`
- `.agents/skills/gaea3-shared/scripts/Gaea3Common.psm1`
- `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3DecodeErr.ps1`
- `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3InspectNodes.ps1`
- `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3Load.ps1`
- `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3Save.ps1`
- `.agents/skills/gaea3-shared/scripts/Invoke-Gaea3Validate.ps1`

## In scope

- Auditing and updating the Gaea 3 paths in `.agents/skills/gaea-run/SKILL.md`,
  `.agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1`, and
  `.agents/skills/gaea2-shared/references/wrapper-contract.md`.
- Auditing and updating all files under `.agents/skills/gaea3-load/`,
  `.agents/skills/gaea3-modify/`, `.agents/skills/gaea3-save/`,
  `.agents/skills/gaea3-diagnose/`, and `.agents/skills/gaea3-shared/` for
  Gaea `3.0.0.3000`.
- Removing obsolete `3.0.0.2820` Public Beta `beta-export-disabled` handling
  and surfacing `Gaea.Swarm.exe` CLI diagnostics (including edition-gated exit
  `45`).

## Out of scope

- Modifying `DataPacker/`, `Engine/`, `Engine/Data/Islands/`, or authoring the
  Gaea 3 test terrain (covered by the dependent island Plan).
- Changing Gaea 2-only skills (`gaea2-load`, `gaea2-modify`, `gaea2-save`,
  `gaea2-diagnose`) or Gaea 2-only behavior in `Invoke-Gaea.ps1`.
- Changing the installed Gaea 3 license edition on the host machine.

## Acceptance criteria

- `Invoke-Gaea3InspectNodes.ps1`, `Invoke-Gaea3Load.ps1`,
  `Invoke-Gaea3Validate.ps1`, `Invoke-Gaea3Save.ps1` (writing under `Temp/`),
  and `Invoke-Gaea3DecodeErr.ps1` pass against installed Gaea `3.0.0.3000`
  without `3.0.0.2820` schema or node-catalog drift errors.
- `Invoke-Gaea.ps1 -Mode Swarm -Version 3` against a `3.0.0.3000` `.terrain`
  either succeeds (when Professional Edition is active) or returns a structured
  `blocked` envelope surfacing the actual `Gaea.Swarm.exe` CLI message rather
  than an empty `logTail`, with no `beta-export-disabled` code remaining.
- `Invoke-Gaea.ps1 -Mode Gui -Version 3` launches, captures window/log state,
  and tears down cleanly on `3.0.0.3000`.
- `/external-skill-creator` validation and `Invoke-StaticChecks.ps1` pass for
  every modified skill file.

## Notes

- **Risk tier**: Tier 2 — modifies instruction files and skill scripts under
  `.agents/skills/` that change agent and tool behavior
  (`.agents/references/risk-tiers.md`).
- **Exposure**: No C++, GLSL, determinism/CRC, serialization, `.pack`, wire,
  or runtime build exposure.
