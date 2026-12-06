#pragma once

#if defined(BT_CLIENT)

#include "Data/Texture.h"
#include "RenderTargetTextures.h"
#include "TextureCache.h"
#include "TextureDescriptors.h"

namespace engine
{

enum class TextureManagerFlags : uint8_t
{
	kPendingAcquireBarriers = 1 << 0,
	kAcquireCommandBufferBegun = 1 << 1,
	// Set when a blur is recorded into the acquire command buffer, cleared by EndAcquireCommandBuffer: set f of the blur
	// pipelines holds one blur's bindings, so a second blur in the same acquire command buffer waits for a later frame.
	kBlurRecorded = 1 << 2,
};

class TextureManager : public common::Singleton<TextureManager>
{
public:

	static std::tuple<int64_t, int64_t> DetailTextureSize(float fMultiplier);
	static std::tuple<int64_t, int64_t> ExtraAreaDetailTextureSize(float fMultiplier);
	static std::tuple<int64_t, int64_t> WaterDetailTextureSize(float fMultiplier);

	TextureManager();
	~TextureManager();
	// Starts asynchronous uploads and performs fatal-rethrowing boot waits after Graphics owns this manager.
	void InitializeBootTextures();

	void DestroyScreenDependentResources();
	void CreateScreenDependentResources();

	void DestroySamplers();
	void CreateSamplers();

	VkSampler GetSampler(DescriptorFlags_t flags);

	void ProcessPendingTextures(int64_t iFramebufferIndex);

	// Allocate the per-framebuffer acquire-barrier command pool + buffers (mAcquireVkCommandPool /
	// mAcquireVkCommandBuffers). Shared by the ctor and CreateScreenDependentResources.
	void CreateAcquireCommandBuffers();

	// Create a 1x1 programmatic placeholder Texture. Shared by the seven ctor placeholders (white / white
	// cube / the five island bindless-array anchors); only name/flags/format/layers/view-type/pixel differ.
	void CreatePlaceholderTexture(Texture& rTexture, std::string_view name, VkImageCreateFlags vkImageCreateFlags, VkFormat vkFormat, int64_t iArrayLayers, VkImageViewType vkImageViewType, const std::function<void(std::span<std::byte>, int64_t)>& rPixelWriter);

	// Returns the acquire command buffer of the framebuffer ProcessPendingTextures last named, beginning it on first use
	// since the last EndAcquireCommandBuffer. Work recorded into it precedes that framebuffer's Global submission, or on a
	// world-hidden frame its ImGui submission.
	VkCommandBuffer EnsureAcquireCommandBufferBegun();
	// Ends a begun acquire command buffer and publishes it for the next Global submission, or on a world-hidden frame for its
	// standalone submission; once per frame, after the last recording (Graphics::UpdateFrameResidency after RestorationSweep,
	// and each WaitForTextures pass before its flush).
	void EndAcquireCommandBuffer();
	// The published acquire command buffer awaiting submission, or VK_NULL_HANDLE when none is pending.
	VkCommandBuffer PendingAcquireCommandBuffer() const;

	// Drained context: opens its own all-framebuffer bindless write epoch, so the caller must not hold one.
	void WaitForTextures(std::span<const common::crc_t> crcs);
	void WaitForTextures(std::span<Texture* const> textures);

	// Retirement: staging buffers and images recorded work or descriptors may still use are destroyed only once every
	// framebuffer current at retirement has had its fence waited and its publications applied, or after a device drain.
	void RetireStagingBuffer(std::unique_ptr<StagingBuffer> pStagingBuffer);
	// Moves rTexture's image and view into retirement; rTexture keeps its info and generation with null handles, as Destroy leaves it.
	void RetireImage(Texture& rTexture);
	// Every frame once iFramebuffer's fence has signaled: no retired resource is held by that framebuffer any longer.
	void MarkFramebufferWaited(int64_t iFramebuffer);
	// Every frame after Graphics::UpdateFrameResidency's publication block: destroys the retired resources no framebuffer holds.
	void DestroyUnheldRetiredResources();
	// After a device drain.
	void DestroyAllRetiredResources();

	// Water normal map atlas: ordered alphabetically by stripped display name; index used by Wrapper indices and shader.
	static inline constexpr int64_t kiWaterNormalCount = shaders::kiWaterNormalCount;
	static inline constexpr common::crc_t kpWaterNormalCrcs[]
	{
		data::kTexturesWaterBC50pngCrc,
		data::kTexturesWaterBC53jpgCrc,
		data::kTexturesWaterBC5FoamjpgCrc,
		data::kTexturesWaterBC5FoamBjpgCrc,
		data::kTexturesWaterBC5GreenCalmjpgCrc,
		data::kTexturesWaterBC5GreenSeajpgCrc,
		data::kTexturesWaterBC5GreenSeaBjpgCrc,
		data::kTexturesWaterBC5LakejpgCrc,
		data::kTexturesWaterBC5PondSedimentjpgCrc,
		data::kTexturesWaterBC5PooljpgCrc,
		data::kTexturesWaterBC5SeaDistantjpgCrc,
		data::kTexturesWaterBC5SeaWavesjpgCrc,
		data::kTexturesWaterBC5SeaWavesBjpgCrc,
		data::kTexturesWaterBC5SlimyWaterjpgCrc,
		data::kTexturesWaterBC5SlimyWaterBjpgCrc,
		data::kTexturesWaterBC5StonesAndRipplesjpgCrc,
		data::kTexturesWaterBC5WaterFalljpgCrc,
	};
	static inline constexpr std::string_view kpWaterNormalNames[]
	{
		"0", "3", "Foam", "FoamB", "GreenCalm", "GreenSea", "GreenSeaB", "Lake",
		"PondSediment", "Pool", "SeaDistant", "SeaWaves", "SeaWavesB", "SlimyWater",
		"SlimyWaterB", "StonesAndRipples", "WaterFall",
	};
	static_assert(std::size(kpWaterNormalCrcs) == kiWaterNormalCount);
	static_assert(std::size(kpWaterNormalNames) == kiWaterNormalCount);

	static inline constexpr int64_t kiWaterFoamTextureCount = shaders::kiWaterFoamTextureCount;
	static inline constexpr common::crc_t kpWaterFoamCrcs[]
	{
		data::kTexturesWaterBC7FoamTurbulentBandspngCrc,
		data::kTexturesWaterBC7FoamWindStreakspngCrc,
		data::kTexturesWaterBC7FoamUniformLaceApngCrc,
		data::kTexturesWaterBC7FoamUniformLaceBpngCrc,
		data::kTexturesWaterBC7FoamBrokenWispspngCrc,
		data::kTexturesWaterBC7FoamMultiscaleFrothpngCrc,
		data::kTexturesWaterBC7FoamFineCellularpngCrc,
		data::kTexturesWaterBC7FoamOrganicSpumepngCrc,
	};
	static inline constexpr std::string_view kpWaterFoamNames[]
	{
		"Turbulent Bands", "Wind Streaks", "Uniform Lace A", "Uniform Lace B",
		"Broken Wisps", "Multiscale Froth", "Fine Cellular", "Organic Spume",
	};
	static_assert(std::size(kpWaterFoamCrcs) == kiWaterFoamTextureCount);
	static_assert(std::size(kpWaterFoamNames) == kiWaterFoamTextureCount);

	static inline constexpr int64_t kiWaterFoamBreakupTextureCount = shaders::kiWaterFoamBreakupTextureCount;
	static inline constexpr common::crc_t kpWaterFoamBreakupCrcs[]
	{
		data::kTexturesWaterBC4NoisepngCrc,
		data::kTexturesSmokeBC4tex_glass_0001_MKjpgCrc,
		data::kTexturesSmokeBC4tex_swirl_0002_MKjpgCrc,
	};
	static inline constexpr std::string_view kpWaterFoamBreakupNames[] {"Noise", "Glass", "Swirl"};
	static_assert(std::size(kpWaterFoamBreakupCrcs) == kiWaterFoamBreakupTextureCount);
	static_assert(std::size(kpWaterFoamBreakupNames) == kiWaterFoamBreakupTextureCount);

	static inline constexpr common::crc_t kpTerrainRockCrcs[]
	{
		data::kTexturesTerrainBC7Rock0jpgCrc,
		data::kTexturesTerrainBC7BasaltpngCrc,
		data::kTexturesTerrainBC7GranitepngCrc,
		data::kTexturesTerrainBC7SlatepngCrc,
		data::kTexturesTerrainBC7SedimentarypngCrc,
	};
	static inline constexpr int64_t kiTerrainRockTextureCount = std::ssize(kpTerrainRockCrcs);
	static inline constexpr common::crc_t kpTerrainRockNormalCrcs[]
	{
		data::kTexturesTerrainBC5RockNormal1jpgCrc,
		data::kTexturesTerrainBC5BasaltNormalpngCrc,
		data::kTexturesTerrainBC5GraniteNormalpngCrc,
		data::kTexturesTerrainBC5SlateNormalpngCrc,
		data::kTexturesTerrainBC5SedimentaryNormalpngCrc,
	};
	static inline constexpr std::string_view kpTerrainRockNames[]
	{
		"Rock", "Basalt", "Granite", "Slate", "Sedimentary",
	};
	// UNORM mean RGB per rock albedo so centered modulation in Terrain.frag stays neutral at 1.0 per channel.
	static inline constexpr XMFLOAT3A kpf3TerrainRockMeanColors[]
	{
		{0.41469f, 0.40835f, 0.39890f},
		{0.27684f, 0.28173f, 0.29063f},
		{0.51002f, 0.48608f, 0.45466f},
		{0.29470f, 0.32688f, 0.36167f},
		{0.48500f, 0.41100f, 0.31876f},
	};
	static_assert(std::ssize(kpTerrainRockNormalCrcs) == kiTerrainRockTextureCount);
	static_assert(std::ssize(kpTerrainRockNames) == kiTerrainRockTextureCount);
	static_assert(std::ssize(kpf3TerrainRockMeanColors) == kiTerrainRockTextureCount);

	static inline constexpr common::crc_t kpTerrainBeachCrcs[]
	{
		data::kTexturesTerrainBC7SandpngCrc,
		data::kTexturesTerrainBC7FineSandpngCrc,
		data::kTexturesTerrainBC7CoarsePebblepngCrc,
		data::kTexturesTerrainBC7VolcanicSandpngCrc,
	};
	static inline constexpr int64_t kiTerrainBeachTextureCount = std::ssize(kpTerrainBeachCrcs);
	static inline constexpr common::crc_t kpTerrainBeachNormalCrcs[]
	{
		data::kTexturesTerrainBC5SandNormal0jpgCrc,
		data::kTexturesTerrainBC5FineSandNormalpngCrc,
		data::kTexturesTerrainBC5CoarsePebbleNormalpngCrc,
		data::kTexturesTerrainBC5VolcanicSandNormalpngCrc,
	};
	static inline constexpr std::string_view kpTerrainBeachNames[]
	{
		"Sand", "Fine Sand", "Coarse Pebble", "Volcanic Sand",
	};
	// UNORM Rec.709 mean luminance per beach albedo so centered modulation in Terrain.frag stays neutral.
	static inline constexpr float kpfTerrainBeachMeanLuminances[]
	{
		0.66475f,
		0.63151f,
		0.38267f,
		0.20517f,
	};
	static_assert(std::ssize(kpTerrainBeachNormalCrcs) == kiTerrainBeachTextureCount);
	static_assert(std::ssize(kpTerrainBeachNames) == kiTerrainBeachTextureCount);
	static_assert(std::ssize(kpfTerrainBeachMeanLuminances) == kiTerrainBeachTextureCount);

	static inline constexpr common::crc_t kpTerrainGrassCrcs[]
	{
		data::kTexturesTerrainBC7MeadowGrasspngCrc,
		data::kTexturesTerrainBC7LushGrasspngCrc,
		data::kTexturesTerrainBC7DryGrasspngCrc,
		data::kTexturesTerrainBC7MossCloverpngCrc,
	};
	static inline constexpr int64_t kiTerrainGrassTextureCount = std::ssize(kpTerrainGrassCrcs);
	static inline constexpr common::crc_t kpTerrainGrassNormalCrcs[]
	{
		data::kTexturesTerrainBC5MeadowGrassNormalpngCrc,
		data::kTexturesTerrainBC5LushGrassNormalpngCrc,
		data::kTexturesTerrainBC5DryGrassNormalpngCrc,
		data::kTexturesTerrainBC5MossCloverNormalpngCrc,
	};
	static inline constexpr std::string_view kpTerrainGrassNames[]
	{
		"Meadow Grass", "Lush Grass", "Dry Grass", "Moss Clover",
	};
	// UNORM mean RGB per grass albedo so centered modulation in Terrain.frag stays neutral at 1.0 per channel.
	static inline constexpr XMFLOAT3A kpf3TerrainGrassMeanColors[]
	{
		{0.28557f, 0.40381f, 0.15213f},
		{0.16594f, 0.36211f, 0.12437f},
		{0.51228f, 0.44860f, 0.24030f},
		{0.25187f, 0.40168f, 0.14745f},
	};
	static_assert(std::ssize(kpTerrainGrassNormalCrcs) == kiTerrainGrassTextureCount);
	static_assert(std::ssize(kpTerrainGrassNames) == kiTerrainGrassTextureCount);
	static_assert(std::ssize(kpf3TerrainGrassMeanColors) == kiTerrainGrassTextureCount);

	static inline constexpr common::crc_t kpTerrainSoilCrcs[]
	{
		data::kTexturesTerrainBC7RichLoampngCrc,
		data::kTexturesTerrainBC7ForestFloorpngCrc,
		data::kTexturesTerrainBC7DryEarthpngCrc,
		data::kTexturesTerrainBC7MuddyDirtpngCrc,
	};
	static inline constexpr int64_t kiTerrainSoilTextureCount = std::ssize(kpTerrainSoilCrcs);
	static inline constexpr common::crc_t kpTerrainSoilNormalCrcs[]
	{
		data::kTexturesTerrainBC5RichLoamNormalpngCrc,
		data::kTexturesTerrainBC5ForestFloorNormalpngCrc,
		data::kTexturesTerrainBC5DryEarthNormalpngCrc,
		data::kTexturesTerrainBC5MuddyDirtNormalpngCrc,
	};
	static inline constexpr std::string_view kpTerrainSoilNames[]
	{
		"Rich Loam", "Forest Floor", "Dry Earth", "Muddy Dirt",
	};
	// UNORM mean RGB per soil albedo so centered modulation in Terrain.frag stays neutral at 1.0 per channel.
	static inline constexpr XMFLOAT3A kpf3TerrainSoilMeanColors[]
	{
		{0.24466f, 0.18403f, 0.12753f},
		{0.26281f, 0.19129f, 0.11937f},
		{0.45593f, 0.38282f, 0.28540f},
		{0.23642f, 0.19463f, 0.15817f},
	};
	static_assert(std::ssize(kpTerrainSoilNormalCrcs) == kiTerrainSoilTextureCount);
	static_assert(std::ssize(kpTerrainSoilNames) == kiTerrainSoilTextureCount);
	static_assert(std::ssize(kpf3TerrainSoilMeanColors) == kiTerrainSoilTextureCount);

	// IBL cubemap CRCs (loaded by InitializeBootTextures; referenced by Model and Water pipelines).
	static inline constexpr common::crc_t kIrradianceCrc       = data::kTexturesCKloofendalPuresky_IrradianceR16G16B16A16_SFLOATCrc;
	static inline constexpr common::crc_t kPrefilteredCrc      = data::kTexturesCKloofendalPuresky_PrefilteredR16G16B16A16_SFLOATCrc;
	static inline constexpr common::crc_t kPrefilteredWaterCrc = data::kTexturesCRyfjallet_PrefilteredR16G16B16A16_SFLOATCrc;

	// Non-catalog priority textures preloaded at boot, surrounding the water and terrain texture catalogs below.
	static inline constexpr common::crc_t kpPriorityHead[]
	{
		data::kTexturesWaterDepthLutpngCrc,
	};
	static inline constexpr common::crc_t kpPriorityTail[]
	{
		data::kTexturesTerrainBC5RockNormal2jpgCrc,
		data::kTexturesTerrainBC5RockNormal4jpgCrc,
		data::kTexturesTerrainBC5SandNormal1pngCrc,
		data::kTexturesTerrainBC5SandNormal2pngCrc,
		data::kTexturesBC4Radial2pngCrc,             // WindTrails
		data::kTexturesParticlesBC4Square24pngCrc,   // WindRadials
		data::kTexturesSmokeBC44jpgCrc,              // Puffs
		data::kTexturesCSkyboxCrc,                   // HexShields
	};

	// Priority textures preloaded at boot so chevron switches, the first terrain frame, and the first draw of an
	// effect type, including one that first appears behind the map, never show a placeholder. The water and terrain
	// catalogs are single-sourced from their CRC tables.
	static inline constexpr int64_t kiPriorityTextureCount = std::ssize(kpPriorityHead) + kiWaterFoamTextureCount + kiWaterFoamBreakupTextureCount + kiWaterNormalCount + kiTerrainRockTextureCount + kiTerrainRockTextureCount + kiTerrainBeachTextureCount + kiTerrainBeachTextureCount + kiTerrainGrassTextureCount + kiTerrainGrassTextureCount + kiTerrainSoilTextureCount + kiTerrainSoilTextureCount + std::ssize(kpPriorityTail);
	static inline constexpr std::array<common::crc_t, kiPriorityTextureCount> kPriorityTextures = []() consteval
	{
		std::array<common::crc_t, kiPriorityTextureCount> priorityTextures {};
		auto it = std::ranges::copy(kpPriorityHead, priorityTextures.begin()).out;
		it = std::ranges::copy(kpWaterFoamCrcs, it).out;
		it = std::ranges::copy(kpWaterFoamBreakupCrcs, it).out;
		it = std::ranges::copy(kpWaterNormalCrcs, it).out;
		it = std::ranges::copy(kpTerrainRockCrcs, it).out;
		it = std::ranges::copy(kpTerrainRockNormalCrcs, it).out;
		it = std::ranges::copy(kpTerrainBeachCrcs, it).out;
		it = std::ranges::copy(kpTerrainBeachNormalCrcs, it).out;
		it = std::ranges::copy(kpTerrainGrassCrcs, it).out;
		it = std::ranges::copy(kpTerrainGrassNormalCrcs, it).out;
		it = std::ranges::copy(kpTerrainSoilCrcs, it).out;
		it = std::ranges::copy(kpTerrainSoilNormalCrcs, it).out;
		std::ranges::copy(kpPriorityTail, it);
		return priorityTextures;
	}();

	RenderTargetTextures mRenderTargetTextures;
	TextureCache mTextureCache;
	TextureDescriptors mTextureDescriptors;

	// Sampler storage indexed by SamplerSlot. CreateSamplers builds each slot with its bespoke
	// VkSamplerCreateInfo; GetSampler maps a DescriptorFlags sampler bit to one of these.
	enum SamplerSlot : int64_t
	{
		kSamplerSlotSmoke,
		kSamplerSlotWindClamp,
		kSamplerSlotLinearClamp,
		kSamplerSlotBorder,
		kSamplerSlotBorderWhite,
		kSamplerSlotClamp,
		kSamplerSlotElevation,
		kSamplerSlotRepeat,
		kSamplerSlotMirroredRepeat,
		kSamplerSlotMirroredRepeatLinear,
		kSamplerSlotCount,
	};
	VkSampler mpSamplersVkSampler[kSamplerSlotCount] {};

	Texture mWhiteTexture;
	Texture mWhiteCubeTexture;

	// Slot-0 island bindless-array anchor. Programmatic 1x1 textures with neutral per-channel
	// values: ocean-bottom elevation (submerged below the water), mid-gray color, up-vector normals,
	// no-AO. Never adopted by a real island (miNextTextureSlot starts at 1); higher slots alias these
	// until their real chunks reach kReady via RestorationSweep.
	Texture mIslandPlaceholderElevation;
	Texture mIslandPlaceholderColor;
	Texture mIslandPlaceholderNormals;
	Texture mIslandPlaceholderAmbientOcclusion;
	Texture mIslandPlaceholderMasks;

	std::unordered_map<common::crc_t, Texture> mTextureMap;

	// Pre-blur lighting textures (the registered CRC set lives on TextureUploadManager, which outlives this manager)
	std::unordered_map<common::crc_t, Texture> mBlurredLightingTextures;
	std::unordered_map<common::crc_t, Texture> mBlurIntermediateTextures;
	// Records the blur into vkCommandBuffer through the blur pipelines' Set 1 copy iDescriptorSet, which must not be bound
	// by another recording command buffer.
	void BlurLightingTexture(common::crc_t crc, int64_t iDescriptorSet, VkCommandBuffer vkCommandBuffer);
	// Drained context only: one executed one-shot per ready lighting texture, rewriting its blur images in place.
	void ReblurAllLightingTextures();

	VkCommandPool mAcquireVkCommandPool = VK_NULL_HANDLE;
	std::vector<VkCommandBuffer> mAcquireVkCommandBuffers;
	int64_t miAcquireFramebufferIndex = 0;
	common::Flags<TextureManagerFlags> mFlags;

private:

	struct RetiredStagingBuffer
	{
		std::unique_ptr<StagingBuffer> pStagingBuffer;
		uint32_t uiFramebufferMask = 0; // Framebuffers whose fence has not been waited since retirement
	};

	struct RetiredImage
	{
		std::unique_ptr<Texture> pTexture;
		uint32_t uiFramebufferMask = 0; // Framebuffers whose fence has not been waited since retirement
	};

	std::vector<RetiredStagingBuffer> mRetiredStagingBuffers;
	std::vector<RetiredImage> mRetiredImages;
};

inline TextureManager* gpTextureManager = nullptr;

} // namespace engine

#endif // defined(BT_CLIENT)
