# PBR Texture

## Extra inputs

- Material intent: what each region is made of, how worn it is, and which parts
  emit light.
- Turnaround references: images of the same subject from known directions.
- `Regions`, for a model that already has its maps: the list that
  [`finding-regions.md`](finding-regions.md) describes. A pass changes only its
  one region.

## Captures

Every orbit preset the ModelViewer capture recipe lists under `-Views`, in the
rest pose, with no clip.

## Checklist

### Channels

[`Engine/Data/Shaders/Model/AGENTS.md`](../../../../Engine/Data/Shaders/Model/AGENTS.md)
and
[`Model.frag`](../../../../Engine/Data/Shaders/Model/Model.frag) own what each
channel means to the renderer.

- Base color holds surface color only, with no painted light, shadow, or
  reflection. The engine adds those. A region's repair keeps the soft sheen its
  own paint already has, so that it matches the paint around it.
- Metallic separates metal from non-metal cleanly, and roughness varies with the
  material and its wear.
- Normal detail is tangent-space with green up, and raised parts look raised
  from every captured view.
- Occlusion darkens only creases and contact areas.
- Only base color and emission images are sRGB. All others are `Non-Color`.

### Exporter limits

- Materials use one Principled BSDF linked directly to the active output. The
  loose-image wiring under `### Image sources` skips any other setup.
- Occlusion exports only through the `Occlusion` input of a
  `glTF Material Output` node group.
- Emission strength is at most 1. The exporter writes anything above it as an
  extension DataPacker never reads, so put the brightness in the color.
- Alpha clipping draws opaque. Cut the shape in geometry, or use blended alpha
  where the surface is really see-through.
- Every Image Texture node uses the `Repeat` extension. Any other fails the
  export.

### Painting

- Never paint a flattened UV atlas directly in 2D: a stroke there crosses
  islands that are not neighbours on the model. Put color on the atlas only by
  projecting in 3D or by baking.
- Project each reference through a camera matched to its direction, keep only
  the faces that look toward that camera, and bake the result to the atlas.
  Blend where projections meet, and fill what no reference shows from the
  matching material.
- Bake normals and occlusion from the detailed mesh, or from procedural
  materials, with a margin around each island.
- No seam, stretched projection, or ghost of a second view shows in a capture.

### Image sources

- Use an image-generation tool only when this host lists one or the companion
  names one. Otherwise project the references and paint or bake in Blender.
- Keep generated and working images under `Temp/`, and pack the final ones into
  the `.blend`. DataPacker matches loose images beside the source, or in a
  sibling `textures` folder, by name and wires them into inputs that are empty
  (`wire_texture_sets` in `DataPacker/Scripts/ExportBlenderScene.py`).
- An image whose `filepath` stem ends in the DirectX normal-map suffix gets its
  green channel inverted at export, packed ones included (`classify` in the same
  script). Give an image that is already green up a `filepath` without that
  suffix; renaming the Blender image changes nothing.

## Done when

Every checklist item is met: node setup, color spaces, extensions, packing, and
image `filepath` stems by Blender measurement; materials, detail, and seams on
the captures, compared with the turnaround references.
