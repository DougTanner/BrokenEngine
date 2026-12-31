---
name: improve-model-shape
description: >-
  Improve the reduced light shape of one ship or creature model in a live
  Blender through the Blender MCP server, one agent pass per dispatch, against a
  generic goal list: outline from above, triangles where the shape needs them,
  round parts rebuilt, flaws and the unseen underside cleaned up. Use when a
  project's model workflow asks for an agent shape pass on a model its shape
  script reduced, or on the last pass's `.blend`. Not for headless cleanup,
  texturing, rigging, or animation (/author-3d-asset).
allowed-tools: [Read, Write, PowerShell]
---

# Improve Model Shape

## Purpose

One `implementer` makes one improvement pass on a reduced model in a live
Blender through the Blender MCP server, against the goal list, and saves the
result as a `.blend` for the project's bake step.

## When to use

- A project's model workflow asks for an agent shape pass on a model its shape
  script reduced, or on the last pass's `.blend`.
- The caller makes the fault list
  ([`blender-pass.md`](../author-3d-asset/references/blender-pass.md)
  `## Which Faults Earn Work`) by `references/goals.md` before the first pass
  and judges it after each one. Each pass is a fresh dispatch, made only when a
  fault earns work.

## Inputs

Before each dispatch, main checks the setup, which lives outside the
repository:

- A fresh, empty Blender window, its Blender MCP add-on enabled, is open for
  this pass alone. Main opens it with the host's background-execution parameter,
  such as `run_in_background`:

  ```powershell
  pwsh -NoProfile -NonInteractive -File DataPacker/Scripts/Invoke-Blender.ps1 --window
  ```

  - Dispatch only after its output says `Blender window ready`; before that it
    may wait for another Blender on the computer. When the command ends first,
    the setup failed as its output says.
  - Run the command below with the launch identity its output starts with, as
    soon as the pass has ended in any way or the window is no longer wanted,
    open or still waiting. Until then every other agent Blender and DataPacker
    conversion on the computer waits, so dispatch no other work that runs
    Blender. The command does nothing when that launch has already ended.

    ```powershell
    pwsh -NoProfile -NonInteractive -File DataPacker/Scripts/Invoke-Blender.ps1 --end-window '<launch identity>'
    ```
- The Blender MCP server is in the host's own MCP configuration, its tools
  callable with no approval prompt, and every tool that reaches an outside
  service disabled.

Dispatch one fresh native `implementer` per pass.

The brief carries the task-brief fields of
[`subagent-reporting.md`](../../references/subagent-reporting.md)
`## Task brief`, plus:

- Launch identity: the one the window's command printed.
- Source file: the shape script's output model, or the last pass's `.blend`.
- Mirroring: whether the model is mirrored by a linked copy, a second object
  sharing the half's mesh with its scale negated across the centre plane.
- Triangle budget, counting the whole model, both halves.
- Flat-face attribute: the name of the boolean face attribute the bake step
  reads.
- Output: the `.blend` path and the pass-notes path, both under `Temp/`; every
  pass on the model shares the notes.
- The dense shape, the reference pictures, and the textured model when the model
  already has one.
- Companion path: the project's document giving the model's facts (mirrored
  side, glowing surfaces, moving parts) and style. It never overrides an engine
  contract.
- Fault list: its file, each measured limit missed, what stopped the last bake,
  export, pack, or capture, and of the first and last pictures those there are.

## Handoff

Return the shared form in
[`subagent-handoff.md`](../../references/subagent-handoff.md) `## Handoffs`
with no extension field.

- `PASS`: the `.blend` is saved and the notes record every fault and goal the
  pass works as done. `NEEDS_ACTION`: it is saved with one of them open, named
  in `Residuals`.
- `BLOCKED`: the setup probe or the import failed, and nothing was edited or
  saved. `Residuals` names the failure: no Blender tool, a tool error, another
  Blender version, a session holding a saved file or unsaved changes, or a
  window in use, which is any window that another launch opened, that holds an
  object, or whose reply timed out. A window in use ends the invocation: the
  caller dispatches no other pass and reports to the user that the window is in
  use. After any other failure it repairs its setup and dispatches again, or
  returns `BLOCKED` when repair requires closing a window, host configuration,
  or administrator rights.
- `Decisive checks` gives the live Blender version and the saved model's
  triangle count against the budget; `Evidence` cites the notes and the
  `.blend`.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The pass steps and the tool and privacy
  rules.
- [`references/goals.md`](references/goals.md) — the goals for listing and
  repairing faults.
