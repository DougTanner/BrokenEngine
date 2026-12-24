#pragma once

#include "Math/MathUtils.h"
#include "Flags.h"

namespace common
{

inline constexpr int64_t kiAlignmentBytes = 16;

// Per-array alignment of the appended animation chunk section (distinct from kiAlignmentBytes).
// Single-sourced across the ExportScene animation writer and the AnimationData reader walk.
inline constexpr int64_t kiAnimationSectionAlignment = 4;

// Drives Engine/Source/Graphics/Managers/RenderTargetTextures.cpp main and shadow elevation RTT
// clears and CPU GlobalElevation() open-ocean fallback. Matches Gaea 3's kfGaeaSeaLevelDefault *
// elevationMeters beach offset; DataPacker (BakeRoute.cpp) asserts each island's per-bake sea floor
// matches so divergence is caught at bake time.
inline constexpr float kfSeaBottomMeters = -10.0f;

// Heightmap depth (engine-meters) below which island textures are zeroed out at bake time and
// above which a pixel counts toward the island's valid-area convex polygon. Beach = 0, deeper =
// negative. Shared by DataPacker (texture masking + valid-area hull + map thumbnail alpha) and the engine debug render.
// Folded into IslandBakeContractHash() for island chunk/manifest invalidation; changing it still requires manually
// bumping ExportIsland::kiTextureVersion when re-encoding tracked island BC textures.
inline constexpr float kfUnderwaterMaskThresholdMeters = -2.5f;

// Signed distance-to-shore range (meters) baked into the island heightmap G channel (stored negated
// as -shoreSdf for VK_BLEND_OP_MAX compositing): positive offshore, negative inland.
inline constexpr float kfShoreSdfMaxMeters = 120.0f;
inline constexpr float kfShoreSdfMinInlandMeters = -12.0f;
// Outer border width (meters) over which offshore shore-SDF texels taper toward -kfShoreSdfMaxMeters;
// shared with TerrainElevation.frag so beach waves fade out before the taper band.
inline constexpr float kfShoreDistanceEdgeTaperMeters = 2.0f;

// Edge length in texels of a whole route's top-down map picture; each leaf's thumbnail takes its crop's
// fraction of the full bake on each axis.
inline constexpr int64_t kiIslandThumbnailRouteSize = 256;

inline void AlignOutputStream(std::fstream& rFileStream)
{
	static constexpr char kpcPadding[kiAlignmentBytes] {};
	int64_t iPos = static_cast<int64_t>(rFileStream.tellp());
	ASSERT(iPos >= 0);
	// The padding count is in [0, kiAlignmentBytes) and is zero when the position is aligned.
	int64_t iBytesToAlign = (kiAlignmentBytes - (static_cast<int64_t>(iPos) % kiAlignmentBytes)) % kiAlignmentBytes;
	if (iBytesToAlign > 0)
	{
		rFileStream.write(&kpcPadding[0], iBytesToAlign);
	}
}

struct ChunkLocation
{
	crc_t crc = 0;
	uint64_t uiOffset = 0;
	uint64_t uiSize = 0;
	// Hash of the chunk's stored bytes [uiOffset, uiOffset + uiSize), written by DataPacker. The runtime
	// deliberately never re-hashes payloads to check it — that would slow startup. It exists so the
	// Islands, Model, and HitShape location tables folded into mPackIntegrityToken track island, model, and hit-shape
	// content rather than only names, offsets, and sizes, letting the client/server handshake reject differing data.
	crc_t contentCrc = 0;
};
static_assert(sizeof(ChunkLocation) == 32, "ChunkLocation layout changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkLocation, crc) == 0, "ChunkLocation::crc offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkLocation, uiOffset) == 8, "ChunkLocation::uiOffset offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkLocation, uiSize) == 16, "ChunkLocation::uiSize offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkLocation, contentCrc) == 24, "ChunkLocation::contentCrc offset changed — bump DataHeader::kiVersion");

enum class ChunkFlags : uint64_t
{
	kScene           = 0x00000002,

	kIsland          = 0x00000004,

	kModel           = 0x00000008,
		kSkinned     = 0x00000020,

	kShader          = 0x00000200,
		kCompute     = 0x00000400,
		kFragment    = 0x00000800,
		kVertex      = 0x00001000,

	kTexture         = 0x00002000,
		kCubemap     = 0x00008000,

	kChunkAudio      = 0x00020000,
	kRaw             = 0x00040000,

	kHitShape        = 0x00080000,
};
using ChunkFlags_t = Flags<ChunkFlags>;

struct SceneHeader
{
	static constexpr int64_t kiMaxTextures = 64;
	static constexpr int64_t kiMaxMaterials = 128;

	uint32_t uiTextureCount = 0;
	uint32_t uiMaterialCount = 0;
	bool bHasAnimation = false;
	uint8_t puiPad[3] {};
	uint8_t puiPad2[4] {};  // Explicit: fills the compiler gap that 8-byte-aligns modelCrc to offset 16
	crc_t modelCrc = 0;  // CRC of the .MODEL vertex/index chunk
	// Texture CRCs and index starts are stored in the chunk data payload.

	// Chunk payload layout: [textureCrcs ALIGN16] [indexStarts ALIGN16] [MaterialShaderData ALIGN16] [AnimationData].
	// Single source for the writer (ExportScene.cpp) and readers (ModelPipeline.cpp,
	// AnimationData.cpp) offset math.
	static constexpr int64_t IndexStartsOffset(int64_t iTextureCount)
	{
		return RoundUp<int64_t, kiAlignmentBytes>(iTextureCount * static_cast<int64_t>(sizeof(crc_t)));
	}
	static constexpr int64_t MaterialDataOffset(int64_t iTextureCount, int64_t iMaterialCount)
	{
		return IndexStartsOffset(iTextureCount) + RoundUp<int64_t, kiAlignmentBytes>(iMaterialCount * static_cast<int64_t>(sizeof(uint32_t)));
	}
	// Defined out-of-line below because it references MaterialShaderData's size, whose struct is declared
	// later in this header.
	static constexpr int64_t AnimationSectionOffset(int64_t iTextureCount, int64_t iMaterialCount);
};
static_assert(sizeof(SceneHeader) == 24, "SceneHeader layout changed — bump DataHeader::kiVersion; unless sizeof(ChunkHeader) also changed, bump ExportScene::kiVersion's raw version too (cached chunk headers aren't otherwise re-exported)");
static_assert(BT_OFFSETOF(SceneHeader, modelCrc) == 16, "SceneHeader padding no longer aligns modelCrc to offset 16");

// Compact animation keyframe for STEP/LINEAR interpolation
struct AnimationKeyframe
{
	float fTime = 0.0f;
	XMFLOAT4 f4Value {};       // Translation (xyz,0), Rotation (quat), or Scale (xyz,0)
};
static_assert(sizeof(AnimationKeyframe) == 20, "AnimationKeyframe layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");
static_assert(BT_OFFSETOF(AnimationKeyframe, f4Value) == 4, "AnimationKeyframe padding changed — keyframe stride no longer matches writer/reader");

// Full animation keyframe with tangents for CUBICSPLINE interpolation
struct AnimationKeyframeCubic
{
	float fTime = 0.0f;
	XMFLOAT4 f4Value {};       // Translation (xyz,0), Rotation (quat), or Scale (xyz,0)
	XMFLOAT4 f4InTangent {};   // Incoming tangent
	XMFLOAT4 f4OutTangent {};  // Outgoing tangent
};
static_assert(sizeof(AnimationKeyframeCubic) == 52, "AnimationKeyframeCubic layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");

// Animation channel (one property of one node)
struct AnimationChannel
{
	// The runtime reader (AnimationData) and DataPacker writer (SceneAnimationLoader) share these glTF channel enums.
	static constexpr int64_t kiTargetPathTranslation = 0;
	static constexpr int64_t kiTargetPathRotation    = 1;
	static constexpr int64_t kiTargetPathScale       = 2;
	static constexpr int64_t kiInterpolationStep        = 0;
	static constexpr int64_t kiInterpolationLinear      = 1;
	static constexpr int64_t kiInterpolationCubicSpline = 2;

	uint16_t uiNodeIndex = 0;     // Node index in skeleton.nodes[]
	uint8_t uiTargetPath = 0;     // kiTargetPath* (translation/rotation/scale)
	uint8_t uiInterpolation = 0;  // kiInterpolation* (STEP/LINEAR/CUBICSPLINE)
	uint32_t uiKeyframeStart = 0; // Index into keyframe array
	uint32_t uiKeyframeCount = 0;
};
static_assert(sizeof(AnimationChannel) == 12, "AnimationChannel layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");

struct AnimationClip
{
	static constexpr int64_t kiMaxNameLength = 64;
	char pcName[kiMaxNameLength] {};
	float fDuration = 0.0f;
	uint32_t uiChannelStart = 0;
	uint32_t uiChannelCount = 0;
};
static_assert(sizeof(AnimationClip) == 76, "AnimationClip layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");

// Node in hierarchy (stores all nodes, not just skin joints)
struct ModelNode
{
	int16_t iParentIndex = -1;  // -1 for root (node index, not joint index)
	uint8_t puiPad[2] {};
	XMFLOAT4X4 f4x4BindMatrix {};  // Node matrix property (identity if not present)
	XMFLOAT4 f4BindTranslation {};
	XMFLOAT4 f4BindRotation {};    // Quaternion (x, y, z, w)
	XMFLOAT4 f4BindScale {};
};
static_assert(sizeof(ModelNode) == 116, "ModelNode layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");

// Node hierarchy with skin joint mapping
struct Skeleton
{
	uint16_t uiNodeCount = 0;
	uint16_t uiSkinJointCount = 0;
	// Nodes, skinJointToNode, and inverseBindMatrices are stored in the data stream.
};
static_assert(sizeof(Skeleton) == 4, "Skeleton layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");

enum class MaterialFlags : uint8_t
{
	kSkinned = 0x01,
};
using MaterialFlags_t = Flags<MaterialFlags>;

// Per-material skinning info for glTF models
// Enables runtime mesh world matrix computation: meshWorld = relativeTransform * worldMatrices[iParentNodeIndex]
struct MaterialInfo
{
	int16_t iParentNodeIndex = -1;  // Node index for mesh world matrix computation (-1 = identity mesh world)
	int16_t iOriginalMaterialIndex = -1;  // Source material index; the material's own index when not split
	MaterialFlags_t flags;  // kSkinned: the material deforms by Skeleton::uiSkinJointCount joints
	uint8_t puiPad[3] {};
	XMFLOAT4X4 f4x4RelativeTransform {};  // Identity for skinned meshes, meshWorldBind * inverse(ancestorWorldBind) for non-skinned
};
static_assert(sizeof(MaterialInfo) == 72, "MaterialInfo layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene/ExportModel kiVersion raw versions (sizeof fold catches size changes only)");
static_assert(BT_OFFSETOF(MaterialInfo, flags) == 4, "MaterialInfo padding changed — flags no longer at offset 4");
static_assert(BT_OFFSETOF(MaterialInfo, f4x4RelativeTransform) == 8, "MaterialInfo padding changed — f4x4RelativeTransform no longer at offset 8");

// Per-mesh shader data (small struct without embedded joints)
// Joint matrices are stored in a separate buffer so MeshData stays small and fixed-size
struct MeshData
{
	static constexpr int64_t kiMaxMeshes = 512;  // This constant sets the buffer capacity.
	XMFLOAT4X4 matrix {};                    // Mesh world matrix
	XMFLOAT4 pf4NormalMatrix[3] {};             // Normal matrix: transpose(inverse(mat3(matrix))), stored as 3 vec4s
	uint32_t uiJointCount = 0;               // 0 for non-skinned meshes
	uint32_t uiJointMatrixOffset = 0;        // Index into joint matrix buffer
};
static_assert(MeshData::kiMaxMeshes >= 2 * SceneHeader::kiMaxMaterials, "MeshData::kiMaxMeshes must cover 2x SceneHeader::kiMaxMaterials");
static_assert(sizeof(MeshData) == 120, "MeshData layout changed — update the GLSL MeshData in Shaders/Model/ModelCommon.h to match");
static_assert(BT_OFFSETOF(MeshData, uiJointCount) == 112, "MeshData padding changed — uiJointCount no longer at offset 112");
static_assert(BT_OFFSETOF(MeshData, uiJointMatrixOffset) == 116, "MeshData padding changed — uiJointMatrixOffset no longer at offset 116");

// A joint matrix stores three vec4s (48 bytes); pf4Rows[i].xyz is rotation row i and pf4Rows[i].w is its
// translation component.
struct JointMatrix
{
	XMFLOAT4 pf4Rows[3] {};
};
static_assert(sizeof(JointMatrix) == 48, "JointMatrix layout changed — update the GLSL JointMatrix in Shaders/Model/ModelCommon.h to match");

inline constexpr int64_t kiInitialJointMatrixCapacity = 8'192;  // Room for multiple skinned model instances

struct AnimationHeader
{
	static constexpr int64_t kiMaxAnimations = 64;
	uint32_t uiAnimationCount = 0;
	uint32_t uiChannelCount = 0;
	uint32_t uiKeyframeCount = 0;          // Compact keyframes (STEP/LINEAR)
	uint32_t uiCubicKeyframeCount = 0;
	Skeleton skeleton {};
	// Animations, materialInfos, and trailing data are stored in the data stream.
};
static_assert(sizeof(AnimationHeader) == 20, "AnimationHeader layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");
static_assert(BT_OFFSETOF(AnimationHeader, skeleton) == 16, "AnimationHeader padding changed — embedded Skeleton no longer at offset 16");

struct MaterialShaderData
{
	uint8_t uiColorTextureIndex = 0;
	uint8_t uiPhysicalDescriptorTextureIndex = 0;
	uint8_t uiNormalTextureIndex = 0;
	uint8_t uiOcclusionTextureIndex = 0;
	uint8_t uiEmissiveTextureIndex = 0;
	uint8_t puiPad[3] {};

	// Shader material (must exactly match PbrMaterialLayout in engine)
	// PBR material properties per glTF 2.0 metallic-roughness specification
	XMFLOAT4 f4BaseColorFactor {1.0f, 1.0f, 1.0f, 1.0f};
	XMFLOAT3 f3EmissiveFactor {1.0f, 1.0f, 1.0f};
	float fOcclusionStrength = 1.0f;
	int32_t iColorTextureSet = -1;
	int32_t iPhysicalDescriptorTextureSet = -1;
	int32_t iNormalTextureSet = -1;
	int32_t iOcclusionTextureSet = -1;
	int32_t iEmissiveTextureSet = -1;
	float fMetallicFactor = 1.0f;
	float fRoughnessFactor = 1.0f;
	float fAlphaMask = 0.0f;
	float fAlphaMaskCutoff = 1.0f;
	float fNormalScale = 1.0f;
};
static_assert(sizeof(MaterialShaderData) == 80, "MaterialShaderData layout changed — bump DataHeader::kiVersion and re-check PbrMaterialLayout; same-size layout or semantic changes also bump ExportScene::kiVersion's raw version (sizeof fold catches size changes only)");
static_assert(BT_OFFSETOF(MaterialShaderData, f4BaseColorFactor) == 8, "MaterialShaderData padding changed — PBR factor block no longer at offset 8");
static_assert(BT_OFFSETOF(MaterialShaderData, f3EmissiveFactor) == 24, "MaterialShaderData emissive offset no longer matches PbrMaterialLayout");
static_assert(BT_OFFSETOF(MaterialShaderData, fOcclusionStrength) == 36, "MaterialShaderData occlusion strength offset no longer matches PbrMaterialLayout");

constexpr int64_t SceneHeader::AnimationSectionOffset(int64_t iTextureCount, int64_t iMaterialCount)
{
	return MaterialDataOffset(iTextureCount, iMaterialCount) + RoundUp<int64_t, kiAlignmentBytes>(iMaterialCount * static_cast<int64_t>(sizeof(MaterialShaderData)));
}

struct IslandHeader
{
	common::crc_t ambientOcclusionCrc = 0;
	common::crc_t colorsCrc = 0;
	common::crc_t masksCrc = 0;
	common::crc_t normalsCrc = 0;
	// Anisotropic: each island is auto-cropped at bake time to its land bbox > 1.0 m, expanded to
	// a multiple of 4 * kiElevationDivisor (=16) so BC encoding and 4x elevation downsample stay
	// block-aligned. Width/height meters are derived from the original isotropic widthMeters scaled
	// by cropW/iTexturePixels and cropH/iTexturePixels respectively.
	int32_t iHeightmapWidth = 0;
	int32_t iHeightmapHeight = 0;
	float fWorldFootprintXMeters = 0.0f;
	float fWorldFootprintYMeters = 0.0f;
	float fWorldElevationMeters = 0.0f;
	// Chunk data payload follows the heightmap RG16 halfs (R = elevation, G = -shoreSdf):
	// [float2 positions[iMeshVertexCount]][uint32 indices[iMeshIndexCount]][int32 thumbnail width, height]
	// [RGBA8 thumbnail[width * height]][float2 valid-area hull verts[iValidAreaVertexCount]].
	// The thumbnail is the map picture: straight-alpha Color times AO, row 0 north, alpha the fraction of covered
	// heightmap samples at or above kfUnderwaterMaskThresholdMeters.
	// Mesh Z is omitted — Terrain.vert re-derives world Z from the composite elevation sampler. The
	// valid-area hull is the CCW convex hull (island-local meters, centered) of pixels at or above
	// kfUnderwaterMaskThresholdMeters; consumed by IslandChainPlacement's SAT overlap test on client
	// and server, and by client-only debug render.
	int32_t iMeshVertexCount = 0;
	int32_t iMeshIndexCount = 0;
	int32_t iValidAreaVertexCount = 0;
	// Highest full-precision elevation sample, before half-float quantization.
	float fPeakHeightMeters = 0.0f;
	uint32_t uiPad = 0;
};
static_assert(sizeof(IslandHeader) == 72, "IslandHeader layout changed — bump DataHeader::kiVersion; unless sizeof(ChunkHeader) also changed, bump the raw Version in ExportIsland's constructor too (cached chunk headers aren't otherwise re-exported)");
static_assert(BT_OFFSETOF(IslandHeader, uiPad) == 68, "IslandHeader pad offset changed — bump DataHeader::kiVersion and the raw Version in ExportIsland's constructor");

struct ModelHeader
{
	int64_t iIndexCount = 0;
	int64_t iVertexCount = 0;
	int64_t iStride = 0;
	XMFLOAT3 f3RotationRadians {};
	XMFLOAT3 f3Scale {1.0f, 1.0f, 1.0f};
	XMFLOAT3 f3Offset {};
	uint32_t uiMissileTubeCount = 0;
	uint32_t uiFighterLaunchBayCount = 0;
	uint32_t uiPad = 0;

	// Runtime model chunk layout: [indices ALIGN4] [vertices] [ModelOutline ALIGN16]
	// [PackedModelHardpoint[] missile tubes] [PackedModelHardpoint[] fighter launch bays].
	static constexpr int64_t VerticesOffset(int64_t iIndexCount, int64_t iIndexElementSize)
	{
		return RoundUp<int64_t, 4>(iIndexCount * iIndexElementSize);
	}

	// Appended sections sit past the chunk's iSize, so the GPU upload excludes them. Offsets are relative to chunk data.
	// Single source for the writer (ExportModel.cpp) and the ship hitbox reader.
	static constexpr int64_t OutlineOffset(int64_t iChunkSize)
	{
		return RoundUp<int64_t, kiAlignmentBytes>(iChunkSize);
	}
	static constexpr int64_t MissileTubesOffset(int64_t iChunkSize);
	static constexpr int64_t FighterLaunchBaysOffset(int64_t iChunkSize, uint32_t uiMissileTubeCount);

	// Single source for the `.MODEL` writer/reader (ExportScene/ExportModel) and the runtime index-type
	// recovery (BufferManager) — all three must agree on the same threshold.
	static constexpr bool UsesU16Indices(int64_t iVertexCount)
	{
		return iVertexCount < UINT16_MAX;
	}
};
static_assert(sizeof(ModelHeader) == 72, "ModelHeader layout changed — bump DataHeader::kiVersion; unless sizeof(ChunkHeader) also changed, bump ExportModel::kiVersion's raw version too (cached chunk headers aren't otherwise re-exported)");
static_assert(BT_OFFSETOF(ModelHeader, f3RotationRadians) == 24, "ModelHeader rotation offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(BT_OFFSETOF(ModelHeader, f3Scale) == 36, "ModelHeader scale offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(BT_OFFSETOF(ModelHeader, f3Offset) == 48, "ModelHeader offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(BT_OFFSETOF(ModelHeader, uiMissileTubeCount) == 60, "ModelHeader tube count offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(BT_OFFSETOF(ModelHeader, uiFighterLaunchBayCount) == 64, "ModelHeader fighter count offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(BT_OFFSETOF(ModelHeader, uiPad) == 68, "ModelHeader pad offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");

// A model's runtime hitbox level. The game derives it from the model's ModelHitShape: kSphere for a zero corner count,
// kOutline for any other.
enum class ModelHitboxLevel : uint32_t
{
	kSphere,
	kOutline,
};

inline constexpr int64_t kiModelOutlineVertexMaximum = 128;
inline constexpr int64_t kiModelTargetPointMaximum = 32;

// The top-down CCW convex hull of a model's default-pose vertex positions after its alignment (offset, scale,
// pre-rotation), their z range, and the sidecar's navigation obstacle tag (0 or 1), in aligned model units. DataPacker
// bakes one for every model. The hull encloses the mesh in its default pose.
struct ModelOutline
{
	XMFLOAT2 pf2HullVertices[kiModelOutlineVertexMaximum] {};
	float fMinimumZ = 0.0f;
	float fMaximumZ = 0.0f;
	int32_t iHullVertexCount = 0;
	uint32_t uiNavigationObstacle = 0;
};
static_assert(sizeof(ModelOutline) == 1'040, "ModelOutline layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportModel::kiVersion's raw version (sizeof fold catches size changes only)");

// A model's hit shape, the whole payload of its HitShape chunk, baked by DataPacker from the model's sidecar "hitbox"
// value: no vertices for a sphere, otherwise a CCW polygon of iVertexCount (3 to kiModelOutlineVertexMaximum) corners
// that does not cross itself, built from the model's top-down default-pose silhouette. Every hit shape also carries
// kiModelTargetPointMaximum target points, area-weighted uniform samples of its aligned top-down default-pose
// triangles, so any prefix of them is itself such a sample.
struct ModelHitShape
{
	int32_t iVertexCount = 0;
	XMFLOAT2 pf2Vertices[kiModelOutlineVertexMaximum] {};
	XMFLOAT2 pf2TargetPoints[kiModelTargetPointMaximum] {};
};
static_assert(sizeof(ModelHitShape) == 1'284, "ModelHitShape layout changed — bump DataHeader::kiVersion; same-size reorder also bumps ExportHitShape::kiVersion's raw version (sizeof fold catches size changes only)");
static_assert(BT_OFFSETOF(ModelHitShape, pf2Vertices) == 4, "ModelHitShape padding changed — bump DataHeader::kiVersion and ExportHitShape::kiVersion's raw version");
static_assert(BT_OFFSETOF(ModelHitShape, pf2TargetPoints) == 1'028, "ModelHitShape target point offset changed — bump DataHeader::kiVersion and ExportHitShape::kiVersion's raw version");

// The path CRC of the HitShape chunk baked for a model chunk, from that chunk's packed path: the sidecar path, which is
// the model path with its final ".MODEL" replaced by ".model.json". The game and ModelViewer both find hit shapes here.
inline crc_t HitShapeCrc(std::string_view modelPath)
{
	static constexpr std::string_view kModelExtension = ".MODEL";
	static constexpr std::string_view kSidecarExtension = ".model.json";
	std::string_view stem = modelPath.substr(0, modelPath.size() - kModelExtension.size());
	char pcSidecarPath[MAX_PATH + kSidecarExtension.size()] {};
	std::ranges::copy(stem, pcSidecarPath);
	std::ranges::copy(kSidecarExtension, pcSidecarPath + stem.size());
	return Crc(std::string_view(pcSidecarPath, stem.size() + kSidecarExtension.size()));
}

// Full authored alignment is baked into both vectors; directions exclude offset translation and remain unnormalized.
struct PackedModelHardpoint
{
	XMFLOAT3 f3Position {};
	XMFLOAT3 f3Direction {};
};
static_assert(sizeof(PackedModelHardpoint) == 24, "PackedModelHardpoint layout changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(BT_OFFSETOF(PackedModelHardpoint, f3Position) == 0, "PackedModelHardpoint position offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(BT_OFFSETOF(PackedModelHardpoint, f3Direction) == 12, "PackedModelHardpoint direction offset changed — bump DataHeader::kiVersion and ExportModel::kiVersion's raw version");
static_assert(std::is_trivially_copyable_v<PackedModelHardpoint>);

constexpr int64_t ModelHeader::MissileTubesOffset(int64_t iChunkSize)
{
	return OutlineOffset(iChunkSize) + static_cast<int64_t>(sizeof(ModelOutline));
}

constexpr int64_t ModelHeader::FighterLaunchBaysOffset(int64_t iChunkSize, uint32_t uiMissileTubeCount)
{
	return MissileTubesOffset(iChunkSize) + static_cast<int64_t>(uiMissileTubeCount) * static_cast<int64_t>(sizeof(PackedModelHardpoint));
}

// Complete authored alignment in exported model coordinates: offset, XYZ scale, then XYZ pre-rotation.
inline XMMATRIX GetModelAlignment(const ModelHeader& rModelHeader)
{
	XMMATRIX matPreMove = XMMatrixTranslationFromVector(XMLoadFloat3(&rModelHeader.f3Offset));
	XMMATRIX matScaling = XMMatrixScalingFromVector(XMLoadFloat3(&rModelHeader.f3Scale));
	XMMATRIX matPreRotate = XMMatrixRotationX(rModelHeader.f3RotationRadians.x) * XMMatrixRotationY(rModelHeader.f3RotationRadians.y) * XMMatrixRotationZ(rModelHeader.f3RotationRadians.z);
	return XMMatrixMultiply(XMMatrixMultiply(matPreMove, matScaling), matPreRotate);
}

#if !defined(BT_SERVER)
struct ShaderHeader
{
	static constexpr int64_t kiMaxDescriptorSetLayoutBindings = 32;
	static constexpr int64_t kiMaxVertexInputAttributeDescriptions = 12;
	// First word of every SPIR-V module; asserted by the DataPacker writer and the engine reader
	static constexpr int64_t kiSpirvMagic = 0x07230203;

	int64_t iDescriptorSetLayoutBindings = 0;
	int64_t iVertexInputAttributeDescriptions = 0;
	int64_t iVertexInputStride = 0;
	// Descriptor bindings and vertex attributes are stored in the chunk data payload.

	// Chunk payload layout: [bindings ALIGN16] [setIndices ALIGN16] [attrs ALIGN16] [SPIR-V].
	// Single source for the writer (ExportShader.cpp) and reader (PipelineManager.cpp) offset math.
	static constexpr int64_t BindingsOffset()
	{
		return 0;
	}
	static constexpr int64_t SetIndicesOffset(int64_t iBindingCount)
	{
		return BindingsOffset() + RoundUp<int64_t, kiAlignmentBytes>(iBindingCount * static_cast<int64_t>(sizeof(VkDescriptorSetLayoutBinding)));
	}
	static constexpr int64_t AttributesOffset(int64_t iBindingCount)
	{
		return SetIndicesOffset(iBindingCount) + RoundUp<int64_t, kiAlignmentBytes>(iBindingCount * static_cast<int64_t>(sizeof(uint32_t)));
	}
	static constexpr int64_t SpirvOffset(int64_t iBindingCount, int64_t iAttributeCount)
	{
		return AttributesOffset(iBindingCount) + RoundUp<int64_t, kiAlignmentBytes>(iAttributeCount * static_cast<int64_t>(sizeof(VkVertexInputAttributeDescription)));
	}
};
static_assert(sizeof(ShaderHeader) == 24, "ShaderHeader layout changed — bump DataHeader::kiVersion; unless sizeof(ChunkHeader) also changed, bump ExportShader::kiVersion's raw version too (cached chunk headers aren't otherwise re-exported)");

struct TextureHeader
{
	static constexpr int64_t kiMaxTextureDimension = 16'384;
	static constexpr int64_t kiMaxMipLevels = 15;

	int64_t iTextureWidth = 0;
	int64_t iTextureHeight = 0;
	int64_t iMipLevels = 0;
	VkFormat vkFormat = VK_FORMAT_UNDEFINED;
	uint32_t uiArrayLayers = 1;

	static constexpr bool AreDimensionsValid(int64_t iWidth, int64_t iHeight, int64_t iMipLevels)
	{
		return iWidth > 0 && iHeight > 0 && iMipLevels > 0 && iWidth <= kiMaxTextureDimension && iHeight <= kiMaxTextureDimension && iMipLevels <= kiMaxMipLevels;
	}
};
static_assert(sizeof(TextureHeader) == 32, "TextureHeader layout changed — bump DataHeader::kiVersion; unless sizeof(ChunkHeader) also changed, bump ExportTexture::kiVersion's raw version too (cached chunk headers aren't otherwise re-exported)");
static_assert(BT_OFFSETOF(TextureHeader, uiArrayLayers) == 28, "TextureHeader::uiArrayLayers offset changed — bump DataHeader::kiVersion and ExportTexture::kiVersion's raw version");

// Callers supply positive dimensions whose byte-size calculation fits int64_t; runtime dimensions come from
// Vulkan-bounded extents.
inline int64_t SizeInBytes(VkFormat vkFormat, int64_t iWidth, int64_t iHeight)
{
	int64_t iPixels = iWidth * iHeight;
	switch (vkFormat)
	{
		// BC formats use 4x4 blocks; rounding dimensions up to block size reports the true on-disk size
		// for sub-block mips.
		case VK_FORMAT_BC4_UNORM_BLOCK:
			return ((iWidth + 3) / 4) * ((iHeight + 3) / 4) * 8;

		case VK_FORMAT_BC5_UNORM_BLOCK:
		case VK_FORMAT_BC7_UNORM_BLOCK:
		case VK_FORMAT_BC7_SRGB_BLOCK:
			return ((iWidth + 3) / 4) * ((iHeight + 3) / 4) * 16;

		case VK_FORMAT_R8_UNORM:
			return iPixels;

		case VK_FORMAT_R8G8_UNORM:
		case VK_FORMAT_R16_UNORM:
		case VK_FORMAT_R16_SFLOAT:
			return 2 * iPixels;

		case VK_FORMAT_R8G8B8A8_SRGB:
		case VK_FORMAT_R8G8B8A8_UNORM:
		case VK_FORMAT_R16G16_UNORM:
		case VK_FORMAT_R32_SFLOAT:
		case VK_FORMAT_R16G16_SFLOAT:
		case VK_FORMAT_B8G8R8A8_UNORM:
			return 4 * iPixels;

		case VK_FORMAT_R16G16B16A16_SFLOAT:
		case VK_FORMAT_R32G32_SFLOAT:
			return 8 * iPixels;

		default:
			ASSERT(false);
			std::unreachable();
	}
}

// Single source of truth for texture staging / readback / cache size math so the size computation and the data that fills it cannot drift.
inline int64_t ComputeImageByteSize(VkFormat vkFormat, int64_t iWidth, int64_t iHeight, int64_t iMipLevels, int64_t iArrayLayers, int64_t iDepth)
{
	int64_t iTotalSize = 0;
	int64_t iMipWidth = iWidth;
	int64_t iMipHeight = iHeight;
	for (int64_t i = 0; i < iMipLevels; ++i)
	{
		iTotalSize += iArrayLayers * iDepth * SizeInBytes(vkFormat, iMipWidth, iMipHeight);
		iMipWidth = std::max(iMipWidth / 2, 1i64);
		iMipHeight = std::max(iMipHeight / 2, 1i64);
	}
	return iTotalSize;
}
#endif

// Audio format metadata for PCM WAV files
struct AudioHeader
{
	WAVEFORMATEX waveFormat {};
};
// Lowest-severity lock — non-largest union member wrapping a platform struct, so assert against WAVEFORMATEX rather than a byte literal
static_assert(sizeof(AudioHeader) == sizeof(WAVEFORMATEX), "AudioHeader must wrap WAVEFORMATEX with no padding — on layout change bump DataHeader::kiVersion; unless sizeof(ChunkHeader) also changed, bump ExportAudio::kiVersion's raw version too (cached chunk headers aren't otherwise re-exported)");

struct ChunkHeader
{
	static constexpr int64_t kiMagic = 0xDA7AF22E;
	int64_t iMagic = kiMagic;
	
	ChunkFlags_t flags;
	crc_t crc = 0;
	char pcPath[MAX_PATH] {};
	int64_t iSize = 0;
	int64_t iUncompressedSize = 0;

	union
	{
		SceneHeader sceneHeader;
		IslandHeader islandHeader;
		ModelHeader modelHeader;
#if !defined(BT_SERVER)
		ShaderHeader shaderHeader;
		TextureHeader textureHeader;
#endif
		AudioHeader audioHeader;
	};
};
// The engine read path reinterpret_casts mapped pack bytes to ChunkHeader* and copies it by value
// (PackChunks.cpp), so the byte representation must be trivially copyable. The per-union-member
// sizeof asserts above lock the union footprint; growing a largest member also shifts
// sizeof(ChunkHeader) and so auto-bumps DataHeader::kiVersion.
static_assert(std::is_trivially_copyable_v<ChunkHeader>, "ChunkHeader must be trivially copyable for the reinterpret_cast/memcpy read path");
static_assert(BT_OFFSETOF(ChunkHeader, iMagic) == 0, "ChunkHeader::iMagic offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkHeader, flags) == 8, "ChunkHeader::flags offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkHeader, crc) == 16, "ChunkHeader::crc offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkHeader, pcPath) == 24, "ChunkHeader::pcPath offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkHeader, iSize) == 288, "ChunkHeader::iSize offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkHeader, iUncompressedSize) == 296, "ChunkHeader::iUncompressedSize offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(ChunkHeader, sceneHeader) == 304, "ChunkHeader union offset changed — bump DataHeader::kiVersion");

inline constexpr int64_t kiChunkDataOffset = RoundUp<int64_t, kiAlignmentBytes>(static_cast<int64_t>(sizeof(ChunkHeader)));

struct DataHeader
{
	static constexpr int64_t kiMagic = 0xDA7AF11E;
	int64_t iMagic = kiMagic;

	// Changes to sizeof(ChunkHeader) auto-bump this version; other header/payload layout or
	// generated-header edits require manually bumping its constant so every type republishes its header
	// (per-header sizeof/offsetof asserts identify guarded layouts). Audio, Scene, Model, Texture, Raw, and HitShape
	// manifests carry this base version; Islands and Shader fold bake/layout contract hashes via
	// ExpectedIslandManifestVersion() and ExpectedShaderManifestVersion(). Mismatch forces full re-export
	// and engine manifest rejection. Per-job caches are separate: sizeof folds invalidate size changes;
	// same-size layout or semantic changes need the owning job's raw-version bump.
	static constexpr int64_t kiVersion = 75 + sizeof(ChunkHeader);
	int64_t iVersion = kiVersion;

	int64_t iChunkCount = 0;
};
static_assert(sizeof(DataHeader) == 24, "DataHeader layout changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(DataHeader, iMagic) == 0, "DataHeader::iMagic offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(DataHeader, iVersion) == 8, "DataHeader::iVersion offset changed — bump DataHeader::kiVersion");
static_assert(BT_OFFSETOF(DataHeader, iChunkCount) == 16, "DataHeader::iChunkCount offset changed — bump DataHeader::kiVersion");

constexpr crc_t FoldLittleEndianBytes(crc_t uiCrc, uint64_t uiValue, int64_t iByteCount)
{
	for (int64_t i = 0; i < iByteCount; ++i)
	{
		uiCrc = (uiCrc ^ ((uiValue >> (i * 8)) & 0xffui64)) * kCrcMultiplier;
	}
	return uiCrc;
}

constexpr crc_t IslandBakeContractHash(float fIslandScale)
{
	crc_t uiCrc = kCrcSeed;
	uiCrc = FoldLittleEndianBytes(uiCrc, std::bit_cast<uint32_t>(kfSeaBottomMeters), sizeof(uint32_t));
	uiCrc = FoldLittleEndianBytes(uiCrc, std::bit_cast<uint32_t>(fIslandScale), sizeof(uint32_t));
	uiCrc = FoldLittleEndianBytes(uiCrc, std::bit_cast<uint32_t>(kfUnderwaterMaskThresholdMeters), sizeof(uint32_t));
	uiCrc = FoldLittleEndianBytes(uiCrc, std::bit_cast<uint32_t>(kfShoreSdfMaxMeters), sizeof(uint32_t));
	uiCrc = FoldLittleEndianBytes(uiCrc, std::bit_cast<uint32_t>(kfShoreSdfMinInlandMeters), sizeof(uint32_t));
	uiCrc = FoldLittleEndianBytes(uiCrc, std::bit_cast<uint32_t>(kfShoreDistanceEdgeTaperMeters), sizeof(uint32_t));
	uiCrc = FoldLittleEndianBytes(uiCrc, static_cast<uint64_t>(kiIslandThumbnailRouteSize), sizeof(kiIslandThumbnailRouteSize));
	return uiCrc;
}

constexpr int64_t FoldContractVersion(int64_t iBaseVersion, crc_t uiContractHash)
{
	crc_t uiVersion = FoldLittleEndianBytes(uiContractHash, static_cast<uint64_t>(iBaseVersion), sizeof(iBaseVersion));
	// Clear bit 63 so every derived manifest/cache version stays a non-negative int64_t.
	return static_cast<int64_t>(uiVersion & 0x7fff'ffff'ffff'ffffui64);
}

constexpr int64_t ExpectedIslandManifestVersion(float fIslandScale)
{
	return FoldContractVersion(DataHeader::kiVersion, IslandBakeContractHash(fIslandScale));
}

constexpr int64_t ExpectedShaderManifestVersion(crc_t uiShaderGlobalLayoutHash)
{
	return FoldContractVersion(DataHeader::kiVersion, uiShaderGlobalLayoutHash);
}

// Computes common::Crc over LF-normalized text (\r\n and lone \r become \n; all other bytes including any BOM are preserved).
// Mirrors ComputeShaderGlobalLayoutHash in Engine/Platforms/VisualStudio2026/Engine.props.
constexpr crc_t HashLfNormalizedText(std::string_view text)
{
	crc_t uiCrc = kCrcSeed;
	int64_t iSize = static_cast<int64_t>(text.size());
	for (int64_t i = 0; i < iSize; ++i)
	{
		unsigned char uiByte = static_cast<unsigned char>(text[static_cast<size_t>(i)]);
		if (uiByte == '\r')
		{
			if (i + 1 < iSize && static_cast<unsigned char>(text[static_cast<size_t>(i + 1)]) == '\n')
			{
				++i;
			}
			uiByte = '\n';
		}
		uiCrc = (uiCrc ^ uiByte) * kCrcMultiplier;
	}
	return uiCrc;
}

static_assert(HashLfNormalizedText("a\r\nb\rc\n") == Crc("a\nb\nc\n"), "HashLfNormalizedText must normalize CRLF and lone CR to LF");

inline constexpr int64_t kiChunkTableOffset = RoundUp<int64_t, kiAlignmentBytes>(static_cast<int64_t>(sizeof(DataHeader)));

// Reads a manifest's chunk table into rChunkLocations, bounding the header's chunk count by what the file holds
// before allocating. Returns nullptr on success, or the reason the manifest was rejected.
inline const char* ReadManifestChunkTable(const std::filesystem::path& rManifestPath, std::vector<ChunkLocation>& rChunkLocations, int64_t iExpectedVersion = DataHeader::kiVersion)
{
	std::fstream manifestStream(rManifestPath, std::ios::in | std::ios::binary);
	DataHeader dataHeader {};
	manifestStream.read(reinterpret_cast<char*>(&dataHeader), sizeof(dataHeader));
	if (!manifestStream)
	{
		return "manifest header missing or version mismatch";
	}
	if (dataHeader.iMagic != DataHeader::kiMagic)
	{
		return "manifest header missing or version mismatch";
	}
	if (dataHeader.iVersion != iExpectedVersion)
	{
		return "manifest header missing or version mismatch";
	}

	manifestStream.seekg(0, std::ios::end);
	int64_t iManifestSize = static_cast<int64_t>(manifestStream.tellg());
	if (!manifestStream || iManifestSize < kiChunkTableOffset)
	{
		return "manifest chunk-count out of range";
	}
	int64_t iMaximumChunkCount = (iManifestSize - kiChunkTableOffset) / static_cast<int64_t>(sizeof(ChunkLocation));
	if (dataHeader.iChunkCount < 0 || dataHeader.iChunkCount > iMaximumChunkCount)
	{
		return "manifest chunk-count out of range";
	}

	try
	{
		rChunkLocations.resize(static_cast<size_t>(dataHeader.iChunkCount));
	}
	catch (const std::exception&)
	{
		return "manifest chunk table truncated";
	}

	manifestStream.seekg(kiChunkTableOffset, std::ios::beg);
	if (!manifestStream)
	{
		return "manifest chunk table truncated";
	}
	if (dataHeader.iChunkCount == 0)
	{
		return nullptr;
	}

	int64_t iChunkTableBytes = dataHeader.iChunkCount * static_cast<int64_t>(sizeof(ChunkLocation));
	manifestStream.read(reinterpret_cast<char*>(rChunkLocations.data()), static_cast<std::streamsize>(iChunkTableBytes));
	if (!manifestStream)
	{
		return "manifest chunk table truncated";
	}
	return nullptr;
}

struct ModelVertex
{
	XMFLOAT3 f3Pos {};
	XMFLOAT3 f3Normal {};
	XMFLOAT2 f2Uv {};
	XMFLOAT2 f2Uv1 {};
	XMFLOAT2 f2Uv2 {};
	XMFLOAT2 f2Uv3 {};
	XMFLOAT2 f2Uv4 {};
	float fJoint = 0.0f;
	XMFLOAT4 f4Joint0 {};
	XMFLOAT4 f4Weight0 {};
	XMFLOAT4 f4Tangent {}; // xyz unit, or zero with w +-1 where tangent generation found only degenerate triangles; w the glTF bitangent sign; all zero means the vertex carries no tangent
};
// The DataPacker scene loader dedups vertices via meshoptimizer's raw-byte compare
// (meshopt_generateVertexRemap), so this lock proves the layout is padding-free — uninitialized
// padding would otherwise make byte-equal vertices compare unequal and defeat the dedup.
static_assert(sizeof(ModelVertex) == 116, "ModelVertex layout changed — keep it padding-free for the meshoptimizer raw-byte vertex dedup; bump DataHeader::kiVersion; same-size reorder also bumps ExportScene/ExportModel kiVersion raw versions (sizeof fold catches size changes only)");

} // namespace common
