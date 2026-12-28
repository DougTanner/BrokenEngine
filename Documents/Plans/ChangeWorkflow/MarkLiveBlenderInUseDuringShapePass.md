<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T19:30:28.956Z","dependsOn":[],"tier":2} -->
# Mark a live Blender window as in use during a shape pass

## Context

Every session on one computer reaches the same live Blender. The Blender MCP
add-on skips its automatic start when another process already listens on its
port. A second session that opens its own window can therefore send its calls to
the first session's window without noticing.

The only guard is the probe in
`.agents/skills/improve-model-shape/references/worker.md` `## Steps` step 1. It
takes the session as free when `bpy.data.filepath` is empty and
`bpy.data.is_dirty` is `False`. Neither value shows a pass at work:

- Step 9 saves with `copy=True`, and step 3 forbids replacing the session, so
  the file path stays empty for the whole pass.
- In a headless test with Blender 5.2.3, `is_dirty` stayed `False` after a
  scripted import. It became `True` after
  `bpy.ops.ed.undo_push(message="shape pass")`.

A second pass that takes such a window for a free one goes on to step 3, which
removes every object from the scene, and so destroys the first pass's work.

**Not tested in a live window.** The test was headless, and no two passes have
been seen to collide. That the flag also stays `False` in a live window after an
import through `execute_blender_code` is still to be confirmed.

This came out of a Plan review finding on another model change. The fault is in
the skill as it stands at commit `6e6d3e060`, outside that change.

## Design

1. Confirm the cause first, in a fresh live window opened as
   `.agents/skills/improve-model-shape/SKILL.md` `## Inputs` describes. With
   `execute_blender_code`, one call per item, run the step 1 probe, do step 3's
   removal and import with any small `.glb`, and read `bpy.data.is_dirty` in a
   later call. Then run `undo_push` and read the flag again in a later call.
2. When the flag stays `False` after the import and turns `True` after
   `undo_push`, make the fix. Recommended: step 3 has the pass run
   `bpy.ops.ed.undo_push(message="shape pass")` in the same call as the import,
   and is done only when a later call reads `is_dirty` as `True`. The probe and
   the `BLOCKED` cases then work as written, with no new input or script.
3. When the import alone already sets the flag in a live window, the fault does
   not exist: change nothing and report that result to the user, who decides
   whether to reject this Plan.
4. When `undo_push` does not set the flag in a live window, stop and bring the
   result back for re-planning.

## Critical files

- `.agents/skills/improve-model-shape/references/worker.md`

## In scope

- The root-cause check in `## Design` step 1.
- `references/worker.md` `## Steps` step 3: the import instruction and its
  "Done when" condition. Step 1 only if its wording must change to stay correct.

## Out of scope

- The Blender MCP add-on, its port, and its server settings.
- A lock, a process ID check, or any other new mechanism between sessions. The
  short time between the probe and the import stays open.
- Launching the window, and the setup in `SKILL.md` `## Inputs`.
- The goal list and the other pass steps.

## Risk triggers and invariants

Tier 2: an edit to a skill instruction that changes what an agent does. The
source is still imported without replacing the session, so the server keeps its
connection, and step 9 still saves a copy.

## Acceptance criteria

All in a live window, not headless:

1. The flag's value after the import and after `undo_push` is recorded, each
   read in a later `execute_blender_code` call.
2. After the edited step 3, the step 1 probe reads `is_dirty` as `True`, so a
   second pass returns `BLOCKED`.
3. The probe still reads `True` after a step 9 save with `copy=True`.
4. A fresh window still passes the probe.

## Notes

The supplied evidence holds no live run to repeat; `## Design` step 1 is the
setup to use.
