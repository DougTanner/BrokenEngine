---
name: gaea-run
description: >-
  Run Gaea 2 or Gaea 3 headless Swarm builds, launch Gaea GUI for window
  screenshot and log inspection, or compare two Temp/ output directories. Use
  when verifying .terrain exports, inspecting Gaea 2/3 runtime logs or UI
  state, or comparing run outputs under Temp/.
argument-hint: <Swarm|Gui|Compare> [-Version 2|3] [<args>]
allowed-tools: [Read, PowerShell]
---

# gaea-run

## Purpose

Execute Gaea 2 or Gaea 3 headless (`Swarm`), inspect a live GUI window (`Gui`),
or compare two `Temp/` run directories (`Compare`) through one runner that keeps
all outputs inside `Temp/`.

## Inputs

Mode (`Swarm`, `Gui`, or `Compare`), `-Version` (`2` or `3`, required for
`Swarm` and `Gui`), and mode arguments (`-TerrainPath`, `-BuildPath` /
`-OutputDir`, `-LeftPath` / `-RightPath`, plus optional flags owned by
[`Invoke-Gaea.ps1`](../gaea2-shared/scripts/Invoke-Gaea.ps1)).

## Steps

1. Run the unified runner from the worktree root in the requested mode. Quote
   single-layer `-File` arguments per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#no-inline-reconstruction).
   Done when the call returns a `broken-engine-gaea-run/v1` JSON envelope.

   ```powershell
   # Headless Swarm export (outputs under Temp/)
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1 -Mode Swarm -Version 2 -TerrainPath '<path.terrain>' -BuildPath 'Temp/<dir>' -Silent

   # GUI launch, window screenshot, log capture, and PID teardown
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1 -Mode Gui -Version 3 -TerrainPath '<path.terrain>' -OutputDir 'Temp/<dir>'

   # Compare two Temp/ run directories
   pwsh -NoProfile -NonInteractive -File .agents/skills/gaea2-shared/scripts/Invoke-Gaea.ps1 -Mode Compare -LeftPath 'Temp/<left>' -RightPath 'Temp/<right>'
   ```

2. Handle the envelope `status`, `code`, and mode payload per
   [wrapper-contract.md](../gaea2-shared/references/wrapper-contract.md#run-wrapper-contract):
   - `ok` — report produced files, screenshot path and `mainWindowTitle`, or
     comparison `summary`, plus `decodedErrors` (or `logTail` and
     `logDecodeError` if Python decoding degraded).
   - `beta-export-disabled` (`blocked`, exit `2`) — report `betaNotice` and
     `logTail` as a Gaea 3 Public Beta limitation; do not retry Swarm export.
   - Other `blocked` or `error` codes — report `code`, `message`, and any
     `logTail`/`decodedErrors` and stop.
   Done when the outcome is reported.

## Rules

- Keep all `-BuildPath`, `-OutputDir`, `-LeftPath`, and `-RightPath` values
  under `Temp/`; never edit source `.terrain` files or tracked assets.
- Use [`Invoke-Gaea.ps1`](../gaea2-shared/scripts/Invoke-Gaea.ps1) directly;
  never reconstruct Gaea CLI flags, log-root paths, or process teardown inline.
