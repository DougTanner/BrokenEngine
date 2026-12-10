<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-09T16:15:19.188Z","dependsOn":[],"tier":2} -->
# Fix ModelViewer outline overlay near-plane clipping and comment

## Context

In `Projects/ModelViewer/Source/ModelViewerUi.cpp:554-555`,
`RenderModelViewerUi` carries a pre-existing comment stating that collision
outline vertices need no near-plane clipping because they lie within one fitted
radius of the aligned center and are already aligned so their world matrix is
identity. Both assumptions are false on reachable viewer states:

1. `GetSelectedModelOutline`
   (`Projects/ModelViewer/Source/ModelViewerMetadata.cpp:252-258`) reads the
   packed `common::ModelOutline`, whose vertices were baked at the packed
   alignment, and `RenderModelViewerUi`
   (`Projects/ModelViewer/Source/ModelViewerUi.cpp:564`) projects them with
   `XMMatrixIdentity()`. When the user edits alignment in the Flight tab,
   `ValidateModelAlignment`
   (`Projects/ModelViewer/Source/ModelViewerMetadata.cpp:167-168`) updates
   `mMatModelAlignment` and resets `miFittedSelection`, causing
   `ModelViewerApplication::Update`
   (`Projects/ModelViewer/Source/ModelViewerApplication.cpp:374-381`) to refit
   the orbit camera to
   `GetAlignedPreviewBounds(*this, mMatModelAlignment, ...)`. The packed
   outline vertices are then no longer centered on or bounded within one fitted
   radius of the refitted camera target and can pass behind the camera near
   plane.
2. `UpdateModelOutline`
   (`Projects/ModelViewer/Source/ModelViewerMetadata.cpp:269`) builds the green
   preview outline `mOutlineVertices` via `common::OffsetPolygon` with
   `rOutline.fOutlineInsetMeters - rApplication.mfOutlineInset`. When the
   slider lowers `mfOutlineInset` below the baked inset, `common::OffsetPolygon`
   (`Common/Math/ConvexHull.h:291,301`) inflates outward with
   `Clipper2Lib::JoinType::Miter` (`kfMiterLimit = 2.0`), so sharp corners can
   extend past the fitted rest radius even without alignment edits.

Projecting vertices behind the camera near plane with `XMVector3Project`
produces inverted or off-plane screen coordinates that corrupt the ImGui
overlay polyline.

This issue was surfaced by `/comment-review` finding F1 during a prior
ModelViewer refactor and deferred because it was pre-existing and outside that
refactor's scope.

## Design

Recommended approach: keep the world matrix as `XMMatrixIdentity()` (so magenta
continues to show the packed outline in its baked space as
`Projects/ModelViewer/AGENTS.md` specifies), clip each closed outline edge
against the camera near plane before projecting to screen space, and fix or
remove the false comment.

Specifically, in `RenderModelViewerUi`
(`Projects/ModelViewer/Source/ModelViewerUi.cpp:552-572`):

1. Transform each outline vertex `(rVertex.x, rVertex.y, fOutlineZ, 1.0f)` into
   clip space using `pCamera->mMatModelView * pCamera->mMatModelPerspective`
   (or into view space with `pCamera->mMatModelView` before projection).
2. For each closed edge `(v0, v1)` of the outline polygon, clip the segment
   against the Vulkan/DirectXMath near plane (`z >= 0` and `w > 0` in clip
   space, matching the `[0, 1]` depth range passed to `XMVector3Project`) and
   skip edges completely behind the near plane.
3. Project only the surviving clipped segment endpoints into viewport
   coordinates and draw them through `ImDrawList` (`AddLine` per clipped edge,
   or `AddPolyline` over clipped runs) with the existing magenta/green colors
   and scaled thicknesses.
4. Update or remove the comment at
   `Projects/ModelViewer/Source/ModelViewerUi.cpp:554-555` per
   `Documents/C++StyleGuide.txt` rule 64 so it does not claim outline vertices
   stay within one fitted radius of the aligned center.

Using clip-space segment clipping avoids changing the packed-outline contract
or requiring a mesh re-bake, and handles both alignment edits and outward miter
expansion uniformly.

## Critical files

- `Projects/ModelViewer/Source/ModelViewerUi.cpp` — `RenderModelViewerUi`
  outline overlay projection and comment (`:552-572`)
- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp` — read-only context:
  `ValidateModelAlignment` (`:127-170`), `GetSelectedModelOutline`
  (`:252-258`), `UpdateModelOutline` (`:260-280`)
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp` — read-only context:
  camera refit on alignment change (`:374-381`)
- `Common/Math/ConvexHull.h` — read-only context: `common::OffsetPolygon`
  (`:289-301`)

## In scope

- Near-plane clipping for the magenta and green collision outline overlays in
  `RenderModelViewerUi`
  (`Projects/ModelViewer/Source/ModelViewerUi.cpp:552-572`).
- Updating or removing the false comment at
  `Projects/ModelViewer/Source/ModelViewerUi.cpp:554-555`.

## Out of scope

- Changing `common::OffsetPolygon` or `kfMiterLimit` in
  `Common/Math/ConvexHull.h`.
- Re-transforming packed outlines by `mMatModelAlignment` or changing the
  Collision tab contract in `Projects/ModelViewer/AGENTS.md`.
- Modifying hardpoint marker projection (`ModelViewerUi.cpp:533-551`), camera
  fitting (`ModelViewerApplication.cpp:374-381`), or metadata validation
  (`ModelViewerMetadata.cpp`).

## Acceptance criteria

- `Projects/ModelViewer/Source/ModelViewerUi.cpp` compiles cleanly for
  `ModelViewer` (`Debug|x64` and `Release|x64`) via `/compile`.
- The false near-plane / fitted-radius comment at
  `Projects/ModelViewer/Source/ModelViewerUi.cpp:554-555` is removed or
  replaced with an accurate rationale.
- Outline overlay edges in `RenderModelViewerUi` are clipped against the camera
  near plane before viewport projection so vertices behind the near plane are
  not projected directly through `XMVector3Project`.
- Visual confirmation (per `.agents/references/visual-verification.md`) if
  requested: in orbit mode on a model with a packed outline, editing alignment
  offset/scale so the packed outline crosses behind the camera near plane or
  lowering the inset slider produces clipped outline segments with no inverted
  screen-spanning artifacts.

## Notes

- Risk tier: Tier 2 (scoped tool runtime behavior in ModelViewer UI overlay;
  no determinism/CRC, wire/protocol, serialization/`.pack`/`kiVersion`,
  save/replay, threading, allocation-tracking, shader, or trust-boundary
  exposure).
- Build target: `ModelViewer` (`Debug|x64`, `Release|x64`).
- Affinity: ModelViewer is client-only (`BT_CLIENT`).
