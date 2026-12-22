<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:36:34.062Z","dependsOn":["Documents/Plans/Engine/FixIslandMeshCracksAndCropCorners.md"],"tier":3} -->
# Generate the full mip chain for every exported texture

## Context

`DataPacker/Source/ExportJobs/AGENTS.md` `## Matching and Routing` requires that
"Regular images generate a full mip chain". `Texture::MakeMipmaps`
(`DataPacker/Source/ExportJobs/Texture/Texture.cpp`, lines 343-374) stops
before the chain is complete, so exported textures lack their smaller levels. A
full chain halves each axis, clamping it at 1, until both axes are 1.

### Root cause

Two conditions in the one shared generator end the chain early:

- The loop at line 349 runs only while both axes are above 1. An 8x4 RGBA8
  image stops at 2x1 instead of 1x1, and a 256x1 image gets no smaller level.
- For BC4, BC5 and BC7, lines 356-366 return when the next level has an axis
  under 4 or not a multiple of 4. An 8x8 BC7 image stops at 4x4, and a 12x12 BC7
  image keeps only its base level.

The code has stopped at partial blocks on purpose since the first commit in this
history (`e571f6f11`), with no reason recorded. The full-chain contract is in
the same commit. This Plan trusts the documented contract over the code.

Nothing else needs the early stop:

- `common::SizeInBytes` and `common::ComputeImageByteSize`
  (`Common/DataFile.h`) already round partial blocks up and clamp each axis on
  its own.
- `Texture::EncodeBlocks` (`Texture.cpp`, lines 463-486) already rounds the
  block count up and repeats edge texels to fill a partial block.
- `TextureUploadManager::ValidateTextureDimensions`
  (`Engine/Source/Graphics/Managers/TextureUploadManager.cpp`) accepts any
  count up to a full chain, and `common::TextureHeader::kiMaxMipLevels` covers
  the full chain of the largest allowed texture.
- `DecodeIslandTextureMip2` (`DataPacker/Source/ExportJobs/ExportIsland.cpp`)
  needs a minimum of levels and reads only mip 2.
- The pinned `stb_image_resize2.h` (v2.18, commit
  `2c980bb59875b0d32144a71867fbdebb2f77cd20`, lines 7371-7373) can report failure
  for the arguments this call passes only when a memory allocation fails, so it
  accepts the smaller levels.

### Callers

Every caller takes the short chain and publishes its count:

- `ExportTexture::ProcessRegularTexture` and `ExportTexture::ProcessArrayTexture`
  (`ExportTexture.cpp`)
- the texture loop of `ExportScene` (`ExportScene.cpp`, line 721)
- `MaskMipSaveTexture` (`Island/PublishedIslandBake.cpp`, line 102)
- `Texture::Downsize`, which passes a level limit and must keep its result

### Measured at commit `e36c21af6`

| Textures | Affected | Missing |
|---|---|---|
| Published island BC textures (72 leaves x 4) | 288 of 288 | They hold 3-8 levels; a full chain has 9-13. |
| Standalone images and scene images | 282 of 412 | 272 stop at the BC limit under 4, 10 at a short side of 1. |

- Islands lose the most. Their smallest level is 20-476 pixels on its longer
  side, and 196 of the 288 stop above 64 pixels. For example,
  `Engine/Data/Islands/03/1x1/0/Color.BC7_UNORM_BLOCK` is 7616x7616 with 5
  levels of 13, so its smallest level is 476x476.
- Of the 282 others, 261 already reach a smallest level of at most 4 pixels and
  13 one of 5-16 pixels. The other 8 are the 256x1 water depth lookup tables,
  `Engine/Data/Textures/Water/DepthLut*.png`, which have one level each.

Only missing levels were measured. **No visual effect was observed or
measured**: no render was checked, and no camera position or harness setup was
recorded. The possible effect is shimmer where an island covers few pixels,
because the GPU cannot pick a level smaller than the last one stored.

## Design

1. Settle `## Unresolved decisions` for the water lookup tables first, because
   the generator fix gives them eight new levels.
2. In `Texture::MakeMipmaps`, continue until both axes are 1 or the level limit
   is reached, and remove the BC size checks. Recommendation: also remove the
   `vkFormat` parameter, because nothing in the function would read it. There is
   no per-caller exception, no option, and no support for old outputs.
3. Bump the version of each producer whose bytes change:

   | Version | Why |
   |---|---|
   | `ExportTexture::kiVersion` (`ExportTexture.h`) | Standalone texture chunks change. |
   | `ExportScene::kiVersion`, raw number (`ExportScene.h`) | Scene texture intermediates change; `.PreExport` proofs compare it. |
   | `ExportIsland::kiTextureVersion` (`ExportIsland.h`) | Published island BC textures change. |

   Leave these alone: `kiPreExportMarkerVersion`, the publication schema
   version, the `ExportIsland` constructor's `Version(...)`, `kiBakeVersion`,
   `kiSplitVersion`, `common::DataHeader::kiVersion` and `Frame::kiVersion`. No
   layout, island geometry or simulation input changes.
4. Establish the island republish route below, then regenerate all tracked
   outputs and land them with the code.

### Regenerating the island textures

The island textures are tracked outputs, and `BakedIsland.json` records
`kiTextureVersion`. Bumping it makes every ordinary DataPacker run fail with
`Invalid published island route` until all routes are republished, so code and
republished files must land together.

Not settled by the analysis: whether the cached Gaea routes on the PC doing the
work are enough. Establish this before bumping the version, following
`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Cache Lifecycle` and
`## Versioning`. What the code shows:

- `BakeRoute` (`Island/BakeRoute.cpp`, lines 539-561) launches Gaea only when
  `IsGaeaRawDirty`, and re-splits only when `AreLeavesDirty`. Neither reads the
  texture version, so with a clean cache a texture bump alone should go straight
  to `PublishIslandRoute`.
- `PublishIslandRoute` still reads raw files from the per-user cache
  (`%LOCALAPPDATA%/BrokenEngine/DataPackerCache/<project>/Gaea/Islands/`),
  including `Color.png`, `Normals.exr`, the mask pictures and each leaf's
  `AmbientOcclusion.r16`. The tracked files alone are not enough.

Confirm that every route's raw and split cache is present and clean. If any
route would need a new Gaea bake, stop and report it: a new bake is not part of
this Plan.

Recommended run: the `/compile` game build with `-AllowGaeaExport`, which is
the switch that permits publication, and with
`BT_DATAPACKER_FORBID_GAEA_EXPORT=1` set by the caller. The build keeps that
guard, so a route that unexpectedly wants a bake fails instead of launching
Gaea. Approval of this Plan authorizes that republish. Finish the C++ first: a
later edit to the generator needs another bump, to a value no build has used.

### Risks and invariants

Risk tier: Tier 3 with the recommended decision below, because the change then
spans DataPacker and an engine shader, which are independently owned
subsystems. With option 2 it stays inside DataPacker and may be reclassified by
`.agents/references/risk-tiers.md`.

- The levels that exist today keep their exact bytes. Only levels are added.
- Island geometry, `Elevation.r32`, the leaf set, the hull and the map thumbnail
  do not change, so nothing reaches the simulation, the Frame CRC, the network,
  saves or replays.
- The chunk and intermediate formats do not change, only the level count they
  already store.
- Whole encode chains stay under `Texture::sEncodeMutex`.

## Unresolved decisions

What should happen to the eight 256x1 water depth lookup tables? Before
choosing, confirm how the water shaders sample them and whether the new levels
would change the water's look. What the code shows:

- `Engine/Data/Shaders/Water/Water.frag` (line 162) is the only shader read. It
  uses `texture()` with the water depth as the horizontal coordinate, so the GPU
  picks the level from how fast the depth changes between pixels.
- The descriptor (`WorldLightingShadowPipelines.cpp`, line 381) names no sampler
  flag, so `TextureManager::GetSampler` returns the linear clamp sampler, which
  blends between levels and allows levels up to 14.

New levels could therefore be used where the depth changes quickly on screen,
such as steep shores or distant water, and would average colors along the depth
axis. How much of the picture this affects is not known.

1. **Read level 0 in the shader (recommended).** Change that one read to
   `textureLod(..., 0.0f)`. The tables get a full chain like every other image,
   and the water looks exactly as it does now. The cost is one shader line and
   eight unused levels per table.
2. **Let the water use the new levels.** No shader change. The water color may
   change, for better or worse, so it needs its own before/after comparison and
   the user's approval.

Option 1 is the author's recommendation because a lookup table holds a function
of depth, not a picture, and it keeps an unrelated look change out of this fix.
Excluding the tables from the generator is not an option: it would be the
per-caller exception this Plan avoids.

## Critical files

- `DataPacker/Source/ExportJobs/Texture/Texture.cpp`
- `DataPacker/Source/ExportJobs/Texture/Texture.h`
- `DataPacker/Source/ExportJobs/ExportTexture.cpp`
- `DataPacker/Source/ExportJobs/ExportTexture.h`
- `DataPacker/Source/ExportJobs/ExportScene.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.h`
- `DataPacker/Source/ExportJobs/ExportIsland.h`
- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`
- `Engine/Data/Shaders/Water/Water.frag` (option 1 only)
- `Engine/Data/Islands/*/*/*/*.BC*_UNORM_BLOCK`
- `Engine/Data/Islands/*/*/BakedIsland.json`
- `Projects/BrokenEngineSandbox/Data/Models/` (generated files only)

## In scope

- `Texture::MakeMipmaps`: the loop condition, the BC size checks, and the
  `vkFormat` parameter in both overloads, with the matching argument at the call
  sites in `Texture::Downsize`, `ProcessRegularTexture`, `ProcessArrayTexture`,
  the `ExportScene` texture loop and `MaskMipSaveTexture`.
- The three version values named in `## Design`.
- The republish of all 13 island routes: the 288 BC textures and the
  `BakedIsland.json` files.
- The regenerated tracked BC intermediates and `.PreExport` proofs of the
  BrokenEngineSandbox scenes.
- Only after the user picks option 1: the `depthLutSampler` read in
  `Water.frag`.
- A comment or `AGENTS.md` sentence that the change makes false.

## Out of scope

- Any new Gaea bake or re-split, and any change to an archetype, `Island.json`
  or `BeachColorTuning.json`.
- The mip filter, block encoder quality, underwater masking and texture sizes.
- Cubemaps, KTX files and the reflection pre-pass, which have their own mip
  rules, and raw intermediates' supplied layouts.
- Removing the five-argument `MakeMipmaps` overload or the `ToBc4`, `ToBc5` and
  `ToBc7` wrappers.
- Sampler settings, and any shader read other than the one named above.

## Acceptance criteria

1. DataPacker Release and the BrokenEngineSandbox client and server build, and
   the generation build publishes all 13 island routes without launching Gaea.
2. Every regenerated BC intermediate, island and scene, stores
   `floor(log2(max(width, height))) + 1` levels. So does the chunk header of
   every standalone regular image and every `[A<cols>x<rows>]` layer, including
   a non-square image and a 256x1 lookup table.
3. For each regenerated island and scene BC intermediate, the inflated bytes of
   the levels that existed before equal the baseline's.
4. Under `Engine/Data/Islands`, only BC textures and `BakedIsland.json` files
   differ from the baseline, and the set of leaves is unchanged.
5. A later ordinary BrokenEngineSandbox build, without `-AllowGaeaExport`,
   accepts the published routes and re-encodes nothing.
6. The user compares islands before and after, seen from far away and while the
   camera moves, and approves them, following
   `.agents/references/visual-verification.md`. The same comparison covers the
   water near shores: it is unchanged under option 1, or approved under
   option 2.

## Notes

- Origin: the architecture review of a deep analysis of
  `DataPacker/Source/ExportJobs/Texture`. Two reviewers found the defect
  separately and a third confirmed it. It is pre-existing.
- The metadata dependency orders this Plan after the other change that
  republishes all 13 island routes. Each `BakedIsland.json` holds hashes and
  versions from both, so the two cannot be merged by hand if done at once.
- The republish rewrites all the island BC textures in Git, hundreds of
  megabytes, although the added levels are small.
- Session worktrees omit `Engine/Data/Islands` and `Engine/Data/Textures`; root
  `AGENTS.md` `## Environment` tells how they are restored.
