# Shape Goals

The goal list for any ship or creature. A place where the check view shows the
model short of a goal goes on the fault list
([`blender-pass.md`](../../author-3d-asset/references/blender-pass.md)
`## Which Faults Earn Work`), and the goal says how to repair it. The first pass
also works "Fewer triangles overall", "Few triangles in flat areas", and
"Underside vastly simplified", which no picture can list, by simplifying in
place; it rebuilds a visible part only for a fault that earns work.

The project's companion document cites this list and records each model's facts
and results. "The dense shape" is the generator's dense model, mirrored where
the model is mirrored. "Script" is the project's shape script, which reduces,
unwraps, and bakes; "bake mode" is its mode that bakes a pass's `.blend`.

| Goal | From | What the finished model shows | Done by |
| --- | --- | --- | --- |
| Fewer triangles overall | user | fewer than the script's output, at or below the brief's triangle budget | script rerun, then agent pass |
| Few triangles in flat areas | user | flat and gently curved surfaces are made of few, large triangles | agent pass |
| More triangles where the shape is complex | user | round parts, rings, and holes that the reduction made angular are round again, rebuilt after the dense shape; these parts may have more triangles than now | agent pass |
| Better for texturing | user | goals 6, 7, and 8 below | script |
| Imperfections cleaned up | user | no flaw the generator added: scratch, dent, crack, crumpled patch, nick, speck, or lumpy surface; no loose, doubled, or hidden faces; no pit, groove, or spike where the reduction stretched large triangles to the floor of a small hole or narrow groove: the surface is lifted to the one around the hole, and the hole stays for the normal map or the paint. Surface features the design intends stay. The fault list names each model's flaws | agent pass |
| Underside vastly simplified | user | the side the top-down camera never sees is closed and plain, without small parts; the outline from above does not change | agent pass |
| Triangle edges follow the texture's edges | user | triangle edges run along the edges the texture shows, such as panel lines, plate borders, and frames, where that makes the model better overall; goal 1, the triangle budget, and goal 5 come first | agent pass |
| 1. The outline from above comes first | suggestion | the outline follows the dense shape closely and has no visible corners, before triangles go anywhere else | agent pass |
| 2. Hard edges slightly rounded | suggestion | edges catch a thin line of light: real triangles on the outline, the normal map elsewhere | agent pass (outline), bake mode (map) |
| 3. Key details bolder, tiny ones gone | suggestion | the details that make the model recognizable can be seen in flight; a detail that stays under a pixel even in the check view leaves the triangles, and the normal map may keep it | agent pass |
| 4. Nothing nobody can see | suggestion | an opening whose inside cannot be seen ends in a simple closing surface | agent pass |
| 5. No long, thin triangles | suggestion | a smaller share of them than in the model's shape before this work | agent pass |
| 6. Fewer, larger texture pieces | suggestion | far fewer than in the model's shape before this work, with borders on hard edges or out of sight | script (unwrap along split edges) |
| 7. Texture space where it is seen | suggestion | most of the map for the top, very little for the underside | script (downward pieces scaled down) |
| 8. Both halves share one texture | suggestion | yes for a model mirrored by a linked copy; for one made without mirroring, written down as "does not apply" with that pick | script (linked mirrored copy) |
| 9. Moving parts separate, glowing surfaces on their own texture piece | suggestion | each moving part, when a model has one, is its own closed piece; each glowing surface stays part of the mesh and meets its neighbours at a split edge or a marked seam, so it gets its own texture piece, because glow comes from a map (`Engine/Data/Shaders/Model/Model.frag`, `main`) | agent pass, script unwrap |
