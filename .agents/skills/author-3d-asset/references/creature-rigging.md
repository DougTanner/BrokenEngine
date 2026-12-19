# Creature Rigging

For organic creatures only. A rigid vehicle or machine gets no armature: use
[`mesh-cleanup.md`](mesh-cleanup.md) `### Moving rigid parts`.

## Extra inputs

- Skeleton intent: the limbs and joints that must bend, and how far.
- Test clip name: a clip the rig already has, or the name for the one the pass
  makes.

## Captures

The test clip by name, at the fractions 0, 0.25, 0.5, 0.75, and 1, from the
`top-down`, `three-quarter`, and `side` views.

## Checklist

### Build

- Mirrored halves are real geometry, with scale applied and normals outward,
  before any skinning.
- The file holds one scene, and that scene holds one armature with every bone
  the mesh uses.
- `ARMATURE` is the only modifier on each skinned mesh. The mesh is parented to
  the armature object, never to a bone, which makes the exporter drop the skin.
- Scale is +1 on the armature, the skinned meshes, and all their parents. Apply
  scale before skinning. This authoring rule is stricter than the engine, which
  assumes only near-rigid joints
  ([Model shaders](../../../../Engine/Data/Shaders/Model/AGENTS.md#architecture-notes)).
- No helper mesh, such as a custom bone shape, is left in the scene.
- No mesh has shape keys. They export as morph targets, which DataPacker
  rejects.

### Weights

- Start from automatic weights. Where they fail, which is usual for a detached
  shell such as an eye, claw, or armor plate, bind the whole shell to its
  nearest bone so it stays rigid.
- Every vertex has weight on at least one bone.
- No vertex has more influences than `ModelVertex::f4Weight0` has components.
  Limit and normalize them in Blender, so the pose you see there is the pose
  that packs.
- Joints bend without tearing, collapsing, or dragging unrelated parts along.

### Test clip

Packing a rig needs a clip. Use one that:

- is not static: some key differs from the rest transform;
- has a positive duration, so it has keys on more than one frame;
- shows visibly different poses at the captured fractions.

When the rig has no such clip, make a minimal one that bends the main joints,
following [`creature-animation.md`](creature-animation.md) `### Clip setup`.
Static clips are dropped before export, so a rig left with none fails to pack.

## Measure in Blender

The exporter or DataPacker accepts each of these faults in silence, so measure
them after the last edit and record the values in the pass notes:

| Fault | What happens without an error |
| --- | --- |
| A vertex with no weight | the exporter binds it to an added `neutral_bone` joint |
| Too many influences, or weights that do not sum to 1 | the exporter keeps the strongest and rescales them |
| A second armature that no mesh uses | it packs as unused nodes |
| Bones outside the file's active scene | the mesh packs without normalized size and position |
| A mesh meant to be skinned that has no weights or no `ARMATURE` modifier | it draws unskinned |
| A static clip beside a moving one | it disappears |
| Scale other than +1 on the armature, a skinned mesh, a bone, or a parent | shading or shape goes wrong in motion |

The packer's weight-sum and second-weight-set errors
([`ExportJobs/AGENTS.md`](../../../../DataPacker/Source/ExportJobs/AGENTS.md)
`## Scene and Model`) can only come from a standalone `.glb`, so passing them
says nothing about the weights in a `.blend`.

## Done when

Every item under `### Build` and `### Weights` and every row of the table is
measured clean in Blender, and the captures show the test clip moving through
different poses with the mesh following its bones.
