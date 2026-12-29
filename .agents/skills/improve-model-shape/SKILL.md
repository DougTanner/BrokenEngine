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
- Each pass is judged by its caller against `references/goals.md`; the next
  pass is a fresh dispatch carrying open points.

## Inputs

Before each dispatch, main checks the setup, which lives outside the
repository:

- The Blender version `DataPacker/Scripts/Invoke-Blender.ps1` runs is open in a
  fresh, empty window main opened for this pass alone, its Blender MCP add-on
  enabled. Main opens it from a shell that first ran
  `(Get-Process -Id $PID).PriorityClass = 'BelowNormal'`, with the argument
  `--python-expr "import bpy; bpy.data.batch_remove(bpy.data.objects)"`, and
  closes it only after the pass returned `PASS` or `NEEDS_ACTION`. The window
  does not take that script's lock, so main dispatches no other work that runs
  Blender while a pass works in it.
- The Blender MCP server is in the host's own MCP configuration, its tools
  callable with no approval prompt, and every tool that reaches an outside
  service disabled.

Dispatch one fresh native `implementer` per pass.

The brief carries the task-brief fields of
[`subagent-reporting.md`](../../references/subagent-reporting.md)
`## Task brief`, plus:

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
  side, flaws, glowing surfaces, moving parts) and style. It never overrides an
  engine contract.
- From the second pass on, the previous pass's captures and open judgement
  points.

## Handoff

Return the shared form in
[`subagent-handoff.md`](../../references/subagent-handoff.md) `## Handoffs`
with no extension field.

- `PASS`: the `.blend` is saved and the notes record every goal the pass owns
  as met. `NEEDS_ACTION`: it is saved with an owned goal open, named in
  `Residuals`.
- `BLOCKED`: the setup probe or the import failed, and nothing was edited or
  saved. `Residuals` names the failure: no Blender tool, a tool error, another
  Blender version, a session holding a saved file or unsaved changes, or a
  window in use, which is any window that holds an object or whose reply timed
  out. A window in use ends the invocation: the caller dispatches no other pass
  and reports to the user that the window is in use. After any other failure it
  repairs its setup and dispatches again, or returns `BLOCKED` when repair
  requires closing a window, host configuration, or administrator rights.
- `Decisive checks` gives the live Blender version and the saved model's
  triangle count against the budget; `Evidence` cites the notes and the
  `.blend`.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The pass steps and the tool and privacy
  rules.
- [`references/goals.md`](references/goals.md) — the goal list each pass works
  and the companion cites.
