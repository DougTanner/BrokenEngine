# Blender Pass

How one worker makes one improvement pass on an asset. The loop around the pass
belongs to [`../SKILL.md`](../SKILL.md); what the asset must satisfy belongs to
the guide the brief names.

Order of work: read the pass notes, inspect the captures or the defect the brief
carries, edit what falls short, then update the notes. Once there are captures,
only what earns work (`## Which Faults Earn Work`) falls short. When nothing
does, edit nothing.

## Launch

Start every headless Blender through the launcher
`DataPacker/Scripts/Invoke-Blender.ps1`, which DataPacker converts with too. It
finds Blender, sets the fixed flags, waits until no other launcher's Blender
runs on the computer, and runs below normal priority. Write each pass script as
a new file under `Temp/` and run:

```powershell
pwsh -NoProfile -NonInteractive -File DataPacker/Scripts/Invoke-Blender.ps1 --python 'Temp/<pass script>.py' -- '<asset>.blend'
```

- Keep the `pwsh -File` form, because `&` removes the bare `--`.
- Run it in the foreground with the host's maximum timeout. When it outlasts
  that, wait for the host's own notice that it ended. Where the host stopped it,
  its launcher may still wait for its turn and then save: wait until no other
  `pwsh` or `blender` process has the pass script's name in its command line,
  then measure what the asset file now holds before running the script again.
- A script given to Blender starts neither DataPacker nor the launcher, which
  would wait for itself.
- The main session dispatches passes, packs, and every other work that runs
  Blender one after another, across all assets: a DataPacker run whose launcher
  waits keeps its Blender source closed to writing, so a pass could not save it.

Return `BLOCKED` with the launcher's own error when it finds no Blender or
cannot open its lock file. Any other non-zero exit means the script failed: fix
it before trusting any file it saved. Open the file with
`bpy.ops.wm.open_mainfile(filepath=..., load_ui=False, use_scripts=False)`.

When the source is not a `.blend`, import it into an empty scene and save a new
`.blend` in the owning data root. DataPacker writes `<Name>.blend.glb` beside
it, so never write that file by hand. The packed scene path to capture is that
`.glb` path relative to the data root, with backslashes. Name the new packed
path in the handoff, because a source already in the data root keeps packing
under its old name until the caller removes it.

## Editing

1. Measure with a script that saves nothing: objects and their modifiers,
   parents, and scales; triangle counts; UV maps; materials and images; and,
   where the guide concerns them, weights, bones, and Actions.
2. Pick the named objects, face regions, vertex groups, or Actions the open
   defects concern, and change only those. Fix one understood fault at a time;
   never run one cleanup script blind over the whole model.
3. Repeat the same measurements on the edited data. Save only when they show the
   intended change and nothing else.
4. Before saving, call `pack()` on every image this pass painted or baked, whose
   unsaved pixels are otherwise lost. Then run `bpy.ops.file.pack_all()`.
5. Set `bpy.context.preferences.filepaths.save_version = 0`, so no `.blend1`
   backup lands in the data root, and save with
   `bpy.ops.wm.save_as_mainfile(filepath=...)`.

## Which Faults Earn Work

A fault earns a repair or another pass only when it

- is open on the fault list;
- stops a bake, an export, a pack, or a capture, as a missing or wrong clip
  does; or
- misses a measured limit, such as open edges, bone weights, or the flatness of
  a mounting place.

The last two count whenever they are found. Write every other fault into the
notes in one line and leave it as it is: it keeps no guide item and no goal
open. When nothing earns work, no pass runs.

**The check view** is the closest view players get of the asset, looked at
without enlarging it. The companion or the request defines it; without one, the
captures the guide lists take its place.

**The fault list** belongs to one kind of work on the asset. It names every
fault that this work's first pictures in the check view show, with its place and
its picture, and where those pictures lie. Whoever judges them writes it, as
`Regions`, review findings, or pass notes, and then it is closed:

- An entry stays open until later pictures in the check view show it gone.
- Only damage is added: a fault that shows in the check view now and is missing
  from the first pictures. One that they show too is a note.
- Passes made before the first pictures count.
- A run that repeats the same work after a later check continues this list and
  its pass counts.

## Inspecting captures

Load each PNG the capture result names into context, cut out around the asset at
its own pixel size: this work judges appearance, which no pixel script can
settle.

- Go through the guide's `## Checklist` item by item against the captures, the
  reference images, and the companion's style rules.
- Record each defect with the view, or the clip fraction, that shows it and the
  region of the model it sits on, so the next edit can name that region.
- Mark an item met only when these captures show no fault in it that earns work
  and the notes show each measured limit in it kept, measured after the last
  edit.

## Pass notes

Keep one file, at the `Temp/` path the brief gives, so the next fresh worker can
continue from it. Create it on the first pass and update it on every pass:

- what each pass changed, by object, region, or Action name;
- the values measured in Blender after the last edit, replacing older ones;
- the fault list, unless it is `Regions`, each stop, and each missed limit:
  every one with its guide item, the evidence that shows it, and whether it is
  gone.

Return the shared handoff. `Status` is `PASS` when every guide item is met,
otherwise `NEEDS_ACTION`; `Changed files` lists the asset files this pass edited
or `none`; `Evidence` cites the notes.
