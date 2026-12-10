
#if defined(ENABLE_DEBUG_PRINTF_EXT)
	#define ENABLE_VULKAN_DEBUG_LAYERS
#endif

#if defined(BT_ENGINE)

#pragma once

#define CONSTEXPR inline constexpr
#define INLINE inline
#define INIT {}
#define STD std::

#if defined(ENABLE_DEBUG_PRINTF_EXT)
inline constexpr bool kbDebugPrintf = true;
#else
inline constexpr bool kbDebugPrintf = false;
#endif

#if defined(ENABLE_SHADER_REALTIME_CLOCK_EXT)
inline constexpr bool kbShaderRealtimeClock = true;
#else
inline constexpr bool kbShaderRealtimeClock = false;
#endif

namespace shaders
{

#if defined(BT_CLIENT)
inline constexpr VkFormat kVkFormatElevation = VK_FORMAT_R16_SFLOAT;
inline constexpr VkFormat kVkFormatTerrainElevationSdf = VK_FORMAT_R16G16_SFLOAT;
inline constexpr VkFormat kVkFormatTerrainElevationComposite = VK_FORMAT_R16G16B16A16_SFLOAT;

inline constexpr VkFormat kVkFormatLighting = VK_FORMAT_R16G16B16A16_SFLOAT;

inline constexpr VkFormat kVkFormatSmoke = VK_FORMAT_R16_SFLOAT;
inline constexpr VkFormat kVkFormatWind = VK_FORMAT_R16G16_SFLOAT;
inline constexpr VkFormat kVkFormatShadow = VK_FORMAT_R16_UNORM;
inline constexpr VkFormat kVkFormatObjectShadows = VK_FORMAT_R16G16_SFLOAT; // R = all models, G = above-base models
inline constexpr VkFormat kVkFormatCombine = VK_FORMAT_R8G8B8A8_UNORM;
inline constexpr VkFormat kVkFormatWaterDisplacement = VK_FORMAT_R16G16B16A16_SFLOAT;
inline constexpr VkFormat kVkFormatWaterFftComplex = VK_FORMAT_R32G32B32A32_SFLOAT;
inline constexpr VkFormat kVkFormatWaterFftOutput = VK_FORMAT_R16G16B16A16_SFLOAT;
inline constexpr VkFormat kVkFormatWaterFoam = VK_FORMAT_R16_SFLOAT;
#endif

struct vec2 : public XMFLOAT2
{
};

struct vec3 : public XMFLOAT3
{
};

struct vec4 : public XMFLOAT4
{
	vec4() = default;

	constexpr vec4(float fX, float fY, float fZ, float fW)
	: XMFLOAT4(fX, fY, fZ, fW)
	{
	}

	constexpr vec4(const XMFLOAT4& rOther)
	{
		x = rOther.x;
		y = rOther.y;
		z = rOther.z;
		w = rOther.w;
	}
};

struct ivec4
{
	int32_t x = 0, y = 0, z = 0, w = 0;
};

struct uvec4
{
	uint32_t x = 0, y = 0, z = 0, w = 0;
};

#else

#extension GL_ARB_separate_shader_objects : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
#extension GL_EXT_scalar_block_layout : require
layout(scalar) uniform;
#if defined(ENABLE_DEBUG_PRINTF_EXT)
	#extension GL_EXT_debug_printf : require
#endif
#if defined(ENABLE_SHADER_REALTIME_CLOCK_EXT)
	#extension GL_EXT_shader_realtime_clock : require
#endif

#define UINT_MAX 0xFFFFFFFF
#define INT_MAX 2147483647
#define CONSTEXPR const
#define INLINE
#define INIT
#define STD

struct VkDrawIndexedIndirectCommand
{
	uint32_t indexCount;
	uint32_t instanceCount;
	uint32_t firstIndex;
	int32_t vertexOffset;
	uint32_t firstInstance;
};

struct VkDispatchIndirectCommand
{
	uint32_t x;
	uint32_t y;
	uint32_t z; 
};

#endif // BT_ENGINE

CONSTEXPR float kfPi = 3.141592654f;
CONSTEXPR float kfEpsilon = 1.0e-6f;

// Global Set-0 descriptor binding numbers are shared by C++ descriptor writes and shader layout qualifiers; keep
// both sides in lockstep.
CONSTEXPR int kiGlobalBindingGlobalUniform = 0;
CONSTEXPR int kiGlobalBindingMainUniform = 1;
CONSTEXPR int kiGlobalBindingSamplerRepeat = 3;
CONSTEXPR int kiGlobalBindingBindlessTextures = 4;
CONSTEXPR int kiGlobalBindingSamplerClamp = 12;

// Per-pipeline (Set 1) descriptor binding numbers, shared by C++ and GLSL like the Set-0 block above.
CONSTEXPR int kiFlipbookRenderBindingParticles = 2;
CONSTEXPR int kiFlipbookRenderBindingSmoke = 3;
CONSTEXPR int kiFlipbookRenderBindingElevation = 4;
CONSTEXPR int kiFlipbookRenderBindingTextures = 5;
CONSTEXPR int kiExplosionFlipbookCount = 5;
CONSTEXPR int kiVisibleLightBindingElevation = 5;
CONSTEXPR int kiWaterFoamBindingSpawnNoise = 6;
CONSTEXPR int kiWaterBindingDisplacement = 13;
CONSTEXPR int kiWaterBindingDisplacementNormal = 14;
CONSTEXPR int kiWaterBindingFoam = 15;
CONSTEXPR int kiWaterBindingFoamColor = 16;
CONSTEXPR int kiWaterFoamTextureCount = 8;
// Sizes MainLayout's water skybox one ring sample offsets; gWaterSkyboxOneSampleCount's largest value is this plus one (the center
// sample).
CONSTEXPR int kiMaxWaterSkyboxOneSampleOffsets = 8;
CONSTEXPR int kiWaterBindingFoamBreakup = 17;
CONSTEXPR int kiWaterBindingFftDisplacement = 18;
CONSTEXPR int kiWaterBindingFftDerivatives = 19;
CONSTEXPR int kiWaterFoamBreakupTextureCount = 3;
CONSTEXPR int kiWaterBeachNoiseWrapPeriod = 256;
// Beach wave component wavenumbers relative to the shoaling base wavenumber; One is the shortest component, and
// ComputeBeachShoalingBounds gates on Four, the longest.
CONSTEXPR float kfWaterBeachWavenumberRatioOne = 1.0f;
CONSTEXPR float kfWaterBeachWavenumberRatioTwo = 0.83f;
CONSTEXPR float kfWaterBeachWavenumberRatioThree = 0.67f;
CONSTEXPR float kfWaterBeachWavenumberRatioFour = 0.54f;
#if defined(BT_ENGINE)
static_assert((kiWaterBeachNoiseWrapPeriod & (kiWaterBeachNoiseWrapPeriod - 1)) == 0);
static_assert(kfWaterBeachWavenumberRatioOne == 1.0f && kfWaterBeachWavenumberRatioTwo < kfWaterBeachWavenumberRatioOne && kfWaterBeachWavenumberRatioThree < kfWaterBeachWavenumberRatioTwo && kfWaterBeachWavenumberRatioFour < kfWaterBeachWavenumberRatioThree && kfWaterBeachWavenumberRatioFour > 0.0f);
#endif
CONSTEXPR int kiWaterFftMaxSize = 256;
CONSTEXPR int kiWaterFftCascadeCount = 3;
CONSTEXPR int kiWaterFftSpectrumBindingH0 = 2;
CONSTEXPR int kiWaterFftTimeStepBindingH0 = 2;
CONSTEXPR int kiWaterFftTimeStepBindingScratchA0 = 3;
CONSTEXPR int kiWaterFftTimeStepBindingScratchA1 = 4;
CONSTEXPR int kiWaterFftInverseBindingScratchA0 = 0;
CONSTEXPR int kiWaterFftInverseBindingScratchA1 = 1;
CONSTEXPR int kiWaterFftInverseBindingScratchB0 = 2;
CONSTEXPR int kiWaterFftInverseBindingScratchB1 = 3;
CONSTEXPR int kiWaterFftMergeBindingScratchA0 = 2;
CONSTEXPR int kiWaterFftMergeBindingScratchA1 = 3;
CONSTEXPR int kiWaterFftMergeBindingDisplacement = 4;
CONSTEXPR int kiWaterFftMergeBindingDerivatives = 5;
CONSTEXPR int kiModelBindingIrradiance = 5;
CONSTEXPR int kiModelBindingPrefiltered = 6;
CONSTEXPR int kiModelBindingBrdfLookupTable = 7;
CONSTEXPR int kiModelBindingMaterials = 8;
CONSTEXPR int kiModelBindingLighting = 9;
CONSTEXPR int kiModelBindingShadow = 10;
CONSTEXPR int kiModelBindingSmoke = 11;
CONSTEXPR int kiModelBindingObjectShadows = 12;
CONSTEXPR int kiModelBindingMeshData = 15;
CONSTEXPR int kiModelBindingJointMatrix = 16;
CONSTEXPR int kiTerrainBindingAmbientLighting = 12;
CONSTEXPR int kiTerrainBindingOwnHeightmap = 21;

CONSTEXPR uint32_t kuiTerrainPatchBlendRockBit = 1u << 0u;
CONSTEXPR uint32_t kuiTerrainPatchBlendBeachBit = 1u << 1u;
CONSTEXPR uint32_t kuiTerrainPatchBlendGrassBit = 1u << 2u;
CONSTEXPR uint32_t kuiTerrainPatchBlendSoilBit = 1u << 3u;
CONSTEXPR uint32_t kuiTerrainPatchBlendMacroBreakupBit = 1u << 4u;

// Push-constant selectors for record-once command buffers. The area selector (f4Pipeline.x) picks the projection area of
// the quad and hex-shield shaders, which reach the lighting area through their fallthrough branch rather than a
// comparison. The model rendering mode (f4Pipeline.y) picks the model projection.
CONSTEXPR int kiAreaSelectorVisible = 0;
CONSTEXPR int kiAreaSelectorShadow = 1;
CONSTEXPR int kiAreaSelectorSmoke = 2;
CONSTEXPR int kiAreaSelectorLighting = 3;
CONSTEXPR int kiModelRenderingModeCamera = 0;
CONSTEXPR int kiModelRenderingModeVisibleArea = 1;
CONSTEXPR int kiModelRenderingModeShadow = 2;
CONSTEXPR int kiWaterFftInversePassHorizontal = 0;
CONSTEXPR int kiWaterFftInversePassVertical = 1;

// Water normal map atlas size. Shared by C++ (PipelineManager mppWaterNormalTextures array,
// TextureManager kpWaterNormalCrcs/kpWaterNormalNames tables) and the water shader
// (Water.frag pWaterNormalSamplers[] sampler array).
CONSTEXPR int kiWaterNormalCount = 17;

// Water normal octave size multipliers, each scaling its band's size: the UV scale of each SAMPLE_NORMAL_PRECISE read
// (WaterNormalSampling.h) and, for octave One, its patch lattice frequency (WaterUniforms.cpp). Tenths keep the
// modulo-10 reduced origin's wrap an integral UV shift.
CONSTEXPR float kfWaterNormalOneOctaveOneSizeMultiplier = 0.2f;
CONSTEXPR float kfWaterNormalOneOctaveTwoSizeMultiplier = 1.1f;
CONSTEXPR float kfWaterNormalOneOctaveThreeSizeMultiplier = 2.5f;
CONSTEXPR float kfWaterNormalTwoOctaveOneSizeMultiplier = 0.3f;
CONSTEXPR float kfWaterNormalTwoOctaveTwoSizeMultiplier = 1.2f;
CONSTEXPR float kfWaterNormalTwoOctaveThreeSizeMultiplier = 3.0f;
CONSTEXPR float kfWaterNormalThreeOctaveOneSizeMultiplier = 0.4f;
CONSTEXPR float kfWaterNormalThreeOctaveTwoSizeMultiplier = 1.3f;
CONSTEXPR float kfWaterNormalThreeOctaveThreeSizeMultiplier = 3.5f;

// Island bindless-slot ceiling: shared by C++ and the terrain shaders, it sizes the bindless
// sampler arrays (Terrain.frag / TerrainElevation.frag), their descriptor counts (PipelineManager),
// and the TextureManager render-target pointer vectors.
CONSTEXPR int kiMaxIslands = 128;

CONSTEXPR int kiMaxSpreadPasses = 128;
CONSTEXPR int kiMaxDebugTextures = kiMaxSpreadPasses + 16;

CONSTEXPR int kiDebugTextureFormatFloat16LightingDirectional = 0;
CONSTEXPR int kiDebugTextureFormatUnormLightingDirectional = 1;
CONSTEXPR int kiDebugTextureFormatFloat16Linear = 2;
CONSTEXPR int kiDebugTextureFormatFloat16LinearVisibleArea = 3;
CONSTEXPR int kiDebugTextureFormatFloat16DepositDirectionCombined = 4;
CONSTEXPR int kiDebugTextureFormatFloat16SpreadDirectionCombined = 5;
CONSTEXPR int kiDebugTextureFormatRgb = 6;
CONSTEXPR int kiDebugTextureFormatGrayscaleR = 7;
CONSTEXPR int kiDebugTextureFormatTerrainElevation = 8;

CONSTEXPR int kiShadowTextureExecutionSize = 64;

CONSTEXPR int kiShadowBlurRadius = 5;
CONSTEXPR int kiMaxObjectShadowsBlurRadius = 128; // gObjectShadowsBlurRadiusNoon/Sunset slider maximum; sizes the GlobalLayout object-shadow blur half-kernel
CONSTEXPR int kiObjectShadowsBlurStripLength = 64; // ObjectShadowsBlurH/V workgroup size: output texels per strip along the blur axis
#if defined(BT_ENGINE)
// The strip's vec2 tap cache must fit the Vulkan minimum maxComputeSharedMemorySize.
static_assert((kiObjectShadowsBlurStripLength + 2 * kiMaxObjectShadowsBlurRadius) * 8 <= 16'384);
#endif

CONSTEXPR int kiComputeTileSize = 8;
CONSTEXPR int kiOccupancyDilateGroupSize = 256;
CONSTEXPR int kiParticleUpdateGroupSize = 32;

CONSTEXPR float kfAmbient = 0.05f;

CONSTEXPR vec4 kf4MudColor = {99.0f / 255.0f, 75.0f / 255.0f, 53.0f / 255.0f, 0.0f};

struct PushConstantsLayout
{
	vec4 f4Pipeline INIT; // Per-pipeline push payload; .w carries the model material index (read by Model.frag / ModelSkinned.vert)
};

#include "ShaderGlobalLayout.h"

#include "ShaderMainLayout.h"

struct AxisAlignedQuadLayout
{
	vec4 f4VertexRect INIT;
	vec4 f4TextureRect INIT;
	vec4 f4Parameters INIT;
	float fRotation INIT; // radians; 0 = identity (no rotation). Vertex shader rotates corners around quad center.
	uint32_t uiTextureSlot INIT; // per-instance bindless texture-array index; 0 for non-island quads (templates assign at AcquireTextureSlot).
	uint32_t uiColor INIT;
};

struct BillboardLayout
{
	vec4 f4Position INIT;
	float fSize INIT;
	float fTextureIndex INIT;
	float fRotation INIT;
	float fAlpha INIT;
};

struct DebugRenderLayout
{
	vec4 f3x4Transform[3] INIT;
	vec4 f4Color INIT;
};

struct QuadLayout
{
	vec4 pf4VerticesTextureCoordinates[4] INIT;
	vec4 pf4Parameters[4] INIT;
	vec4 f4Parameters INIT;
	uint32_t uiColor INIT;
};

struct VisibleLightQuadLayout
{
	vec4 pf4Vertices[4] INIT;
	vec4 pf4TextureCoordinates[4] INIT;
	uint32_t puiColors[4] INIT;

	float fIntensity INIT;
	float fRotation INIT;

	uint32_t uiTextureIndex INIT;
};

struct PbrMaterialLayout
{
	// The prefix before bindless indices must exactly match MaterialShaderData from f4BaseColorFactor onward
	// PBR material properties per glTF 2.0 metallic-roughness specification
	vec4 f4BaseColorFactor INIT;
	vec3 f3EmissiveFactor INIT;
	float fOcclusionStrength INIT;
	int32_t iColorTextureSet INIT;
	int32_t iPhysicalDescriptorTextureSet INIT;
	int32_t iNormalTextureSet INIT;
	int32_t iOcclusionTextureSet INIT;
	int32_t iEmissiveTextureSet INIT;
	float fMetallicFactor INIT;
	float fRoughnessFactor INIT;
	float fAlphaMask INIT;
	float fAlphaMaskCutoff INIT;
	float fNormalScale INIT;

	// Bindless texture array indices (populated by CrcToIndex() on CPU)
	float fColorTextureIndex INIT;
	float fPhysicalDescriptorTextureIndex INIT;
	float fNormalTextureIndex INIT;
	float fOcclusionTextureIndex INIT;
	float fEmissiveTextureIndex INIT;
};
#if defined(BT_ENGINE)
static_assert(sizeof(PbrMaterialLayout) == 92, "PbrMaterialLayout stride no longer matches the scalar-layout shader buffer");
static_assert(BT_OFFSETOF(PbrMaterialLayout, f3EmissiveFactor) == 16, "PbrMaterialLayout emissive offset no longer matches MaterialShaderData");
static_assert(BT_OFFSETOF(PbrMaterialLayout, fOcclusionStrength) == 28, "PbrMaterialLayout occlusion strength offset no longer matches MaterialShaderData");
static_assert(BT_OFFSETOF(PbrMaterialLayout, fColorTextureIndex) == 72, "PbrMaterialLayout prefix no longer matches the MaterialShaderData upload");
#endif

struct ModelLayout
{
	vec4 f4Position INIT;             // xyz model centre; w unused
	vec4 f3x4Transform[3] INIT;
	vec4 f3x4TransformNormal[3] INIT;
	vec4 f4ColorAdd INIT;
	uint32_t uiMeshDataBase INIT;     // Base index into meshData[] for this object
	uint32_t uiMaterialCount INIT;    // Number of materials (slots in meshData)
	vec2 f2ShadowWorldXRange INIT; // Transformed aligned model-box world-X minimum/maximum relative to the model centre, independent of light.
};

CONSTEXPR int32_t kiHexShieldDirections = 4 * 4;
#if defined(BT_ENGINE)
static_assert((kiHexShieldDirections % 4) == 0);
#endif

struct HexShieldLayout
{
#if defined(BT_ENGINE)
	bool operator==(const HexShieldLayout&) const = default;
#endif

	vec4 f4Position INIT;
	vec4 f3x4Transform[3] INIT;
	vec4 f3x4TransformNormal[3] INIT;
	vec4 f4Color INIT;
	vec4 f4LightingColor INIT;
	vec4 pf4Directions[kiHexShieldDirections] INIT;
	float pfVertexIntensities[kiHexShieldDirections] INIT;
	float pfFragmentIntensities[kiHexShieldDirections] INIT;

	float fLightingIntensity INIT;
	float fSize INIT;
	float fColorMix INIT;
	float fMinimumIntensity INIT;
	float fLightingArea INIT;
};

CONSTEXPR int kiMaxParticlesSpawn = 8 * 1024;
CONSTEXPR int kiMaxParticles = 16 * 1024;

struct ParticleLayout
{
	int32_t iColor INIT;
	int32_t iColorEnd INIT;
	int32_t iCookie INIT;

	float fVelocityDecay INIT;
	float fGravity INIT;
	float fIntensityDecay INIT;

	float fSize INIT;
	float fLength INIT;
	float fVisibleIntensity INIT;
	float fSpawnIntensity INIT;
	float fIntensityPower INIT;

	float fSizeDecay INIT;
	float fRotationDelta INIT;
	float fRotation INIT;
	float fRotationDeltaDecay INIT;

	vec4 f4Position INIT;
	vec4 f4Velocity INIT;
};

struct ParticlesSpawnLayout
{
	int32_t iCount INIT;
	int32_t iReset INIT;
	ParticleLayout pParticles[kiMaxParticlesSpawn] INIT;
};

#define ENABLE_32_BIT_BOOL

struct ParticlesLayout
{
	int32_t iLastCount INIT;
	int32_t iMinFreeIndex INIT;

	float fLastUpdateTime INIT;
	float fDeltaTime INIT;

	ParticleLayout pParticles[kiMaxParticles] INIT;
#if defined(ENABLE_32_BIT_BOOL)
	uint32_t puiAllocated[kiMaxParticles / 32 + 1] INIT;
#else
	uint16_t pbAllocated[kiMaxParticles] INIT;
#endif
};

CONSTEXPR int kiMaxFlipbookParticlesSpawn = 1024;
CONSTEXPR int kiMaxFlipbookParticles = 4096;

struct FlipbookParticleLayout
{
	vec4 f4Position INIT;
	float fSizePercent INIT;
	float fTimePercent INIT;
	float fAge INIT;
	float fRotation INIT;
};
#if defined(BT_ENGINE)
static_assert(sizeof(FlipbookParticleLayout) == 32, "FlipbookParticleLayout stride no longer matches the scalar-layout shader buffer");
#endif

struct FlipbookParticlesSpawnLayout
{
	int32_t iCount INIT;
	int32_t iReset INIT;
	FlipbookParticleLayout pParticles[kiMaxFlipbookParticlesSpawn] INIT;
};

struct FlipbookParticlesLayout
{
	int32_t iLastCount INIT;
	int32_t iMinFreeIndex INIT;

	float fLastUpdateTime INIT;
	float fDeltaTime INIT;

	FlipbookParticleLayout pParticles[kiMaxFlipbookParticles] INIT;
#if defined(ENABLE_32_BIT_BOOL)
	uint32_t puiAllocated[kiMaxFlipbookParticles / 32 + 1] INIT;
#else
	uint16_t pbAllocated[kiMaxFlipbookParticles] INIT;
#endif
};

#if defined(BT_ENGINE)

// NOTE: Uniform buffer structs (GlobalLayout, MainLayout) use scalar layout (no padding requirements)
static_assert(sizeof(GlobalLayout) <= 65'536);

} // namespace shaders

#endif
