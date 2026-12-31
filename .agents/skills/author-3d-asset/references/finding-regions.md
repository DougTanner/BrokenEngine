# Finding Texture Regions

How one worker finds which parts of a model's textures need work. It edits no
asset, writes only under `Temp/`, and asks nobody: what is open follows the
guide, and the list names it. The dispatch belongs to
[`../SKILL.md`](../SKILL.md).

## Steps

1. Read the references, the companion, and the request. Name every part of the
   surface by what it is, until the parts cover the whole model: openings,
   glass, rows of like parts, broad panels or skin, round parts, limbs, edges,
   the underside. When the request names parts, take only those.
2. Look at every part in the captures of the unedited asset, beside the
   references and [`pbr-texture.md`](pbr-texture.md) `## Checklist`, for the
   signs below. A part that shows no fault there is "no fault" and gets no close
   picture.
3. To find which map is at fault, draw each other part from a camera that faces
   it, close enough to see its map pixels: each map alone without light, then
   the part lit, then lit in plain grey with only the normal map. Use the
   companion's command, or a script as in [`blender-pass.md`](blender-pass.md)
   `## Launch`.
4. Prove each fault: name the capture that shows it, the map, the close picture,
   and the place in it. A fault of level, size, spacing, position, or sharpness
   also needs its measured value beside that of a sound spot. One without a
   number, such as a missing, torn, or broken part, needs its picture beside the
   same piece of the reference or a sound like part. Drop what the companion
   accepts or leaves to other work. Mark a fault of the shape, a bake, or a
   reference, which paint does not repair.
5. Group the faults that one repair would touch into regions. Rank them as the
   request says, or by how plainly each shows in the captures.
6. Write the list, which is the fault list of
   [`blender-pass.md`](blender-pass.md) `## Which Faults Earn Work`, to one
   `Temp/` file and cite it under `Evidence`: every part with its region or "no
   fault", then for each region its place, the edges where it ends, its cameras,
   its faults with their proof, and what it should show instead. Done when
   every part is "no fault", or another worker could start on the first region
   from the list alone.

## Signs

- The maps disagree: a line, rib, or plate that should be raised stays flat in
  the grey picture, or its metal, roughness, or glow is missing or lies beside
  it.
- Like parts differ in spacing, width, or brightness.
- A line breaks off, runs double, has jagged edges, or leads nowhere.
- A patch is blotchy, smeared, stretched, hard-edged, unpainted, or softer than
  what is around it, and no part explains it.
- A mark shows twice, or blots mirror each other along a centre line, because
  both halves share one texture.
- Something the references show is missing or has become something else.
