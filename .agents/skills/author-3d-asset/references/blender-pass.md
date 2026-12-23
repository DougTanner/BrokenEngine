# Blender Pass

How one worker makes one improvement pass on an asset. The loop around the pass
belongs to [`../SKILL.md`](../SKILL.md); what the asset must satisfy belongs to
the guide the brief names.

Order of work: read the pass notes, inspect the captures or the defect the brief
carries, edit what falls short, then update the notes. When nothing falls short,
edit nothing.

## Launch

Run the installed Blender that `FindBlender` in
`DataPacker/Source/BlenderExport.cpp` selects, the version DataPacker converts
with. Return `BLOCKED` when it is not installed.

Only one headless Blender runs at a time on the whole machine, whichever session
or document starts it. Right before each launch, run this command, which returns
when every headless Blender it finds has ended:

```powershell
Get-CimInstance Win32_Process -Filter "Name = 'blender.exe'" | Where-Object CommandLine -Match '\s(--background|-b)\s' | ForEach-Object { Wait-Process -Id $_.ProcessId -ErrorAction Ignore }
```

- Run it and each launch in the foreground with the host's maximum timeout. When
  a command outlasts that, wait for the host's own notice that it ended; only
  where the host stopped the wait, run the wait again.
- Start the next Blender only after the last one ended, never two beside each
  other in one tool call, in parallel calls, or in the background.
- A DataPacker run counts as a headless Blender, because it starts one for each
  changed Blender source. The main session therefore dispatches passes, packs,
  and every other work that runs Blender one after another, across all assets.
- The live Blender window of
  [`/improve-model-shape`](../../improve-model-shape/SKILL.md) stays open, and
  the command above does not wait for it. The main session dispatches no other
  work that runs Blender while a shape pass works in it.

Write each pass script as a new file under `Temp/` and run it with the flags
`ExportBlenderScene` in that same `.cpp` file uses. Blender takes over the
shell's priority class, so this starts it below normal priority:

```powershell
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'; & '<blender.exe>' --background --factory-startup --disable-autoexec --python-exit-code 1 --python '<worktree>\Temp\<pass script>.py' -- '<asset>.blend'
```

Open the file with
`bpy.ops.wm.open_mainfile(filepath=..., load_ui=False, use_scripts=False)`. A
non-zero exit means the script failed: fix the script before trusting any file
it saved.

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

## Inspecting captures

Load each PNG the capture result names into context, on purpose: this work
judges appearance, which no pixel script can settle.

- Go through the guide's `## Checklist` item by item against the captures, the
  reference images, and the companion's style rules.
- Record each defect with the view, or the clip fraction, that shows it and the
  region of the model it sits on, so the next edit can name that region.
- Mark an item met only when these captures show it, or when the notes hold its
  Blender measurement taken after the last edit.

## Pass notes

Keep one file, at the `Temp/` path the brief gives, so the next fresh worker can
continue from it. Create it on the first pass and update it on every pass:

- what each pass changed, by object, region, or Action name;
- the values measured in Blender after the last edit, replacing older ones;
- the open defects, each with its guide item and the evidence that shows it.

Return the shared handoff. `Status` is `PASS` when every guide item is met,
otherwise `NEEDS_ACTION`; `Changed files` lists the asset files this pass edited
or `none`; `Evidence` cites the notes.
