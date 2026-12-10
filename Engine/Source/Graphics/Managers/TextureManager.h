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

// One Tweaks picker entry of a terrain material's detail texture catalog.
struct TerrainStyleEntry
{
	common::crc_t albedoCrc = 0;
	common::crc_t normalCrc = 0;
	std::string_view name;
	XMFLOAT3A f3MeanColor {}; // UNORM mean albedo RGB so the albedo modulation in Terrain.frag stays neutral at 1.0 per channel
};

// One Tweaks picker entry of the explosion flipbook texture-array catalog.
struct ExplosionFlipbookEntry
{
	common::crc_t crc = 0;
	std::string_view name;
};

// One Tweaks picker entry of the cubemap environment catalog.
struct CubemapEnvironmentEntry
{
	common::crc_t rawCrc = 0;
	common::crc_t prefilteredCrc = 0;
	common::crc_t irradianceCrc = 0;
	std::string_view name;
};

template <typename T, size_t COUNT>
consteval std::array<std::string_view, COUNT> StyleEntryNames(const T (&rStyles)[COUNT])
{
	std::array<std::string_view, COUNT> names {};
	std::ranges::transform(rStyles, names.begin(), &T::name);
	return names;
}

template <typename T, size_t COUNT>
consteval std::array<common::crc_t, COUNT> StyleEntryCrcs(const T (&rStyles)[COUNT], common::crc_t T::* pMember)
{
	std::array<common::crc_t, COUNT> crcs {};
	std::ranges::transform(rStyles, crcs.begin(), pMember);
	return crcs;
}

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

	// Create a 1x1 programmatic placeholder Texture. Shared by the eight ctor placeholders (white / white
	// cube / white array / the five island bindless-array anchors); only name/flags/format/layers/view-type/pixel differ.
	void CreatePlaceholderTexture(Texture& rTexture, std::string_view name, VkImageCreateFlags vkImageCreateFlags, VkFormat vkFormat, int64_t iArrayLayers, VkImageViewType vkImageViewType, const std::function<void(std::span<std::byte>, int64_t)>& rPixelWriter);
	VkImageView PlaceholderImageView(VkImageViewType vkImageViewType) const;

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

	static inline constexpr TerrainStyleEntry kpTerrainRockStyles[]
	{
		{.albedoCrc = data::kTexturesTerrainBC7Rock0jpgCrc, .normalCrc = data::kTexturesTerrainBC5RockNormal1jpgCrc, .name = "Rock", .f3MeanColor = {0.41469f, 0.40835f, 0.39890f}},
		{.albedoCrc = data::kTexturesTerrainBC7RockDarkBasaltpngCrc, .normalCrc = data::kTexturesTerrainBC5RockDarkBasaltNormalpngCrc, .name = "Dark Basalt", .f3MeanColor = {0.23865f, 0.23854f, 0.23149f}},
		{.albedoCrc = data::kTexturesTerrainBC7RockPaleLimestonepngCrc, .normalCrc = data::kTexturesTerrainBC5RockPaleLimestoneNormalpngCrc, .name = "Pale Limestone", .f3MeanColor = {0.84786f, 0.79004f, 0.69966f}},
		{.albedoCrc = data::kTexturesTerrainBC7RockSpeckledGranitepngCrc, .normalCrc = data::kTexturesTerrainBC5RockSpeckledGraniteNormalpngCrc, .name = "Speckled Granite", .f3MeanColor = {0.61703f, 0.60557f, 0.57345f}},
		{.albedoCrc = data::kTexturesTerrainBC7RockLayeredSlatepngCrc, .normalCrc = data::kTexturesTerrainBC5RockLayeredSlateNormalpngCrc, .name = "Layered Slate", .f3MeanColor = {0.46776f, 0.50479f, 0.52035f}},
		{.albedoCrc = data::kTexturesTerrainBC7RockWarmSandstonepngCrc, .normalCrc = data::kTexturesTerrainBC5RockWarmSandstoneNormalpngCrc, .name = "Warm Sandstone", .f3MeanColor = {0.77360f, 0.59082f, 0.41835f}},
		{.albedoCrc = data::kTexturesTerrainBC7RockMossyCliffpngCrc, .normalCrc = data::kTexturesTerrainBC5RockMossyCliffNormalpngCrc, .name = "Mossy Cliff", .f3MeanColor = {0.46300f, 0.44210f, 0.38879f}},
		{.albedoCrc = data::kTexturesTerrainBC7RockCrackedObsidianpngCrc, .normalCrc = data::kTexturesTerrainBC5RockCrackedObsidianNormalpngCrc, .name = "Cracked Obsidian", .f3MeanColor = {0.15250f, 0.15452f, 0.15353f}},
	};
	static inline constexpr int64_t kiTerrainRockTextureCount = std::ssize(kpTerrainRockStyles);
	static inline constexpr std::array<std::string_view, std::size(kpTerrainRockStyles)> kTerrainRockNames = StyleEntryNames(kpTerrainRockStyles);

	// Terrain.frag modulates beach by albedo luminance, so each mean color is its albedo's UNORM Rec.709 mean luminance
	// in all three components.
	static inline constexpr TerrainStyleEntry kpTerrainBeachStyles[]
	{
		{.albedoCrc = data::kTexturesTerrainBC7SandpngCrc, .normalCrc = data::kTexturesTerrainBC5SandNormal0jpgCrc, .name = "Sand", .f3MeanColor = {0.66475f, 0.66475f, 0.66475f}},
		{.albedoCrc = data::kTexturesTerrainBC7BeachFineCoralpngCrc, .normalCrc = data::kTexturesTerrainBC5BeachFineCoralNormalpngCrc, .name = "Fine Coral", .f3MeanColor = {0.86979f, 0.86979f, 0.86979f}},
		{.albedoCrc = data::kTexturesTerrainBC7BeachGoldenShellpngCrc, .normalCrc = data::kTexturesTerrainBC5BeachGoldenShellNormalpngCrc, .name = "Golden Shell", .f3MeanColor = {0.71267f, 0.71267f, 0.71267f}},
		{.albedoCrc = data::kTexturesTerrainBC7BeachWetTidalpngCrc, .normalCrc = data::kTexturesTerrainBC5BeachWetTidalNormalpngCrc, .name = "Wet Tidal", .f3MeanColor = {0.32568f, 0.32568f, 0.32568f}},
		{.albedoCrc = data::kTexturesTerrainBC7BeachVolcanicBlackpngCrc, .normalCrc = data::kTexturesTerrainBC5BeachVolcanicBlackNormalpngCrc, .name = "Volcanic Black", .f3MeanColor = {0.17143f, 0.17143f, 0.17143f}},
		{.albedoCrc = data::kTexturesTerrainBC7BeachCoarseGravelpngCrc, .normalCrc = data::kTexturesTerrainBC5BeachCoarseGravelNormalpngCrc, .name = "Coarse Gravel", .f3MeanColor = {0.43863f, 0.43863f, 0.43863f}},
		{.albedoCrc = data::kTexturesTerrainBC7BeachDriftwoodPebblepngCrc, .normalCrc = data::kTexturesTerrainBC5BeachDriftwoodPebbleNormalpngCrc, .name = "Driftwood Pebble", .f3MeanColor = {0.69181f, 0.69181f, 0.69181f}},
		{.albedoCrc = data::kTexturesTerrainBC7BeachWindRippledDunepngCrc, .normalCrc = data::kTexturesTerrainBC5BeachWindRippledDuneNormalpngCrc, .name = "Wind Rippled Dune", .f3MeanColor = {0.73928f, 0.73928f, 0.73928f}},
	};
	static inline constexpr int64_t kiTerrainBeachTextureCount = std::ssize(kpTerrainBeachStyles);
	static inline constexpr std::array<std::string_view, std::size(kpTerrainBeachStyles)> kTerrainBeachNames = StyleEntryNames(kpTerrainBeachStyles);

	static inline constexpr TerrainStyleEntry kpTerrainGrassStyles[]
	{
		{.albedoCrc = data::kTexturesTerrainBC7MossCloverpngCrc, .normalCrc = data::kTexturesTerrainBC5MossCloverNormalpngCrc, .name = "Moss Clover", .f3MeanColor = {0.25187f, 0.40168f, 0.14745f}},
		{.albedoCrc = data::kTexturesTerrainBC7GrassLushMeadowpngCrc, .normalCrc = data::kTexturesTerrainBC5GrassLushMeadowNormalpngCrc, .name = "Lush Meadow", .f3MeanColor = {0.26874f, 0.37961f, 0.14334f}},
		{.albedoCrc = data::kTexturesTerrainBC7GrassDrySavannapngCrc, .normalCrc = data::kTexturesTerrainBC5GrassDrySavannaNormalpngCrc, .name = "Dry Savanna", .f3MeanColor = {0.67619f, 0.57016f, 0.41885f}},
		{.albedoCrc = data::kTexturesTerrainBC7GrassCoastalDunepngCrc, .normalCrc = data::kTexturesTerrainBC5GrassCoastalDuneNormalpngCrc, .name = "Coastal Dune", .f3MeanColor = {0.45615f, 0.42953f, 0.33644f}},
		{.albedoCrc = data::kTexturesTerrainBC7GrassWildflowerTurfpngCrc, .normalCrc = data::kTexturesTerrainBC5GrassWildflowerTurfNormalpngCrc, .name = "Wildflower Turf", .f3MeanColor = {0.28129f, 0.37513f, 0.13875f}},
		{.albedoCrc = data::kTexturesTerrainBC7GrassAlpineShortpngCrc, .normalCrc = data::kTexturesTerrainBC5GrassAlpineShortNormalpngCrc, .name = "Alpine Short", .f3MeanColor = {0.33828f, 0.39057f, 0.27718f}},
		{.albedoCrc = data::kTexturesTerrainBC7GrassAutumnFescuepngCrc, .normalCrc = data::kTexturesTerrainBC5GrassAutumnFescueNormalpngCrc, .name = "Autumn Fescue", .f3MeanColor = {0.47093f, 0.36459f, 0.19478f}},
		{.albedoCrc = data::kTexturesTerrainBC7GrassDampMarshpngCrc, .normalCrc = data::kTexturesTerrainBC5GrassDampMarshNormalpngCrc, .name = "Damp Marsh", .f3MeanColor = {0.15575f, 0.17980f, 0.09035f}},
	};
	static inline constexpr int64_t kiTerrainGrassTextureCount = std::ssize(kpTerrainGrassStyles);
	static inline constexpr std::array<std::string_view, std::size(kpTerrainGrassStyles)> kTerrainGrassNames = StyleEntryNames(kpTerrainGrassStyles);

	static inline constexpr TerrainStyleEntry kpTerrainSoilStyles[]
	{
		{.albedoCrc = data::kTexturesTerrainBC7MuddyDirtpngCrc, .normalCrc = data::kTexturesTerrainBC5MuddyDirtNormalpngCrc, .name = "Muddy Dirt", .f3MeanColor = {0.23642f, 0.19463f, 0.15817f}},
		{.albedoCrc = data::kTexturesTerrainBC7SoilRichLoampngCrc, .normalCrc = data::kTexturesTerrainBC5SoilRichLoamNormalpngCrc, .name = "Rich Loam", .f3MeanColor = {0.16206f, 0.13136f, 0.10829f}},
		{.albedoCrc = data::kTexturesTerrainBC7SoilCrackedClaypngCrc, .normalCrc = data::kTexturesTerrainBC5SoilCrackedClayNormalpngCrc, .name = "Cracked Clay", .f3MeanColor = {0.63704f, 0.47221f, 0.37815f}},
		{.albedoCrc = data::kTexturesTerrainBC7SoilForestFloorpngCrc, .normalCrc = data::kTexturesTerrainBC5SoilForestFloorNormalpngCrc, .name = "Forest Floor", .f3MeanColor = {0.22732f, 0.17894f, 0.14520f}},
		{.albedoCrc = data::kTexturesTerrainBC7SoilDryDustyEarthpngCrc, .normalCrc = data::kTexturesTerrainBC5SoilDryDustyEarthNormalpngCrc, .name = "Dry Dusty Earth", .f3MeanColor = {0.76239f, 0.67284f, 0.55443f}},
		{.albedoCrc = data::kTexturesTerrainBC7SoilRedLateritepngCrc, .normalCrc = data::kTexturesTerrainBC5SoilRedLateriteNormalpngCrc, .name = "Red Laterite", .f3MeanColor = {0.48142f, 0.27670f, 0.18067f}},
		{.albedoCrc = data::kTexturesTerrainBC7SoilRockyScreepngCrc, .normalCrc = data::kTexturesTerrainBC5SoilRockyScreeNormalpngCrc, .name = "Rocky Scree", .f3MeanColor = {0.43841f, 0.40203f, 0.35240f}},
		{.albedoCrc = data::kTexturesTerrainBC7SoilPeatBogpngCrc, .normalCrc = data::kTexturesTerrainBC5SoilPeatBogNormalpngCrc, .name = "Peat Bog", .f3MeanColor = {0.14230f, 0.11616f, 0.09583f}},
	};
	static inline constexpr int64_t kiTerrainSoilTextureCount = std::ssize(kpTerrainSoilStyles);
	static inline constexpr std::array<std::string_view, std::size(kpTerrainSoilStyles)> kTerrainSoilNames = StyleEntryNames(kpTerrainSoilStyles);

	static inline constexpr ExplosionFlipbookEntry kpExplosionFlipbookStyles[]
	{
		{.crc = data::kTexturesExplosionsBC7A6x6Explosion00pngCrc,      .name = "Explosion00"},
		{.crc = data::kTexturesExplosionsBC7A6x6Explosion01pngCrc,      .name = "Explosion01"},
		{.crc = data::kTexturesExplosionsBC7A6x6Explosion01LightpngCrc, .name = "Explosion01Light"},
		{.crc = data::kTexturesExplosionsBC7A6x6Explosion02pngCrc,      .name = "Explosion02"},
		{.crc = data::kTexturesExplosionsBC7A8x8FireburstpngCrc,        .name = "Fireburst"},
	};
	static inline constexpr int64_t kiExplosionFlipbookCount = std::ssize(kpExplosionFlipbookStyles);
	static inline constexpr std::array<std::string_view, std::size(kpExplosionFlipbookStyles)> kExplosionFlipbookNames = StyleEntryNames(kpExplosionFlipbookStyles);

	static inline constexpr int64_t kiNoiseTextureCount = 3;
	static inline constexpr common::crc_t kpNoiseTextureCrcs[]
	{
		data::kTexturesWaterBC4NoisepngCrc,
		data::kTexturesSmokeBC4tex_glass_0001_MKjpgCrc,
		data::kTexturesSmokeBC4tex_swirl_0002_MKjpgCrc,
	};
	static inline constexpr std::string_view kpNoiseTextureNames[] {"Noise", "Glass", "Swirl"};
	static_assert(std::size(kpNoiseTextureCrcs) == kiNoiseTextureCount);
	static_assert(std::size(kpNoiseTextureNames) == kiNoiseTextureCount);

	static inline constexpr int64_t kiWaterDepthLutCount = 1;
	static inline constexpr common::crc_t kpWaterDepthLutCrcs[] {data::kTexturesWaterDepthLutpngCrc};
	static inline constexpr std::string_view kpWaterDepthLutNames[] {"DepthLut"};
	static_assert(std::size(kpWaterDepthLutCrcs) == kiWaterDepthLutCount);
	static_assert(std::size(kpWaterDepthLutNames) == kiWaterDepthLutCount);

	static inline constexpr CubemapEnvironmentEntry kpCubemapEnvironments[]
	{
		{
			.rawCrc = data::kTexturesCKloofendalPureskyktxCrc,
			.prefilteredCrc = data::kTexturesCKloofendalPuresky_PrefilteredR16G16B16A16_SFLOATCrc,
			.irradianceCrc = data::kTexturesCKloofendalPuresky_IrradianceR16G16B16A16_SFLOATCrc,
			.name = "Kloofendal Puresky",
		},
		{
			.rawCrc = data::kTexturesCRyfjalletCrc,
			.prefilteredCrc = data::kTexturesCRyfjallet_PrefilteredR16G16B16A16_SFLOATCrc,
			.irradianceCrc = data::kTexturesCRyfjallet_IrradianceR16G16B16A16_SFLOATCrc,
			.name = "Ryfjallet",
		},
		{
			.rawCrc = data::kTexturesCSkyboxCrc,
			.prefilteredCrc = data::kTexturesCSkybox_PrefilteredR16G16B16A16_SFLOATCrc,
			.irradianceCrc = data::kTexturesCSkybox_IrradianceR16G16B16A16_SFLOATCrc,
			.name = "Skybox",
		},
		{
			.rawCrc = data::kTexturesCClearNoonktxCrc,
			.prefilteredCrc = data::kTexturesCClearNoon_PrefilteredR16G16B16A16_SFLOATCrc,
			.irradianceCrc = data::kTexturesCClearNoon_IrradianceR16G16B16A16_SFLOATCrc,
			.name = "Clear Noon",
		},
		{
			.rawCrc = data::kTexturesCOvercastMarinektxCrc,
			.prefilteredCrc = data::kTexturesCOvercastMarine_PrefilteredR16G16B16A16_SFLOATCrc,
			.irradianceCrc = data::kTexturesCOvercastMarine_IrradianceR16G16B16A16_SFLOATCrc,
			.name = "Overcast Marine",
		},
		{
			.rawCrc = data::kTexturesCStormySquallktxCrc,
			.prefilteredCrc = data::kTexturesCStormySquall_PrefilteredR16G16B16A16_SFLOATCrc,
			.irradianceCrc = data::kTexturesCStormySquall_IrradianceR16G16B16A16_SFLOATCrc,
			.name = "Stormy Squall",
		},
		{
			.rawCrc = data::kTexturesCHighAltitudektxCrc,
			.prefilteredCrc = data::kTexturesCHighAltitude_PrefilteredR16G16B16A16_SFLOATCrc,
			.irradianceCrc = data::kTexturesCHighAltitude_IrradianceR16G16B16A16_SFLOATCrc,
			.name = "High Altitude",
		},
	};
	static inline constexpr int64_t kiCubemapEnvironmentCount = std::ssize(kpCubemapEnvironments);
	static inline constexpr std::array<std::string_view, std::size(kpCubemapEnvironments)> kCubemapEnvironmentNames = StyleEntryNames(kpCubemapEnvironments);
	static inline constexpr std::array<common::crc_t, std::size(kpCubemapEnvironments)> kRawCubemapCrcs = StyleEntryCrcs(kpCubemapEnvironments, &CubemapEnvironmentEntry::rawCrc);
	static inline constexpr std::array<common::crc_t, std::size(kpCubemapEnvironments)> kPrefilteredCubemapCrcs = StyleEntryCrcs(kpCubemapEnvironments, &CubemapEnvironmentEntry::prefilteredCrc);
	static inline constexpr std::array<common::crc_t, std::size(kpCubemapEnvironments)> kIrradianceCubemapCrcs = StyleEntryCrcs(kpCubemapEnvironments, &CubemapEnvironmentEntry::irradianceCrc);

	static inline constexpr int64_t kiSmokePuffCount = 7;
	static inline constexpr common::crc_t kpSmokePuffCrcs[]
	{
		data::kTexturesSmokeBC40jpgCrc,
		data::kTexturesSmokeBC41jpgCrc,
		data::kTexturesSmokeBC42jpgCrc,
		data::kTexturesSmokeBC43jpgCrc,
		data::kTexturesSmokeBC44jpgCrc,
		data::kTexturesSmokeBC45pngCrc,
		data::kTexturesSmokeBC46pngCrc,
	};
	static inline constexpr std::string_view kpSmokePuffNames[] {"0", "1", "2", "3", "4", "5", "6"};
	static_assert(std::size(kpSmokePuffCrcs) == kiSmokePuffCount);
	static_assert(std::size(kpSmokePuffNames) == kiSmokePuffCount);

	static inline constexpr int64_t kiWindTrailCount = 2;
	static inline constexpr common::crc_t kpWindTrailCrcs[]
	{
		data::kTexturesBC4RadialpngCrc,
		data::kTexturesBC4Radial2pngCrc,
	};
	static inline constexpr std::string_view kpWindTrailNames[] {"Radial", "Radial 2"};
	static_assert(std::size(kpWindTrailCrcs) == kiWindTrailCount);
	static_assert(std::size(kpWindTrailNames) == kiWindTrailCount);

	static inline constexpr int64_t kiExplosionLightCount = 1;
	static inline constexpr common::crc_t kpExplosionLightCrcs[] {data::kTexturesBC7ExplosionpngCrc};
	static inline constexpr std::string_view kpExplosionLightNames[] {"Explosion"};
	static_assert(std::size(kpExplosionLightCrcs) == kiExplosionLightCount);
	static_assert(std::size(kpExplosionLightNames) == kiExplosionLightCount);

	static inline constexpr int64_t kiParticleLongCount = 9;
	static inline constexpr common::crc_t kpParticleLongCrcs[]
	{
		data::kTexturesParticlesBC4Long0pngCrc,
		data::kTexturesParticlesBC4Long1pngCrc,
		data::kTexturesParticlesBC4Long2pngCrc,
		data::kTexturesParticlesBC4Long3pngCrc,
		data::kTexturesParticlesBC4Long4pngCrc,
		data::kTexturesParticlesBC4Long5pngCrc,
		data::kTexturesParticlesBC4Long6pngCrc,
		data::kTexturesParticlesBC4Long7pngCrc,
		data::kTexturesParticlesBC4Long8pngCrc,
	};
	static inline constexpr std::string_view kpParticleLongNames[] {"0", "1", "2", "3", "4", "5", "6", "7", "8"};
	static_assert(std::size(kpParticleLongCrcs) == kiParticleLongCount);
	static_assert(std::size(kpParticleLongNames) == kiParticleLongCount);

	static inline constexpr int64_t kiParticleSquareCount = 55;
	static inline constexpr common::crc_t kpParticleSquareCrcs[]
	{
		data::kTexturesParticlesBC4Square0pngCrc,
		data::kTexturesParticlesBC4Square1pngCrc,
		data::kTexturesParticlesBC4Square2pngCrc,
		data::kTexturesParticlesBC4Square3pngCrc,
		data::kTexturesParticlesBC4Square4pngCrc,
		data::kTexturesParticlesBC4Square5pngCrc,
		data::kTexturesParticlesBC4Square6pngCrc,
		data::kTexturesParticlesBC4Square7pngCrc,
		data::kTexturesParticlesBC4Square8pngCrc,
		data::kTexturesParticlesBC4Square9pngCrc,
		data::kTexturesParticlesBC4Square10pngCrc,
		data::kTexturesParticlesBC4Square11pngCrc,
		data::kTexturesParticlesBC4Square12pngCrc,
		data::kTexturesParticlesBC4Square13pngCrc,
		data::kTexturesParticlesBC4Square14pngCrc,
		data::kTexturesParticlesBC4Square15pngCrc,
		data::kTexturesParticlesBC4Square16pngCrc,
		data::kTexturesParticlesBC4Square17pngCrc,
		data::kTexturesParticlesBC4Square18pngCrc,
		data::kTexturesParticlesBC4Square19pngCrc,
		data::kTexturesParticlesBC4Square20pngCrc,
		data::kTexturesParticlesBC4Square21pngCrc,
		data::kTexturesParticlesBC4Square22pngCrc,
		data::kTexturesParticlesBC4Square23pngCrc,
		data::kTexturesParticlesBC4Square24pngCrc,
		data::kTexturesParticlesBC4Square25pngCrc,
		data::kTexturesParticlesBC4Square26pngCrc,
		data::kTexturesParticlesBC4Square27pngCrc,
		data::kTexturesParticlesBC4Square28pngCrc,
		data::kTexturesParticlesBC4Square29pngCrc,
		data::kTexturesParticlesBC4Square30pngCrc,
		data::kTexturesParticlesBC4Square31pngCrc,
		data::kTexturesParticlesBC4Square32pngCrc,
		data::kTexturesParticlesBC4Square33pngCrc,
		data::kTexturesParticlesBC4Square34pngCrc,
		data::kTexturesParticlesBC4Square35pngCrc,
		data::kTexturesParticlesBC4Square36pngCrc,
		data::kTexturesParticlesBC4Square37pngCrc,
		data::kTexturesParticlesBC4Square38pngCrc,
		data::kTexturesParticlesBC4Square39pngCrc,
		data::kTexturesParticlesBC4Square40pngCrc,
		data::kTexturesParticlesBC4Square41pngCrc,
		data::kTexturesParticlesBC4Square42pngCrc,
		data::kTexturesParticlesBC4Square43pngCrc,
		data::kTexturesParticlesBC4Square44pngCrc,
		data::kTexturesParticlesBC4Square45pngCrc,
		data::kTexturesParticlesBC4Square46pngCrc,
		data::kTexturesParticlesBC4Square47pngCrc,
		data::kTexturesParticlesBC4Square48pngCrc,
		data::kTexturesParticlesBC4Square49pngCrc,
		data::kTexturesParticlesBC4Square50pngCrc,
		data::kTexturesParticlesBC4Square51pngCrc,
		data::kTexturesParticlesBC4Square52pngCrc,
		data::kTexturesParticlesBC4Square53pngCrc,
		data::kTexturesParticlesBC4Square54pngCrc,
	};
	static inline constexpr std::string_view kpParticleSquareNames[]
	{
		"0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
		"10", "11", "12", "13", "14", "15", "16", "17", "18", "19",
		"20", "21", "22", "23", "24", "25", "26", "27", "28", "29",
		"30", "31", "32", "33", "34", "35", "36", "37", "38", "39",
		"40", "41", "42", "43", "44", "45", "46", "47", "48", "49",
		"50", "51", "52", "53", "54",
	};
	static_assert(std::size(kpParticleSquareCrcs) == kiParticleSquareCount);
	static_assert(std::size(kpParticleSquareNames) == kiParticleSquareCount);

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
	Texture mWhiteArrayTexture;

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
	bool HasPendingPointLightBlurs() const;
	void ProcessPendingPointLightBlurs();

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
