# Island Export Pipeline

Gaea route baking, archetype patching, region splitting, and island intermediate
generation. An archetype is a reusable Gaea terrain template that an island
export starts from. The parent ExportJobs hub owns generic cache and chunk
rules.

## Cache Lifecycle

Each delivered route owns `BakedIsland.json`, a versioned completion declaration
binding the current island configuration, effective patched terrain, parsed
`Engine/Data/Islands/BeachColorTuning.json` identity, stage versions, and
complete accepted leaf set to seven identities per leaf: a hash of the eight
parsed `BakedDimensions.json` values and exact-byte hashes of the six binary
files. Publication validation and chunk caching share the parsed dimensions
identity, while `BakedIsland.json` alone owns the parsed beach-colour tuning
identity, so JSON formatting and key order do not affect either. The three
source geometry inputs (`BakedDimensions.json`, `Elevation.r32`,
`MeshProcessed.bin`) sit beside the four BC textures and are canonical for chunk
export; `ExportIsland::Handles` discovers only leaves accepted by
`IsPublishedIslandLeaf`. A validated publication needs neither Gaea nor raw
cache files. Missing or invalid `BakedIsland.json` fails ordinary runs rather
than silently regenerating.

Raw Gaea and split outputs remain under
`%LOCALAPPDATA%/BrokenEngine/DataPackerCache/<project>/Gaea/Islands/`.
`BakeVersion.meta` and `SplitVersion.meta` independently own raw and split
completion. `ReadArchetypeSeaLevel` (`GaeaArchetype.cpp`) falls back to
`kfGaeaSeaLevelDefault` when an archetype omits a `Sea` node or its `Level`.
`BakedDimensions.json` is written last in accepted cache leaves; rejected leaves
— including empty open-ocean split cells in `ProcessBakedRegion`, leaving
`BakeRoute`'s zero-written-leaves check to catch misconfigured routes — retain
no completion marker. Explicit authoring invalidates a route publication before
changing delivered inputs, prunes stale numeric leaves, and runs
`PublishIslandRoute` inside `BakeRoute` under `ScopedInputPins`: it validates
every accepted cache leaf's usability (unscaled load, route `texturePixels`
match, `ApplyBeachPass`, hull, post-beach mesh, and chunk payload bounds) before
mutating any source leaf in the route, then for each validated leaf publishes
`BakedDimensions.json` and `MeshProcessed.bin` from the cache leaf (preserving
the cache source) and stages post-`BeachPass` `Elevation.r32` under
`GetStagingDirectory` before publishing it (leaving the cache leaf's
`Elevation.r32` pre-`BeachPass`), all via `PublishFileIfChanged`, pins and
verifies each published file, and encodes all four tracked BC textures unscaled,
before publishing `BakedIsland.json` atomically and registering the leaves in
`IsPublishedIslandLeaf` before `ExportIsland` runs.
`VerifiedIslandJsonFingerprint` rejects `Island.json` drift during the prepass,
while `RequirePublishedBeachColorTuningFingerprint` rejects
`BeachColorTuning.json` drift against the initial cached prepass fingerprint
when republishing a route in `PublishIslandRoute` (valid published routes reuse
that cached fingerprint and return before the drift check). Source routes for
removed island configurations are pruned by the prepass.

Splitting also densifies the mesh: after the raw Gaea Mesher output is loaded,
`SubdivideBeachBand` recursively splits triangles whose height range overlaps
the beach band — the narrow depth window straddling engine Z 0, tuned by the
`kfBeachSubdivision*` constants in `BakeRoute.cpp` — until their longest
horizontal edge falls under the target. Neighbors outside the band take the
smallest split that absorbs an inherited midpoint without creating new ones, so
the cascade stops one ring outside the band. It runs post-bake on the full mesh
and the chunk crops reuse the result, so a change here bumps the split version,
not the bake version.

Each accepted leaf's downsampled elevation is edge-tapered before it is written:
a band in from every leaf border — interior split cut lines included — ramps
water at or below halfway depth down to the per-island sea floor, so every leaf
blends with the engine's constant open-ocean elevation clear, while shallower
water is preserved almost unchanged so the taper cannot amputate a leaf's
visible sand apron. It is a split-stage step in `ProcessBakedRegion`, so a
change here bumps the split version.

The expensive-export and Gaea-launch forbid guards (`../AGENTS.md`
`## Shared Pipeline`, `../../AGENTS.md` `## Architecture`) govern invalid routes
and dirty bakes; published BC intermediates still pass through packing under the
expensive-export guard because they need no encoding.

Published packing and authorized split-only work succeed with Gaea uninstalled.
An authorized dirty raw bake resolves Gaea before its dirty-stage work begins.

`ResolveGaeaExecutable` and `PatchArchetype` (`GaeaArchetype.h`) own Gaea 3
executable resolution and staged `PatchedArchetype.terrain` patching;
`ArchetypeIdentity` strips `Destination` alongside its editor-only fields so
both `GetArchetypeIdentity` overloads hash identically across paths.
`RunGaeaExport` (`BakeRoute.cpp`) launches Gaea 3 Swarm through
`common::RunExecutable` with PascalCase flags and no graph-variable forwarding;
`Mesher` density is owned by the archetype `.terrain` file rather than
`Island.json`.

## Island Outputs

Each complete leaf produces a `kIsland` chunk plus independently routed BC
texture intermediates for color, normals, ambient occlusion, and the RGBA
material mask. The mask channels are rock, sand, snow, and flow. Raw `Flow.png`
is pinned alongside the other raw mask inputs during route publication, and Flow
is packed into the delivered `Masks` BC7 output whose hash `BakedIsland.json`
records; `Documents/Features/Graphics/IslandFlowMaskUsage.md` owns why it is
kept. Texture filenames and formats are producer/consumer contracts; update the
runtime shader and upload expectations with any change.

Masking occurs before mip generation. Underwater texels use format-specific flat
values so constant regions survive through mipmaps and compression, while
shoreline above `common::kfUnderwaterMaskThresholdMeters` remains available to
rendering and placement. That one shared constant is the whole cut line:
DataPacker bakes both the texture mask and the valid-area hull from it, and the
engine publishes the same value to the shaders and to the debug hull draw. Never
introduce a second local threshold — nothing would catch baked textures drifting
out of step with the shader.

`common::IslandHeader` in `Common/DataFile.h` owns the island chunk payload
layout, channel mapping, and thumbnail format, while `LoadUnscaledIslandLeaf`
in `BakeIslandIntermediates.cpp` owns the thumbnail size rule. The hull must
have at least three vertices and remain convex and counter-clockwise because
deterministic client/server island placement consumes it through
`common::ConvexHullsOverlap` with no substitute shape;
`BuildIslandValidAreaHull` rejects hulls with fewer than three vertices before
publication and serialization, and `VerifyHullCcwConvex` asserts convexity and
counter-clockwise winding before serialization.

`IslandHeader` also carries the leaf's peak height, defined in its
`Common/DataFile.h` field comment.

`PublishedIslandBake` runs `BeachPass` once per leaf during publication on the
pre-`BeachPass` cache leaf `Elevation.r32` and writes the post-`BeachPass`
unscaled result to delivered `Elevation.r32`; `ExportIsland` reads delivered
`Elevation.r32` directly without running `BeachPass`. `BeachPass` lifts seabed
above `common::kfUnderwaterMaskThresholdMeters` before texture masking, leaving
raw land unlowered and raised seabed at or above `common::kfSeaBottomMeters`.
`PublishedIslandBake` synchronizes `Normals`, `AmbientOcclusion`, `Color`, and
`Masks` to the unscaled `BeachPass` heightmap, weights, and texel pitch
(bilinearly for the full-resolution textures), keeping the tracked BC textures
independent of `kiIslandScalePermille`. `BuildPostBeachProcessedMesh`
(`BakeIslandIntermediates.cpp`) re-samples `MeshProcessed.bin` vertex Z from
the post-`BeachPass` heights and runs `SubdivideBeachBand` for publication
validation and before `ExportIsland` strips Z and scales XY. `Color` also
carries a strandline and damp band from the pass's shore-distance and exposure
fields, stream crossings built by `BuildBeachStreamField` and shaded by
`ShadeBeachStreamPixel` (`BeachStreams.{h,cpp}`) using the flow mask
`EncodeMaterialMasks` returns, and back-beach dune clumps that hand sand back
to Gaea's colour and drop it from `Masks`.
`Engine/Data/Islands/BeachColorTuning.json` holds the strandline, damp-band,
dune, and wave-exposure tuning values (`BeachPass.{h,cpp}` owns parsing,
validation, and fingerprinting), while `kBeachTuning` in `BeachPass.h` and the
stream-crossing constants in `BeachStreams.cpp` stay in C++ (`## Versioning`
owns the version-bump and authoring-invalidation rules for both). To tune any
of them on published routes in the primary checkout, run the Release DataPacker
with `BT_DATAPACKER_ALLOW_GAEA_EXPORT=1` — rebuilding DataPacker from Visual
Studio in Release after C++ edits, while `BeachColorTuning.json` edits need no
C++ edit or DataPacker rebuild (game builds run the Release DataPacker;
`PreBuildEvent` and `CustomBuildStep` in
`../../../../Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/AGENTS.md`
own the mechanics).

Export multiplies the footprint, mesh XY, and elevation samples above 0 by
`common::IslandScale` of the project's `kiIslandScalePermille`
(`../../AGENTS.md` `## Output Structure`), so the runtime and shaders only ever
see scaled values. The shore distance, hull, and peak are derived after that
and carry the scale with no other step; `fWorldElevationMeters` stays baked
because only a debug range reads it. Export must match offshore crop borders
on the negated shore-distance (G) channel to its `-common::kfShoreSdfMaxMeters`
elevation render-target clear (`NegateAndTaperShoreDistanceEdges` in
`ExportIsland.cpp` owns the negation and taper mechanics;
`RenderTargetTextures::CreateTerrainTextures` owns the clear). Samples at or
below 0 stay, so the sea floor, the underwater threshold, the masks, and the
tracked BC textures do not change with the scale.

JPEG diagnostics belong only in the parallel
`%LOCALAPPDATA%/BrokenEngine/DataPackerCache/.../Gaea/Diagnostics/` tree, never
the source checkout.

## Versioning

The publication schema owns delivered file identity rules and has its own
version, independent of the four calculated stages; bump only the owner of
changed bytes or contracts. The bake version covers raw Gaea output; the split
version covers post-bake crop, split, leaf-output, or completion rules.
`ExportIsland::kiTextureVersion` (`ExportIsland.h` owns its consumer list)
joins `BakedIsland.json` publication identity and governs both the BC texture
encode and `BeachPass`, while the Island job version, which the `ExportIsland`
constructor computes, covers only the `common::IslandHeader` chunk payload and
layout. Editing the three source geometry inputs or a published leaf's Color
and AO (which the map thumbnail derives from) dirties the chunk through
`ExportIsland::GetInputFingerprint` with no bump, while a chunk-only payload
layout or behavior change bumps the `ExportIsland` constructor's `Version(...)`
alone (skipping BC re-encodes) and may also require the shared data-format
version. Changing validated parsed values in
`Engine/Data/Islands/BeachColorTuning.json` invalidates published routes
through `BakedIsland.json` with no manual version bump (chunk cache keys follow
the republished delivered files), whereas a missing or invalid file fails
before publication validation without removing `BakedIsland.json`, even under
`BT_DATAPACKER_ALLOW_GAEA_EXPORT=1`. Bumping `ExportIsland::kiTextureVersion`
or changing validated parsed values in `BeachColorTuning.json` causes ordinary
runs to fail closed with `Invalid published island route`; authorized authoring
invalidates `BakedIsland.json`, republishes delivered geometry and BC textures
with `BakedIsland.json` inside `BakeRoute`, and then re-packs chunks only when
dirty checks mark them dirty (reusing clean chunks when republished inputs are
unchanged). Landing a `BeachPass` geometry edit still bumps `Frame::kiVersion`
(`../../../../Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md`
`## Invariants`), while a local try does not. The project's
`kiIslandScalePermille` joins the Island job and Islands manifest versions
through `common::IslandBakeContractHash`, so changing it takes no manual bump
here. `../../../../Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation`
owns the frame-version rules for the scale and for a change to the island set
placement picks from, which no version here reaches.

The BC outputs are tracked in the checkout, which shapes the texture stage: its
version stays a plain `int64_t` outside `ExportJob::Version(...)`, so a
chunk-header layout change cannot rewrite hundreds of megabytes of tracked
textures for byte-identical output. `BakedIsland.json` is the sole owner of
island texture freshness. `ExportIsland` uses base `ExportJob::CheckDirty`,
pinning `BakedDimensions.json`, `Elevation.r32`, `MeshProcessed.bin`,
`kpcIslandColor`, and `kpcIslandAmbientOcclusion` in
`ExportIsland::GetInputFingerprint` and decoding Color and AO via
`DecodeIslandTextureMip2` (`RequirePinned` before `common::ReadEntireFile`).

## See Also

- `../Texture/AGENTS.md` - texture intermediate encoding
- `../../../../Common/Math/AGENTS.md` - deterministic convex-hull contract
- `../../../../Engine/Source/Frame/AGENTS.md` - runtime island placement
  ownership
