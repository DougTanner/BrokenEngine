# Repairing a Texture Region

How one pass repairs its region. `## Verdict` takes the place of the guide's
`## Done when`. Draw, project, and compare with the companion's commands, or a
script as in [`blender-pass.md`](blender-pass.md) `## Launch`.

## Steps

1. Answer `## Verdict` before any edit. On `leave`, or on `accept` by captures of
   the region's last edit, edit nothing. Otherwise repair what fails.
2. Draw the region from its cameras. Before the region's first edit, and never
   again, copy the asset to `Temp/`, with every file the companion counts as part
   of it. Mark the area to change with closed lines, where possible along edges
   the surface has. A surface too steep for the main camera gets a camera that
   faces it, with lines of its own.
3. When the colour is at fault, make new colour in the region's own view.
   - A script first draws the area: its lines and parts whole and clean, over the
     model's own real wear, taken from sound places near by and never mirrored.
     This picture is the new colour when only single lines, plates, or rings are
     at fault, there is no image tool, or the notes count two rounds for the
     region without a usable try.
   - Otherwise an image tool photographs the script picture anew, by
     `## Prompt`: one round is at least two tries, each in its own run, from
     that picture alone.
   - When only other agents can run the tool, write the batch, name the pictures,
     the copy, and the area of step 2 in the notes, cite the batch under
     `Evidence`, and return.
4. Finish each try, or the script picture when that is the new colour, and put it
   back inside the area. The script picture needs no pick: `## Verdict` judges
   it. Of the tries, pick one by `## Picking a Try`; the notes name the pick, its
   measured values, and why the others lost. When no try is left, count the round
   in the notes and go back to step 3. A script finishes a picture:
   - Move lines that shifted back to those of the script picture.
   - Take the hues and the broad brightness, soft sheen included, from the
     model's own paint before the edit, without its faults.
   - Keep its stains, streaks, scratches, and rubbed edges as differences in
     brightness, and as differences in hue no wider than in the own paint. Rust
     and heat stains stay only where the reference has them.
5. Repair the other maps the faults name, and those in which the material intent
   wants a part that changed. Where the paint misses an edge of the baked relief,
   move the paint to it; the other maps follow the paint. An edge where two
   cameras' areas meet is drawn once, for both. A blotch that fits no part takes
   the level around it, and no map hides a fault of the shape or a bake.
6. Project every map the region's passes have changed, through the same cameras
   and inside the area only, onto the maps as they are in the copy of step 2, so
   that no relief is added twice. The result replaces the asset; the copy itself
   stays unchanged. Done when a comparison of every map with the copy finds no
   change outside the area and its texture borders.
7. Draw the region again, also lit at a slant, and repair what looks wrong: an
   edge that paint and relief show in two places, or a part whose metal or
   roughness stands out from like material around the area. Then save its close
   copy, a model to pack with only the faces around the region, turned over when
   no capture view shows the region, in a folder of its own beside the asset.
   Done when the notes name both copies, the projected pictures, those from
   before and after, and the comparison's result.

## Prompt

- Ask for a digital photograph of the part, without a frame, film edge, or text:
  the side it is taken from, the lens, the light, sharp, with neutral colours.
  The claim "photorealistic" or "no drawn look" alone changes nothing.
- Say that the input picture gives the framing, the outline, the light, and the
  place of every line and part, that all of these stay, and how many like parts
  there are.
- Describe the real material and its age: uneven patina, cloudy stains, streaks,
  dull patches beside shiny ones, rubbed spots, scratches of many lengths, grime.
  Lines are gaps between real pieces: dark in some places, nearly lost in
  others, rubbed bright only here and there.
- Leave out every word that asks for calm, even, or spotless parts, perfectly
  even or unbroken lines, or evenly scattered spots. The tool answers them with a
  drawing.

## Picking a Try

Photographic beats clean: uneven wear and half-lost lines are no fault.

1. Drop a try whose lines do not meet those outside the area, or whose parts are
   cut off, missing, invented, or unevenly spaced, unless a script can mend it.
2. Drop a try that looks drawn or cleaner than the reference. Measure the small
   stains: in a plain piece without lines, the spread of the brightness between a
   slight and a wider blur, beside the same material in the reference at the same
   scale. A lower value is cleaner, unless a script can raise it.
3. Drop a try whose mean hue and saturation, once finished, lie outside the
   spread of the model's own paint in the area.
4. Of the rest take the one that looks most like a photograph close up: sharp,
   fine detail as in the reference, without grain or blur. Between equals take
   the one whose outlines fit the reference better.

## Verdict

Compare the pictures from before and after, every capture, the whole model's view
by view with those from before, and the references. Answer `accept` when all of
this holds:

- Each fault of the entry is gone, proved as in the list, apart from those that
  paint does not repair or the companion accepts.
- Each part shows, in the same place, in the maps in which the material intent
  wants it.
- The material looks as real as in the references, at least as sharp as the
  surface around it, and better than before. New colour also passes points 2 and
  3 of `## Picking a Try`.
- No border of the area shows, and in the whole model the region stands out no
  more than in the references.
- Nothing else got worse, and the comparison found no change outside.

Answer `leave` when paint cannot make the region better than it was.
