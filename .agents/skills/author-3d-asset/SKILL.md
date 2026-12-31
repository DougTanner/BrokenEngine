---
name: author-3d-asset
description: >-
  Improve one 3D game asset in headless Blender and judge it through the
  engine's own renderer: clean up a generated or imported mesh, paint or bake
  its PBR textures, rig an organic creature, or author one named creature
  animation clip. Use when the user or a project's own asset workflow asks to
  clean up, retopologize, UV-unwrap, texture, rig, skin, weight, or animate a
  model that DataPacker packs. Not for only capturing an existing model
  (/agent-harness).
allowed-tools: [Read, Write, PowerShell]
---

# Author 3D Asset

## Purpose

Improves one asset's mesh, textures, creature rig, or one animation clip in
Blender, packing it and inspecting ModelViewer captures after each edit until
the matching guide is met or the pass limit is reached.

## When to use

- A request to clean up, texture, rig, or animate one model that DataPacker
  packs.
- A project's own asset workflow that chains this skill for one such piece of
  work.

## Inputs

- Kind of work, one per invocation, which picks the guide:
  - mesh cleanup: [`mesh-cleanup.md`](references/mesh-cleanup.md);
  - PBR texture: [`pbr-texture.md`](references/pbr-texture.md);
  - creature rigging: [`creature-rigging.md`](references/creature-rigging.md);
  - creature animation, one named clip per invocation:
    [`creature-animation.md`](references/creature-animation.md).
- Source asset: the `.blend`, or the model file the first pass imports into one.
  With `Regions`, it already lies in the owning data root; no pass imports it.
- Owning data root: `Engine/Data` or `Projects/<Project>/Data`.
- Reference images.
- Companion path, optional: the project's own style and budget document or
  skill. It sets style and budgets and never overrides an engine contract.
- Check view, optional: from the companion or the request
  ([`blender-pass.md`](references/blender-pass.md) `## Which Faults Earn Work`).
- Pass route: `native`, or `bridge` on a host other than Codex. A Codex session
  always uses `native`
  ([`change-workflow.md`](../../references/change-workflow.md)
  `### Delegation roles`).
- The extra inputs the guide lists under its own `## Extra inputs`.

## Steps

1. Resolve the inputs and pick the guide. Return `BLOCKED` naming each required
   one that neither the request nor the companion settles, except `Regions`.
   Done when every required input has a value.
   - When the guide lists `Regions`, the model has its maps, and the request
     brings no list in the form of
     [`finding-regions.md`](references/finding-regions.md), one fresh `reviewer`
     makes it from that file, the request, the other inputs, and the captures of
     the unedited asset, which `### Regions` takes first.
2. Dispatch one fresh `implementer` for one Blender pass, on the pass route.
   Done when its handoff is back. A `BLOCKED` pass ends the loop: return
   `BLOCKED` with its blocker.
   - `native`: the host's own subagent.
   - `bridge`: launch it through
     [`codex-bridge.md`](../../references/codex-bridge.md)
     `## Write-capable workers`.
   - The brief carries the inputs, the guide,
     [`blender-pass.md`](references/blender-pass.md), the companion path, and
     one pass-notes path under `Temp/` that every pass on this asset shares.
   - From the second pass on, it also carries what the last pack and capture
     gave: the captures, or the defect that stopped them and the last captures
     before it. The pass inspects that first, then edits what still earns work.
   - Of older captures it carries only the fault list's first pictures, to tell
     damage.
3. Return `PASS`, with no further pack or capture, when the pass edited nothing
   and reports every guide item met on the captures it was given. Done when the
   result is returned or the loop goes on to step 4.
4. Dispatch one `builder` to pack the asset by its pack route. Done when the
   pack succeeds or its defect is recorded.
   - Asset under `Engine/Data` or `Projects/TestGame/Data`:
     [`/compile`](../compile/SKILL.md) ModelViewer Debug, whose generation build
     exports the data.
   - Asset of any other project: the sequence in `### Packing another project`.
   - An export error that names the asset is a defect for the next pass. Go to
     step 6 without a capture.
   - Any other failure is not a defect: handle it under `/compile` `## Handoff`,
     then pack again. It uses no pass, but a second one in a row returns
     `BLOCKED`.
5. Dispatch one `runner` with the ModelViewer capture recipe of
   [`/agent-harness`](../agent-harness/SKILL.md). Done when the captures, or the
   defect that stopped them, are recorded.
   - The brief gives the latest ModelViewer Debug build result, the packed scene
     path as `-ModelPath`, and the views, clip, and fractions from the guide's
     `## Captures`. A check view replaces the guide's views.
   - For a project other than TestGame it also gives that project's
     `Output/Data` as `-DataDirectory`.
   - The runner records each capture's path, `view`, `animation`, and
     `animationTime`.
   - A capture that fails because the requested clip is absent, or that succeeds
     but shows another clip, is a defect for the next pass. Discard its
     pictures.
   - Any other failed or `BLOCKED` capture is not a defect: handle it under
     `/agent-harness` `## Handoff`, then capture the same pack again. It uses no
     pass, but a second one in a row returns `BLOCKED`.
6. Go back to step 2, for at most five passes, or two for each region. Done when
   a step has returned a result.
   - After the last pass's pack and capture, dispatch one fresh `reviewer` to
     inspect those captures against the guide, editing nothing. Its brief gives
     the resolved inputs, the guide's extra inputs included, the guide,
     `blender-pass.md` `## Which Faults Earn Work` and `## Inspecting captures`,
     and the pass notes.
   - Return `PASS` when the reviewer finds every item met, otherwise
     `NEEDS_ACTION` with the open defects.
   - When a defect stopped the last pass's captures, return `NEEDS_ACTION` with
     that defect and dispatch no reviewer.

### Regions

With `Regions`, first pack and capture the unedited asset as steps 4 and 5 say.
An export defect or `BLOCKED` here ends the run before any region, the defect
with `NEEDS_ACTION`. A list without a region then returns `PASS`. Otherwise run
steps 2 to 6 for each region in the list's order, with these differences:

- Each pass and the reviewer also get the region's entry,
  [`repairing-regions.md`](references/repairing-regions.md), and the captures
  from before its first edit: the whole model's last ones of the region accepted
  before it, or else those of the unedited asset.
- When a pass returns a batch of pictures for other agents to draw, run it and
  repeat step 2 with the pictures, for a pass that starts at step 4 of
  `repairing-regions.md`. This uses no pass.
- `accept`, `leave`, or the end of the second pass ends the region, not the loop.
  Without `accept`, `BLOCKED` included, put back every file copied before the
  region's first edit and delete each asset file the region added.
- When the loop ends, unless a pack's `BLOCKED` ended it, pack once more. Return
  `BLOCKED` when the loop or this pack ended so, `PASS` when every region was
  accepted and this pack succeeded, otherwise `NEEDS_ACTION`, with this pack's
  defect if it has one.

### Packing another project

The `builder` runs these in order from the worktree root:

1. `git sparse-checkout disable`, which restores the data trees a session
   worktree skips. Done on exit 0.
2. `/compile` DataPacker Release when the session changed its sources, and
   ModelViewer Debug when the session has no result for that build yet. Done
   when both are current. Keep the ModelViewer result for every later capture.
3. DataPacker with its three paths
   ([`DataPacker/Source/AGENTS.md`](../../../DataPacker/Source/AGENTS.md)
   `## Architecture`), in the foreground with the host's maximum timeout. Done
   when it exits. A non-zero exit returns the errors it logged.

```powershell
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'; $env:BT_DATAPACKER_NONINTERACTIVE = '1'; & '<worktree>\DataPacker\Platforms\VisualStudio2026\Output\DataPacker.exe' '<worktree>\Engine\Data' '<worktree>\Projects\<Project>\Data' '<worktree>\Projects\<Project>\Platforms\VisualStudio2026\Output\Data'
```

## Handoff

Return the shared form in
[`subagent-handoff.md`](../../references/subagent-handoff.md) `## Handoffs` with
no extension field. `Status` is the loop's outcome, `Decisive checks` gives the
number of passes used, and `Evidence` lists the last capture paths, the pass
notes, and the region list. `Residuals` names each open defect, each region
left, and each fault the work cannot repair, with its place.

## Rules

- No step asks a person, shows one the work, or waits for one. What the inputs
  leave open follows the guide, and `Residuals` names it.
- Every headless Blender starts as
  [`blender-pass.md`](references/blender-pass.md) `## Launch` says. The brief of
  every dispatch that runs one, `builder` and `reviewer` included, cites it.
- DataPacker is the only checker of the converted file
  ([`ExportJobs/AGENTS.md`](../../../DataPacker/Source/ExportJobs/AGENTS.md)
  `## Scene and Model` states what it rejects). Rules it does not check are
  measured in Blender during the pass.

## References

- [`references/blender-pass.md`](references/blender-pass.md) — how a pass worker
  launches Blender, edits, inspects captures, and keeps the pass notes, and
  which faults earn work.
- [`references/mesh-cleanup.md`](references/mesh-cleanup.md) — the mesh guide,
  including orientation, pivots, and moving rigid parts.
- [`references/pbr-texture.md`](references/pbr-texture.md) — the texture guide.
- [`references/finding-regions.md`](references/finding-regions.md) — how one
  worker finds the texture guide's `Regions`.
- [`references/repairing-regions.md`](references/repairing-regions.md) — how a
  region is repaired and judged.
- [`references/creature-rigging.md`](references/creature-rigging.md) — the rig
  guide, for organic creatures only.
- [`references/creature-animation.md`](references/creature-animation.md) — the
  animation clip guide.
