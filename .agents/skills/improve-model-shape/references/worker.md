# Improve Model Shape — worker

The steps and rules of one shape pass. Triggers, inputs, and the handoff live
in [`../SKILL.md`](../SKILL.md); the goals live in [`goals.md`](goals.md).

## Steps

1. Probe the server and the session: run
   `import os; print(os.getenv('BLENDER_LAUNCH'), bpy.app.version_string, repr(bpy.data.filepath), bpy.data.is_dirty, len(bpy.data.objects))`
   with `execute_blender_code`. When the call fails because the connection was
   lost or closed, the server may have held a closed window's connection: run
   the same probe once more and judge that reply. Done when the first value is
   the brief's launch identity, the version's major.minor equals the one
   `DataPacker/Scripts/Invoke-Blender.ps1` runs, the file path is empty,
   `is_dirty` is `False`, and the object count is 0; otherwise return `BLOCKED`
   as [`../SKILL.md`](../SKILL.md) `## Handoff` states.
2. Read the pass notes when they exist, the companion's facts and style, the
   reference pictures, the textured model, and from the second pass on previous
   captures and open points. Without a textured model, take the texture's lines
   from the reference pictures. Done when each has been read.
3. Bring the source into the live session without replacing it, so the server
   keeps its connection. Done when the measures below are in the notes.
   - In one `execute_blender_code` call, run
     `import os; assert os.getenv('BLENDER_LAUNCH') == '<launch identity>' and not bpy.data.objects`,
     then import a `.glb` with `bpy.ops.import_scene.gltf`, or append a
     `.blend`'s objects through `bpy.data.libraries.load`. When the assertion
     fails, the window is in use: leave it as it is and return `BLOCKED` as step
     1 does.
   - Measure objects, scales, which objects share a mesh, triangles, open
     edges, and the faces and seams already marked.
4. List the model's own parts by kind — round parts and rings, openings,
   glowing surfaces, moving parts, and flaws — from the model, the dense shape,
   the pictures, and the companion, each with where it sits. Done when the list
   is in the notes.
5. Work each goal whose `Done by` names the agent pass, in table order, on what
   open points and previous captures show still falls short. Done when the
   notes record each such goal as met, with the view or measure that shows it,
   or as open, with why.
   - Fix one understood fault at a time and measure again after each edit.
   - When the model is mirrored, edit only the half's mesh, the object without
     a negative scale. Leave the linked copy's transform alone, and keep every
     point on the centre plane exactly on it.
   - Meet [`mesh-cleanup.md`](../../author-3d-asset/references/mesh-cleanup.md)
     `### Topology`, `### Normals`, and `### Symmetry`.
6. Mark the faces and edges the bake step reads. Done when both are measured in
   the notes.
   - Set the flat-face attribute on every face where the shape now leaves the
     dense surface on purpose, such as a removed flaw, a closed opening, or a
     plainer underside, because a bake from the dense surface would bring it
     back there. Leave lifted holes unmarked, so the normal map keeps them. Keep
     earlier marks.
   - Mark a seam across each smooth region between two hard rims, such as a
     ring, that the pictures show stretched.
7. Check the shape with `look` or `viewport_capture` from above, from the
   sides, and from below, against the reference pictures and the dense shape.
   Beside the dense shape, draw the whole model in plain grey without its normal
   map, and compare every dark point, wedge, and sliver. Done when each of those
   is repaired, is on the dense shape too, or is recorded under a goal step 5
   leaves open, every result step 5 records cites the view or measure that shows
   it, and a measure shows the centre-plane points and the linked copy as step 5
   leaves them.
8. Remove every helper object and every image, keeping only the half and its
   linked copy, or the one whole object. Done when a measure shows nothing
   else.
9. Save with `bpy.ops.wm.save_as_mainfile(filepath=..., copy=True)` at the
   output path, leaving Blender's preferences unchanged. Done when the file
   exists.
10. Update the notes with what this pass changed and where, the values measured
    after the last edit replacing older ones, and each goal's result, then
    return the handoff [`../SKILL.md`](../SKILL.md) `## Handoff` states. Done
    when the handoff is returned.

## Rules

- Call only the server tools that work inside the local Blender:
  `execute_blender_code`, `get_scene_info`, `look`, `viewport_capture`,
  `viewport_latest`, `viewport_pick`, and `get_addon_status`. Call no other
  tool the server offers, and start neither DataPacker nor its Blender launcher,
  which would wait for this window without end.
- Keep the model, its pictures, and its files on the machine: beyond the pass's
  own conversation, send none of them to a service off it, by a tool, the
  shell, or code run in Blender.
- Decline the add-on's usage telemetry whenever the server asks.
- Keep the model's source directions, origin, and size.
- Leave texture placement to the bake step: mark seams, never unwrap or move
  UVs by hand.
