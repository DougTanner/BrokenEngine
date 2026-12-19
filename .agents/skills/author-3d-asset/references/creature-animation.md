# Creature Animation

For one named clip of an organic creature that already meets
[`creature-rigging.md`](creature-rigging.md). Leave the other clips unchanged.

## Extra inputs

- Clip name.
- Motion intent: what the creature does, its pace, and its length.
- Looping or one-shot.

## Captures

The clip by name, at the fractions 0, 0.25, 0.5, 0.75, and 1, from the
`three-quarter`, `side`, and `top-down` views.

## Checklist

### Clip setup

- The clip is one Action with a slot for the armature and a fake user, so the
  file keeps it while another Action is assigned. Reach its curves through
  `bpy_extras.anim_utils.action_ensure_channelbag_for_slot`.
- The clip keys at least one bone, the scene holds one armature, and that
  armature has an Action and its slot assigned, this clip or another. A fake
  user only keeps the clip in the file: the export skips every unassigned Action
  when the armature has no animation data of its own.
- The first key is at frame 0. The export does not slide clips to zero, so a
  clip keyed from frame 1 holds its first pose at every loop start.
- The scene frame range starts at 0 and covers the last key of the longest clip.
  Blender's default range starts at 1, and the export cuts off keys outside the
  range.
- The last key comes after frame 0. A clip with keys on frame 0 only lasts zero
  seconds.
- The Action name is the packed clip name. It fits
  `AnimationClip::kiMaxNameLength` with its terminator and is not a number,
  because ModelViewer reads a missing numeric name as a clip index and shows
  another clip.
- The clip count is within `AnimationHeader::kiMaxAnimations`. Delete abandoned
  Actions: they export under the same conditions as the clip.

### Motion

- The clip moves. A static clip is dropped before export without an error, and
  the capture then reports it absent. `is_static_action` in
  `DataPacker/Scripts/ExportBlenderScene.py` is the exact test.
- The export samples every frame, so any Blender interpolation works, cubic
  spline keys never reach the packer from a `.blend`, and a motion faster than
  one frame is lost. Check the shape of the motion at whole frames.
- Bone scale stays +1: key only location and rotation.
- A looping clip closes: the last frame holds the same pose as frame 0, and the
  motion runs through it at the same speed.
- Weight, timing, and contacts read as the intended motion. Feet that should
  stay planted do not slide.

## Done when

Every item under `### Clip setup`, bone scale, and loop closure are measured in
Blender, and the captures show the named clip with the intended pose at each
fraction.
