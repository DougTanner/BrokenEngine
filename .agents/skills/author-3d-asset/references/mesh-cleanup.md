# Mesh Cleanup

## Extra inputs

- Polygon budget, in triangles.
- Symmetry: none, or the mirror axis and the parts that stay asymmetric.

## Captures

Every orbit preset the ModelViewer capture recipe lists under `-Views`, in the
rest pose, with no clip.

## Checklist

### Topology

- The triangle count is within the budget, spent where the silhouette and the
  top-down view need it.
- No loose vertices or edges, duplicate vertices, zero-area faces, or faces
  hidden inside the hull. Generated meshes usually carry all of these.
- Flat panels are flat and hard edges are straight in every capture.

### UV atlas

- Every face has UVs in one atlas map, and all textures of a material use it.
- Islands overlap only where a mirrored or repeated part shares texels on
  purpose, and are spaced so neighbours do not bleed in smaller mip levels.
- Texel density is even, apart from parts given more on purpose.

### Normals

- Face normals point outward: model pipelines cull back faces, so a flipped face
  is a hole. A thin sheet seen from both sides needs faces on both sides.
- Smooth and sharp edges match the form, with no dark or pinched shading.

### Modifiers and helpers

- No unapplied modifier is left. The export does not apply them, so their result
  would vanish without an error. The one exception is the armature of a
  creature ([`creature-rigging.md`](creature-rigging.md)).
- No helper object is left in the scene. Hidden objects export too.

### Symmetry

- Mirrored parts match across the axis.
- A negative-scale linked duplicate is safe only in a scene with no animation,
  because only a static export corrects its face winding. In any other scene,
  make the half real geometry, apply its scale, and turn its normals outward.

### Orientation and sidecar

- Author with the front along +X and up along +Z.
- The exported GLB is Y-up and the packer does not turn it back, so the sidecar
  `<Name>.blend.glb.model.json` beside the GLB carries a 90 degree X rotation.
  [`ExportJobs/AGENTS.md`](../../../../DataPacker/Source/ExportJobs/AGENTS.md)
  `## Model Alignment` owns its format.
- In the captures the model is upright and faces the same way as the project's
  other models.

### Pivots

The Blender origin does not survive packing: export recenters the model on its
bounds and normalizes its size (`## Scene and Model` in the same document).

- Restore the pivot with the sidecar `offset`: the vector from the pivot to the
  bounds center, in the exported Y-up axes, times the export's normalizing
  scale. It is in those axes because offset applies before scale and rotation
  (`common::GetModelAlignment`).
- Keep the pivot inside the model's top-down outline, or packing fails. A part
  hinged at its edge therefore cannot put its pivot at the hinge this way. Use
  an animated node for it, as below, or leave the pivot inside and report the
  hinge position for the game code to apply.

### Moving rigid parts

Vehicles, machines, and other rigid assemblies get no armature. Build each
moving part, such as a turret, barrel, or door, as its own sub-assembly, whole
and closed where it separates from its neighbour, in one of two ways:

- a separate model the game code places. Each model is centered and normalized
  on its own, so give each sidecar the `offset` that restores its pivot and the
  `scale` that restores its size relative to the other parts;
- an animated object in one scene with no skin, whose Blender origin is its
  pivot. The scene then has animation, so the negative-scale rule above applies.

### Material and texture limits

- The material count is within `SceneHeader::kiMaxMaterials` after splitting: a
  material shared by several mesh objects counts once per object. Join objects
  that never move apart.
- The exported file's texture count is within `SceneHeader::kiMaxTextures`. The
  pack fails when it is over.

### Source files

- Raw generated files, and their loose images, stay outside every `Data` root.
  DataPacker packs any scene file it finds there.

## Done when

Every checklist item is met: triangle count, loose geometry, UV coverage,
modifiers, scales, helpers, and material count by Blender measurement; texture
count by a successful pack; shape, shading, orientation, and symmetry on the
captures.
