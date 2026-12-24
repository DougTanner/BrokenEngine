# DataPacker Export Jobs

Asset processors convert source files into cached `.pack` chunks. The parent
`RunExportJobs<T>` orchestration discovers each job by `Handles()` and assembles
its output.

## Shared Pipeline

- `ExportJob` owns content-fingerprint dirty checks, cache metadata, chunk I/O,
  and failure cleanup. `%LOCALAPPDATA%/BrokenEngine/DataPackerCache/<project>`
  holds chunks and fingerprints; a job's chunk and fingerprint metadata
  filenames are derived on demand from its export-format version (`miVersion`)
  and content key (`mContentKey`) by `GetChunkFile()` and
  `GetCacheMetadataFile()`. `ExportJob::CaptureInputFingerprint` keys every
  job from `GetInputFingerprint` (`## Shader Dependencies` owns the shader
  fingerprint rule) in `CheckDirty` and before `Export()` in `RunExport`, using
  content fingerprints only so trees with equal key inputs share one entry and
  trees with different key inputs keep separate entries. `ExportJob::RunExport`
  guards dirty execution with `InputFingerprintCache::ScopedInputPins`, rejects
  key drift when `mContentKey` is set, calls `ReleaseAll()` before
  `CleanupOnFailure()`, and rechecks `GetInputFingerprint` after `Export()`
  before committing `.chunk`, `UpdateCacheMetadata()`, and `.meta`.
  Checkout-local packs and manifests can be rebuilt from clean shared chunks
  without re-exporting sources. The `.meta` also records the chunk body's CRC,
  so comparing a clean job with the manifest reads no chunk body.
- Before a clean cached chunk body is republished, its CRC is checked against
  the `.meta` record and its chunk-header CRC against the job's path CRC; a
  failed read or a mismatch logs a warning and falls back to a full re-export.
- A job's path CRC and its chunk header's `pcPath` come from one UTF-8
  input-root-relative path string, `ExportJob::mRelativeFile`. A CRC by which
  one chunk references another generated chunk must equal that chunk's header
  CRC, so build its text by appending to `mRelativeFile`, never through
  `std::filesystem::path::string()`, whose narrow text follows the process code
  page (`DataPacker/Source/AGENTS.md` `## Architecture`).
- A successful export writes derived metadata before the primary fingerprint.
  Interrupted or failed work therefore remains dirty, and jobs remove incomplete
  sidecars in `CleanupOnFailure()`.
- `ExportJob::Version(N)` folds in `sizeof(common::ChunkHeader)`. Jobs that
  serialize additional payload structs also fold in their sizes (`ExportScene.h`
  and `ExportModel.h` show the pattern). Same-size reorder or semantic changes
  need the owning manual version bump; the layout `static_assert`s in
  `Common/DataFile.h` name which job's version owns each payload struct, so read
  the failing assertion message instead of guessing which version to bump.
- Because an entry name identifies the exporter only by its version (first
  bullet), a raw version bumped by one can, rarely, land on a value an unlanded
  or reverted build already wrote, and DataPacker then reuses that build's
  stale entries (seen once as stale zlib texture chunks tripping the client's
  LZ4 decode assert). Watch for it when rebasing over another change that bumps
  the same job's version or after reverting a bump, and bump to a value neither
  side used.
- Tracked source+output proofs beside their outputs let cold-cache runs
  converge without rewriting tracked `Data/` files: Scene `.PreExport`
  (`kiPreExportMarkerVersion` plus scene `Version(...)`), Blender
  `.BlenderExport` (`kiBlenderExportVersion`), IBL `.IblExport`
  (`kiCubemapIblFingerprintVersion`), and Island `BakedIsland.json`
  (`Island/AGENTS.md` owns island publication and texture freshness). Scene,
  Blender, and IBL markers go through `public static`
  `ExportJob::ReadMarkerFile`/`WriteMarkerFile`; `WriteMarkerFile` skips writing
  only when the file has exact filename spelling (`HasExactFilename`) and
  `common::ContentsEqual` matches. Scene, Blender, and IBL proofs invalidate
  lazily only before an actual `Data/` mutation (`.IblExport` writes a pending
  ownership marker instead of deleting itself), whereas `UsePublishedIslandBake`
  removes an invalid `BakedIsland.json` eagerly on authorized validation
  failure unless `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1` vetoes authoring.
  The keyed cache `<GetCacheMetadataFile()>.pre-export` sidecar binds each
  shared scene chunk entry to its validated `.PreExport` proof JSON
  (`ExportScene::UpdateCacheMetadata` owns writing it). Root `.gitattributes`
  marks which of these tracked outputs carry `export-output`.
- Each job's `std::async` launch wraps `RunExport` in
  `common::ThreadLocal::Entry`, so the job runs with its own worker's
  `ThreadLocal` and workbuffer. Keep job output and scratch isolated from other
  parallel exports.
- `AllocateHeaderAndData` is normally called once per export. Scene animation
  data and the model outline and hardpoint sections are appended afterward; the
  chunk size excludes them and a header pointer captured before vector growth is
  invalid after reallocation.
- `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1` must fail before dirty Gaea, IBL
  convolution, or texture encoding begins. Clean cached outputs remain readable
  under this guard.

## Matching and Routing

`Handles()` determines both ownership and initial chunk flags. Filename tags and
path components are inputs the output actually depends on: `[C]` marks cubemaps
(`ExportTexture::Handles` accepts `[C]` only on directories or files whose
extension is in `kpPictureExtensions` or `kpEncodedExtensions`, so tracked
`[C]*.IblExport` proofs are never claimed as textures; an untagged file directly
inside a `[C]` directory is never a standalone texture, and
`ExportTexture::ProcessLiveCubemap` picks that cubemap's faces),
`[A<cols>x<rows>]` marks 2D texture-array sprite sheets, `[BC4]`/`[BC5]`/`[BC7]`
select block formats, and a regular file in or below a `Raw` folder of its input
directory is a raw asset. A non-`[C]` `kpPictureExtensions` file in or below a
`Models` folder of its input directory is never a standalone texture
(`ExportTexture::Handles` holds the reason). Shader stage flags are added by the
shader job. No chunk carries a compression flag: the chunk type alone says
whether a chunk is compressed (`engine::IsCompressed`), so the texture and
island jobs LZ4-compress exactly those types and no other job compresses.

Regular images generate mip levels until either side is 1; a block-compressed
image stops before the first level whose width or height is not a multiple of 4;
raw BCn and half-float intermediates preserve their supplied mip/face layout;
KTX and live six-face cubemaps preserve cubemap ordering. For each live-cubemap
face, the exporter calls `RequirePinned` on that face immediately before
constructing its texture, and requires the first face to be square and later
faces to match its dimensions. A live cubemap always encodes to BC7 and is
packed as `VK_FORMAT_BC7_SRGB_BLOCK`; a `[BC4]` or `[BC5]` tag on it fails the
export. `[A<cols>x<rows>]` is incompatible with `.ktx`, `Raw`, and `[C]` inputs
and requires at least two layers and sheet dimensions evenly divisible by `cols`
and `rows`; it slices cells in row-major order, builds each cell's mip chain in
isolation so adjacent frames never bleed across mips, and packs layers
layer-major/mip-minor with `TextureHeader::uiArrayLayers` set to the layer
count.

Texture encoding and chunk routing are described in `Texture/AGENTS.md`.
Island/Gaea ingest is described in `Island/AGENTS.md`.

## Scene and Model

Scene discovery accepts `.blend`, `.gltf`, `.glb`, `.fbx`, `.obj`, `.dae`,
`.ply`, `.stl`, and `.3ds`. A `.blend`, `.fbx` or `.obj` file, its extension
compared ignoring case, is an authored scene's Blender source. A Blender source
owns the `.glb` named after its full file name (`X.fbx.glb`, `X.obj.glb`,
`X.blend.glb`), suppressing that file's discovery even when it already exists;
an `X.glb` beside an `X.fbx`, `X.obj` or `X.blend` is an ordinary export-only
scene. The job uses the GLB path for chunk identity, CRCs, manifest entries,
generated symbols, and model/texture names, including when the GLB is initially
missing. Ordinary export-only scenes need no Blender. Commit available
production Blender sources together with their export-ready converted GLBs; none
of these extensions is ignored. Conversion never saves the author source, and
DataPacker never performs Git operations.

Authored scenes convert before the ordinary two-phase scene export. Only
installed Blender 5.2 LTS is supported; no installer or converter configuration
is provided. `DataPacker/Scripts/Invoke-Blender.ps1` owns how Blender is found,
its fixed flags, the lock that lets one headless Blender run at a time on the
computer, and its priority. Clean tracked `.BlenderExport` hits never start that
launcher; only dirty conversions do, through `common::RunExecutable` and
`pwsh.exe` within the scene's asynchronous job, and simultaneous dirty scenes
keep separate scratch outputs and convert one after another. Blender executes
the runtime input `DataPacker/Scripts/ExportBlenderScene.py` with its bundled
Python; both scripts stay outside Visual Studio project membership. DataPacker
does not launch `python.exe`, require a separate Python installation, or embed
Python. `ExportBlenderScene.py` opens a `.blend`, and imports an FBX or OBJ into
an empty scene with Blender's bundled importer. For an FBX source, it overrides
material alpha from the FBX file's own transparency properties;
`DataPacker/Source/AGENTS.md` `## Architecture` owns when such an override is
allowed. Before export, it drops animation actions that move nothing.

The authored scene's primary fingerprint, and so its key, covers its Blender
source, script, and candidate fingerprints (`BlenderExportContentKeyInput`,
calling `FindBlenderCandidateImages`), not the GLB that conversion replaces
after the fingerprint is captured. A tracked `<source>.glb.BlenderExport` proof
beside the GLB (`## Shared Pipeline` owns `kiBlenderExportVersion`) stores a
portable recipe (`BlenderRecipe` owns the schema, omitting machine-local tool
paths and executable hashes), sorted/deduplicated consumed external dependency
hashes, and the published GLB hash. The key leaves out dependencies conversion
alone discovers: each checkout validates its tracked proof independently so
trees with matching local proofs skip Blender conversion, though differing
converted outputs can still force scene chunk rebuilds through the keyed
`.pre-export` sidecar. Every consumed external dependency must resolve
canonically inside `mpInputDirectories` (`Engine/Data` or
`Projects/<Project>/Data`) and is recorded as an input-root-relative
`{root, path, hash}` entry with no out-of-root fallback. Dependencies include
transitive linked Blender data and unpacked images used by exported content,
excluding unrelated datablocks, plus every canonical in-root candidate
discovered by `FindBlenderCandidateImages` (mirrored by
`ExportBlenderScene.py`'s `find_candidates`): regular candidate images in the
resolved source directory tree and its exact sibling `textures` tree when that
sibling lies inside `mpInputDirectories`, searching a shared root once
(extensions `CANDIDATE_EXTENSIONS` in the script, mirrored by
`kpCandidateImageExtensions` in `BlenderExport.cpp`), plus regular `.mtl` files
recursively under the resolved source directory for `.obj` sources. Candidate
discovery uniformly rejects symlinks and junctions on the sibling `textures`
directory, on subdirectories under either candidate root, and on candidate image
or `.obj` `.mtl` files, plus any candidate whose canonical path differs from its
walked entry path. Packed and `GENERATED` images export without external image
dependencies, while unpacked images whose `image.source` is outside
`{"FILE", "TILED", "GENERATED"}` are rejected. For `.blend` sources, consumed
linked libraries and unpacked `FILE`/`TILED` images require `//` relative paths,
except unpacked `FILE` images whose canonical path is in `candidate_set` (such
as relinked images or candidate images loaded by `wire_material`); non-`//`
`FILE` images are unconditionally matched and relinked from candidates
(`relink_images`), and missing `//` images outside candidate scope or extensions
are not relinked so consumed ones fail. For `.fbx` and `.obj` sources, every
unpacked `FILE` image undergoes unconditional candidate matching
(`match_candidates`, rejecting ambiguous ties identically across checkouts; FBX
also resolves unique candidates during import before alpha wiring), and every
consumed unpacked image must be in `candidate_set`. For `.obj` sources, `mtllib`
directives and any existing implicit same-stem `.mtl` beside the `.obj` must be
non-aliased `.mtl` paths resolving inside the resolved source directory (empty,
absolute, anchored, out-of-tree, non-`.mtl`, and symlink or junction alias
libraries are rejected before import). Conversion also fills empty material
inputs from candidates: `BaseColorAlpha` supplies base color rather than alpha,
and `wire_material` owns the Normal Map Strength adjustment when wiring a normal
image. Missing or unreadable dependencies or proof, changed inputs, a changed or
differently cased GLB output, and any `FindBlenderCandidateImages` entry with no
matching recorded dependency force conversion before any clean return.

`ExportBlenderScene` runs under `RunExport`'s active `ScopedInputPins`, pinning
the source, script, and `FindBlenderCandidateImages` entries (candidate images
and `.obj` `.mtl` files) before launching Blender, passing the canonical source,
staged output, dependency report, and trailing `mpInputDirectories` input roots
to `ExportBlenderScene.py` (which resolves the source and input roots before
discovery, validation, and import), staging outputs under `GetStagingDirectory`,
validating every reported dependency as a canonical in-root path before pinning,
and reconverting in a bounded loop (`kiMaxBlenderDiscoveryPasses`) if Blender
reports any dependency not already pinned before launch so the published GLB
comes solely from pinned inputs. After rechecking inputs and validating the
stage, it publishes through `PublishFileIfChanged` and pins and verifies the
published GLB (clean hits pin and verify the existing GLB against the proof in
`ExportScene::Export`). Process or validation failure preserves the previous GLB
and fails that scene through the existing aggregate, preventing scene pack
publication while unrelated exports continue. Later scene packing failure does
not invalidate a successful conversion, so repairs can reuse it. Replacing the
GLB invalidates `.PreExport`, forcing normal pre-export from the newly published
GLB.

`GltfSceneDecoder` owns glTF/GLB loading and decoding into `SceneExportData`,
which owns the consumed image, texture-slot, mesh, material, skeleton and
animation values without references into the source model. `ExportScene` owns
optimization, intermediate/chunk writes, and cache/publication behavior. Scene
images contain byte channels; the glTF decoder normalizes unsigned-short samples
to bytes before transfer. Blender channel packing preserves sRGB color encoding,
source images, and scalar/alpha values. Material decoding preserves RGB emissive
factors, glTF occlusion strength and glTF normal texture scale; formats without
those values keep the neutral defaults. A glTF primitive with no material gets
the glTF 2.0 default material. glTF decoding stays phased: source loading,
canonical skin selection, normalization (which already validates every drawn
vertex), and skeleton and animation decoding precede the ordinary pre-export's
first `Data/` mutation; texture publication and orphan sweeping precede the
pre-export check for a skin without a surviving clip and the remaining
mesh/material checks. Main-only export runs the same first phase, then retains
its own consumed-data predicates and validation order. Blender staging
validation loads the source without decoding export payloads.

`AssimpSceneDecoder` decodes the four exchange formats directly into the same
owned payload, including representable skeletal and node TRS clips. Fidelity
starts at the decoded Assimp scene: importer conversions are accepted, but the
exporter rejects unsupported behavior instead of adding approximations. Morphs,
mesh animation and unsupported material behavior remain rejected, including
nonzero effective Phong specular contribution, wireframe and two-sided
rendering; inactive importer defaults are accepted. PLY alone ignores Assimp's
synthesized sidedness and imports one-sided. Mesh instances retain effective
material splits; omitted materials have concrete defaults.
Missing normals are generated; invalid supplied normals fail. Importer root
corrections precede conversion to engine Z-up/meters; Collada's corrected root
uses meters. Static vertices bake mesh-world transforms,
inverse-transpose normals and determinant-correct winding.

Assimp clips must fit the packed hierarchy, skin and animation capacities.
Animated nodes must decompose into TRS; keys must preserve their timing,
interpolation and reached boundary behavior in the runtime representation.
Animated scale must stay nonzero over the played interval; valid STEP changes
and reflections remain supported. One packed skin requires consistent
inverse-bind matrices for shared bones and at most four normalized nonzero
weights per vertex. Animated exports keep mesh-local vertices, source keys and
inverse binds, with separate unanimated ancestors for basis conversion and
default-pose normalization.

DAE and 3DS UVs flip V exactly once into the engine's top-origin image
convention. PLY UVs pass through unchanged despite its undefined format origin;
STL has no UVs. Absent UV channels stay zero.

Assimp scenes keep a source-only primary fingerprint and record consumed
external dependencies inside the tracked `.PreExport` proof
(`BuildAssimpDependenciesJson` and `ExportScene::Export` own the schema).
`AssimpSceneDecoder` requires `InputFingerprintCache::Pin` before every
auxiliary `mDefault.Open` (catching errors into `mFailedRead` and returning
`nullptr`) and before `stbi_load`. Warm and cold-cache checks read `.PreExport`
without loading Assimp; missing or changed dependencies force pre-export, and a
clean pre-export hit verifies Assimp's opened pinned dependencies match the
validated proof. Failed opens fail the asset even if Assimp would substitute a
default.

The ordinary two-phase export's tracked `.PreExport` proof (`## Shared Pipeline`
owns its versioning and keyed `.pre-export` sidecar binding;
`ExportScene::Export` owns its JSON layout) covers the scene source, external
dependencies, `<scene>.MODEL`, and every matched texture intermediate, so a
deleted, reverted, or edited input or output re-runs pre-export while cold-cache
runs with matching proofs skip it. A clean scene also requires its keyed
`.pre-export` sidecar to match the validated proof so a restored source or
distinct checkout cannot reuse another entry's chunk or outputs.
`ExportScene::CheckDirty` returns dirty immediately when `ExportJob::CheckDirty`
is dirty and checks Blender, `.PreExport`, and `.pre-export` only when the base
check is clean; `ExportScene::Export` determines pre-export freshness directly
under `ScopedInputPins`. Non-Blender glTF/GLB scenes call `RequirePinned` on
every decoded external URI before constructing `GltfSceneDecoder`. Before
`MainExport`, the scene pins and verifies exact filename and hash for
`<scene>.MODEL` and every `IsSceneTextureIntermediate` sibling against the
expected hashes and sibling set through `UpdateCacheMetadata()` and `.meta`
commit. The main phase writes scene metadata and optional animation data.
Pre-export also removes orphaned scene texture intermediates so recursive
texture discovery cannot ship stale assets. Generated assets are referenced by
relative-path CRC. An export-only glTF scene's dirty check covers the source
plus every external file it references, so editing a referenced texture or
buffer re-runs pre-export; a reference the scene names but disk does not have
keeps the scene dirty, leaving that failure to the per-asset export rather than
aborting the whole run. Dependency enumeration parses text glTF JSON or the
bounded first JSON chunk of a GLB without loading binary buffers or decoding
images. Invalid GLB framing contributes no dependencies and leaves failure to
the export-time loader. The source fingerprint covers embedded bytes.

Scene texture pre-export deduplicates attempts by source and output format. Each
attempt stages under `GetStagingDirectory`; all attempts finish before
publishing via `PublishFileIfChanged`, and `WriteModelFile` stages into the same
cache directory. `<scene>.PreExport` is removed lazily immediately before the
first actual `Data/` mutation (changed/missing texture, orphaned texture
removal, or changed/missing `.MODEL`) and is omitted from `CleanupOnFailure()`.
Keep cleanup ownership separate for stages from this attempt and actually
changed final paths published by it, because a failure during encoding or
publication must not classify one kind of path as the other.

A scene pack supports one node-referenced skin, and a scene whose nodes
reference more than one skin is rejected. A glTF primitive is skinned when its
node references a skin and it has `JOINTS_0`. An exported skinned primitive is
rejected when it has `JOINTS_1`, when a vertex's packed weights do not sum to 1
within `kfWeightSumTolerance` (so missing `WEIGHTS_0` is rejected too), or when
a weighted joint index is at or above that skin's full joint count; a
zero-weight slot's joint index is not checked. CPU and GPU consumers must skip
zero-weight slots before dereferencing their unused joint indices.

A glTF animation is rejected when its clip name does not fit
`AnimationClip::kiMaxNameLength` with its terminator, which Assimp clips must
also meet, or when a channel's path is not translation, rotation, or scale.
Every glTF error and warning that names a node uses the source file's node
index, and a child, scene root, joint, skin skeleton, or channel target that
names no node in the file fails the export, as does an unset channel target.

Exported default-pose geometry is centered at the origin with its longest
extent spanning -1..1, so game render scales are plain sizes. For glTF,
`GltfSceneDecoder` inserts one synthetic, unanimated root node
at index 0 holding only a translation and a uniform scale. Every default-scene
root becomes its child and every node reference shifts by one, so an exported
skeleton's node index is the source index plus one. Static exports bake node 0
into their vertices; skeleton exports ship it as the hierarchy root and keep
vertices mesh-local and inverse-bind matrices and keyframes as authored, and
their `.MODEL` also carries, after the vertices, each vertex's default-pose
position, which the model chunk does not pack. Bounds cover only drawn vertices
at their runtime default-pose positions; no drawn vertex, non-finite bounds, or
a zero extent fails the export. A glTF primitive whose material is `BLEND` with
base color alpha 0, or an Assimp mesh whose material's base color alpha times
opacity is 0, is not exported, so it sizes neither the bounds nor the outline.
On the Assimp path such a mesh's bones also do not make the scene a skeleton
export; on the glTF path any skin still selects one. A skin whose joints lie
outside the default scene does not inherit node 0, so its geometry exports
un-normalized.

When multiple mesh nodes reuse one source material, or primitives under one
material differ in deformation mode (skinned versus not), preserve distinct
material entries while retaining the source material index used for texture
lookup, so no draw mixes deformation modes.

Vertex colors are not part of the packed model format. Scene export warns with
source path and primitive identity when `COLOR_0` is present and ignores that
attribute without modifying the source.

`BuildVertices` packs a glTF primitive's `TANGENT` into
`ModelVertex::f4Tangent`, whose comment owns the encoding. A static export bakes
the direction with the mesh-world matrix, and `f3Normal` is packed normalized.
A non-finite `POSITION`, `NORMAL`, `TANGENT`, or packed `TEXCOORD_n` component,
a non-finite `WEIGHTS_0` component on a primitive with `JOINTS_0`, or a
non-finite inverse-bind matrix component `LoadSkeletonData` reads fails the
export, as do a sparse accessor anywhere in a glTF file, even one nothing reads,
morph targets on an exported glTF primitive, and an attribute `BuildVertices`
reads whose accessor component count differs from the attribute's or whose
element count differs from `POSITION`'s. Every Assimp scene decodes no tangents,
and `ExportBlenderScene.py` exports none, so an authored scene has none. For
both decoders, `ExportScene::GenerateTangents` then fills every all-zero tangent
of a material with a normal texture, from the UV set the model shader's `getUV`
selects for that texture, with `w` set so the bitangent runs along -V of those
UVs, the glTF normal map convention, and never changes an authored tangent. Any
other vertex without `TANGENT` packs none. The
[model shaders](../../../Engine/Data/Shaders/Model/AGENTS.md#architecture-notes)
own what the frame does with a tangent and with none.

## Model Alignment

`ExportModel` owns optional adjacent `<source-filename>.model.json` metadata:
remove only the generated final `.MODEL` extension before appending
`.model.json`, so `scene.gltf.MODEL` uses `scene.gltf.model.json`.
Present metadata requires the integer `version` `common::ReadModelMetadata`
accepts, complete `rotationDegrees`, `scale`, and `offset` arrays, each with
exactly three numeric components that fit finite floats, a boolean
`navigationObstacle`, and a `hardpoints` array, possibly empty, of objects;
every scale component must remain strictly positive after conversion. Each
hardpoint requires a string `kind`, exactly `missileTube` or
`fighterLaunchBay`, and `position` and `direction` arrays under the same
three-component rule, both in pre-alignment rest model coordinates (the space of
`offset`). Other keys are ignored; `direction` must have nonzero length, which
is its whole contract: ModelViewer writes unit vectors and the reader stores the
value without normalizing it. Invalid present metadata fails through the export
aggregate; absence alone supplies zero rotation and offset with unit scale, a
false navigation obstacle tag and no hardpoints.
`common::ReadModelMetadata` (`Common/ModelMetadata.h`) is the one reader and
validator, shared with ModelViewer authoring. The sidecar's `hitbox` key, which
`ReadModelMetadata` and model export never read, has its own reader,
`common::ReadModelHitboxCornerCount`, which owns its accepted values and is
called only by the hit-shape job and ModelViewer.

Export converts degrees to radians once and stores rotation, scale, and offset
separately in `ModelHeader`, leaving geometry and animation unchanged.
`common::GetModelAlignment` owns the complete matrix
`(offset translation * authored XYZ scale) * XYZ pre-rotation` in exported model
coordinates, with rotation ordered X, then Y, then Z. Apply it once in the
hull and hardpoint bakes, ModelViewer and game rendering; metadata alone sets
static model scale after source normalization. Dynamic render transforms and
independent gameplay dimensions remain consumer-owned.

Every model chunk appends a `common::ModelOutline` section: the top-down convex
hull and z range of the default-pose vertex positions after alignment, and the
navigation obstacle tag. A hull vertex count, non-finite aligned vertex, or
failed convexity check that `ExportModel::BuildHull` rejects fails the export.

The `HitShape` type (`ExportHitShape`) bakes one `common::ModelHitShape` chunk
per sidecar, after the Model type, so a bad `hitbox` value fails only the
HitShape type. Its fingerprint is the model job's; it throws when this run's
Model discovery (`ExportModel::CheckDirty`) recorded no content key for that
`.MODEL` or a different one, so a hit shape never pairs with a hull from other
input bytes, cache hits included. Every sidecar re-reads and aligns its sibling
`.MODEL` through the same static `ExportModel` helpers and bakes
`common::kiModelTargetPointMaximum` target points on its aligned top-down
triangles in the default pose. `"sphere"` bakes no vertices; a count N also
bakes from those triangles a hit shape of at most N corners that may extend past
the hull; `ExportHitShape::Export` owns how it bakes both. A model with no
top-down triangle of positive area, a count the outward reduction cannot reach,
or top-down pieces the bake cannot join, fails the HitShape type, as does a hit
shape that crosses or touches itself or is not counter-clockwise. The game and
ModelViewer find a model's hit shape through `common::HitShapeCrc` and derive
its runtime level from the count. The bakes own these value checks, so runtime
readers check only memory safety and the count range.

The generated model header writes each model's hull reach, the largest
horizontal origin distance over its hull vertices, and hull bottom, its lowest
z, beside its CRC (`ExportModel::HullReach`, `HullBottom`). Both read the
chunk's `ModelOutline`, so a cached model job yields them too; consumers use
them as gameplay dimensions.

Hardpoints pack into separate missile tube then fighter launch bay sections
after the outline, each counted by the model header. Both sections use packed
float3 position/direction pairs without kind tags, preserving each kind's
relative order in the authored list; authored order breaks nearest-tube ties.
Positions receive the complete alignment; directions receive its scale and
rotation without translation or normalization. Non-finite aligned vectors or
a zero aligned direction fail export. Retain XYZ until consumers apply their
gameplay projection. A zero count emits no records. The outline and both
sections stay outside the GPU payload size; their shared offsets live in
`ModelHeader`.

The model job fingerprints both `.MODEL` content and metadata content or
explicit absence, so metadata addition, editing, or removal dirties model
packing without forcing scene pre-export. When `.model.json` exists,
`ExportModel::Export` calls `RequirePinned` before `common::ReadModelMetadata`;
`ExportHitShape::Export` pins each file before reading it. Runtime admission
follows [Packed Assets](../../../Engine/Source/File/AGENTS.md#packed-assets).

## Cubemap Pre-pass

Irradiance and prefiltered cubemaps are generated before ordinary export jobs.
Each half-float intermediate has a tracked `<output>.IblExport` proof beside it
(`## Shared Pipeline`; `GetCubemapSourceProof` owns the source proof schema, and
`IsOutputCurrent` checks output freshness and rejects pending markers or
filename-casing mismatches). Dirty passes guard convolution with
`ScopedInputPins`, re-resolve faces and recheck source fingerprints after
filtering, stage under `GetStagingDirectory`, publish through
`PublishFileIfChanged` after marking `<output>.IblExport` pending so an
interrupted write stays owned yet stale, pin and verify the published file, and
commit the final proof via `ExportJob::WriteMarkerFile`. A pass contains each
input's failure, reports one aggregate diagnostic, and returns failure without
aborting the run, so the other pass and all later work still run.
`RunIblCubemapPass` collects `<output>.IblExport` paths through
`DiscoverCubemapSources` during its single input-root walk before planning and
passes them to `ReconcileIblOutputs` after export. `ReconcileIblOutputs` builds
one set of planned on-disk paths resolved via `TryGetOnDiskFilename` and checks
each discovered pair's resolved output and proof paths against it, so matching
either resolved on-disk path (output or proof) protects the pair. Matching
resolved on-disk paths preserves planned outputs and proofs across case-only
renames on both passing and partial-failure passes while continuing, when
reconciliation succeeds, to remove unrelated orphans, distinct hard links, and
stale entries in case-sensitive directories. A pass whose discovery or planning
fails skips reconciliation, and a non-missing OS lookup error fails closed
through the pass failure aggregate, aborting remaining orphan removal for that
pass. A tracked `<output>.IblExport` proof (complete or pending) is the sole
proof of ownership, so a pass never removes another producer's files.
Prefiltered radiance is ordered by face first, then by mip level within each
face, to match runtime upload order. The resulting half-float intermediates are
consumed through texture raw routing.

Raw and IBL exports select the same faces from a six-face directory
(`ExportTexture::ProcessLiveCubemap` owns precedence). Both irradiance and
prefiltered passes run CPU-only without OpenCL. `LoadCubemapSourceImage` returns
linear light for every source, decoding a directory's RGB from sRGB and
preserving alpha. A duplicate derived output key fails the conflicting inputs
and preserves the existing output.

## Shader Dependencies

Every shader `#include` must target a `.h` file under one of the two input
roots' `Shaders` directories, and `ResolveShaderInclude` enforces
`RequirePinned` on each resolved header before reading it. This contract and
`/glsl-review` own that rule; DataPacker writes no dependency sidecar.

`ExportShader::GetInputFingerprint` hashes the source shader's input-root index
and source hash together with each regular `.h` file's input-root index, UTF-8
generic relative path, and content hash across both input roots' `Shaders`
directories — sorted and without absolute worktree paths — into a fixed-size
SHA-256 digest. `ExportJob::CheckDirty` compares that fingerprint alone: any
`.h` edit, addition, deletion, rename, or cross-root move — or moving a shader
between input roots — changes the fingerprint and content key, recompiling
shaders when no valid cached entry exists for that key and reusing valid
matching cached chunks when returning to an earlier state (pack republication
follows `DataPacker/Source/AGENTS.md` `## Design Patterns`). Vulkan SDK
header-version changes still invalidate shader chunks
(`ExportShader::kiVersion`).

`glslangValidator` and `spirv-opt` invocations must not narrow Unicode paths
through the ANSI code page (`ExportShader::PreprocessShader` holds the reason).

## Audio Policy

Audio export accepts only 16-bit PCM and 32-bit float `.wav` sources; anything
else asserts, so a 24-bit WAV cannot simply be dropped into the asset tree.
Output is interleaved PCM at `audiorepair::kiAudioExportSampleRate`, matching
the runtime mastering rate — `AudioRepair.h` owns that rate constant, kept in
lockstep with the engine's mastering voice, plus every repair policy toggle. The
16-bit decode divisor and
the rounded output conversion are a matched pair that makes a defect-free 16-bit
file round-trip bit-exactly; change them together or not at all. Repairs operate
only on packed output and run before resampling; source files are never
modified. `_loop` filename stems use seam validation instead of edge fades, and
a `Music` path component limits repair to safe transformations. Policy,
repair-order, or export-rate changes require an `ExportAudio` version bump.

## See Also

- `Island/AGENTS.md` - Gaea route caches, split lifecycle, and island payloads
- `Texture/AGENTS.md` - texture intermediates, encoding, and chunk formats
- `../../../Common/AGENTS.md` - shared chunk and serialization contracts
