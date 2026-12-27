#if defined(BT_CLIENT)

#include "TextureManager.h"

#include "File/PackChunks.h"
#include "Graphics/Objects/PipelineDescriptorWriter.h"
#include "Ui/ExplosionWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HexShieldWrappersBase.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/PbrWrappersBase.h"
#include "Ui/SmokeWrappersBase.h"
#include "Ui/TerrainWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Ui/WindWrappersBase.h"

namespace engine
{

// Extra texture-descriptor slots reserved for pre-blurred lighting texture copies (one per registered lighting texture CRC)
constexpr int64_t kiLightingBlurSlots = 96;

static uint32_t AllFramebuffersMask()
{
	return (1ui32 << static_cast<uint32_t>(std::ssize(gpSwapchainManager->mFramebuffers))) - 1ui32;
}

std::tuple<int64_t, int64_t> TextureManager::DetailTextureSize(float fMultiplier)
{
	[[maybe_unused]] auto [iBaseDetailX, iBaseDetailY] = FullDetail();
	int64_t iLimit = static_cast<int64_t>(gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxImageDimension2D);
	int64_t iX = std::clamp(static_cast<int64_t>(fMultiplier * static_cast<float>(iBaseDetailX)), 128i64, iLimit);
	int64_t iY = std::clamp(static_cast<int64_t>(std::lround(static_cast<float>(iX) / gpSwapchainManager->mfAspectRatio)), 1i64, iLimit);
	return std::make_tuple(iX, iY);
}

static std::tuple<int64_t, int64_t> ExtraAreaTextureSize(int64_t iBaseDetailX, float fMultiplier)
{
	// Scale width by gExtraArea so extra-area targets keep constant texel density as the extra-area margin changes.
	// Derive height from the final clamped width so targets keep the swapchain aspect ratio even when gExtraArea
	// pushes width to maxImageDimension2D.
	int64_t iLimit = static_cast<int64_t>(gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxImageDimension2D);
	int64_t iBaseX = std::clamp(static_cast<int64_t>(fMultiplier * static_cast<float>(iBaseDetailX)), 128i64, iLimit);
	int64_t iX = std::min(static_cast<int64_t>(std::lround(static_cast<float>(iBaseX) * gExtraArea.mfCurrent)), iLimit);
	iX &= ~1i64;
	int64_t iY = std::clamp(static_cast<int64_t>(std::lround(static_cast<float>(iX) / gpSwapchainManager->mfAspectRatio)), 1i64, iLimit);
	return std::make_tuple(iX, iY);
}

std::tuple<int64_t, int64_t> TextureManager::ExtraAreaDetailTextureSize(float fMultiplier)
{
	[[maybe_unused]] auto [iBaseDetailX, iBaseDetailY] = FullDetail();
	return ExtraAreaTextureSize(iBaseDetailX, fMultiplier);
}

std::tuple<int64_t, int64_t> TextureManager::WaterExtraAreaDetailTextureSize(float fMultiplier)
{
	// Anchor width to WaterFullDetail() so foam texel spacing stays monitor-independent across display resolutions,
	// matching the water vertex grid.
	[[maybe_unused]] auto [iBaseDetailX, iBaseDetailY] = WaterFullDetail();
	return ExtraAreaTextureSize(iBaseDetailX, fMultiplier);
}

std::tuple<int64_t, int64_t> TextureManager::WaterDetailTextureSize(float fMultiplier)
{
	auto [iBaseDetailX, iBaseDetailY] = WaterFullDetail();
	int64_t iLimit = static_cast<int64_t>(gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxImageDimension2D);
	int64_t iX = std::clamp(static_cast<int64_t>(fMultiplier * static_cast<float>(iBaseDetailX)), 128i64, iLimit);
	int64_t iY = std::clamp(static_cast<int64_t>(fMultiplier * static_cast<float>(iBaseDetailY)), 64i64, iLimit);
	return std::make_tuple(iX, iY);
}

void TextureManager::CreatePlaceholderTexture(Texture& rTexture, std::string_view name, VkImageCreateFlags vkImageCreateFlags, VkFormat vkFormat, int64_t iArrayLayers, VkImageViewType vkImageViewType, const std::function<void(std::span<std::byte>, int64_t)>& rPixelWriter)
{
	rTexture.Create(
	{
		.textureFlags = {},
		.name = name,
		.vkImageCreateFlags = vkImageCreateFlags,
		.vkFormat = vkFormat,
		.vkExtent3D = VkExtent3D {.width = 1, .height = 1, .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = iArrayLayers,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
		.vkImageViewType = vkImageViewType,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	}, rPixelWriter);
}

VkImageView TextureManager::PlaceholderImageView(VkImageViewType vkImageViewType) const
{
	switch (vkImageViewType)
	{
		case VK_IMAGE_VIEW_TYPE_CUBE:
			return mWhiteCubeTexture.mVkImageView;
		case VK_IMAGE_VIEW_TYPE_2D_ARRAY:
			return mWhiteArrayTexture.mVkImageView;
		default:
			return mWhiteTexture.mVkImageView;
	}
}

TextureManager::TextureManager()
: common::Singleton<TextureManager>(gpTextureManager, this)
, mTextureDescriptors(*this)
{
	ScopedBootTimer scopedBootTimer(kBootTimerTextureManager);

	CreateSamplers();

	mRenderTargetTextures.Create();

	gpProfileManager->BootStart(kBootTimerTextureUpload);

	// Create 1x1 white placeholder textures for deferred texture loading
	CreatePlaceholderTexture(mWhiteTexture, "WhitePlaceholder", 0, VK_FORMAT_R8G8B8A8_UNORM, 1, VK_IMAGE_VIEW_TYPE_2D, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		*reinterpret_cast<uint32_t*>(data.data()) = 0xFFFFFFFF;
	});

	CreatePlaceholderTexture(mWhiteCubeTexture, "WhiteCubePlaceholder", VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT, VK_FORMAT_R8G8B8A8_UNORM, 6, VK_IMAGE_VIEW_TYPE_CUBE, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		uint32_t* pPixels = reinterpret_cast<uint32_t*>(data.data());
		for (int64_t i = 0; i < 6; ++i)
		{
			pPixels[i] = 0xFFFFFFFF;
		}
	});

	CreatePlaceholderTexture(mWhiteArrayTexture, "WhiteArrayPlaceholder", 0, VK_FORMAT_R8G8B8A8_UNORM, 1, VK_IMAGE_VIEW_TYPE_2D_ARRAY, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		*reinterpret_cast<uint32_t*>(data.data()) = 0xFFFFFFFF;
	});

	// Slot-0 island placeholders. Format-matched to the bindless arrays; values chosen so
	// sampling slot 0 has no visible effect (ocean-bottom elevation submerged below the water,
	// mid-gray color, up-vector normals, full-bright AO).
	CreatePlaceholderTexture(mIslandPlaceholderElevation, "IslandPlaceholderElevation", 0, shaders::kVkFormatTerrainElevationSdf, 1, VK_IMAGE_VIEW_TYPE_2D, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		// Ocean-bottom elevation and open-ocean -shoreSdf, matching the elevation RTT clear
		// (RenderTargetTextures.cpp) and the open-ocean CPU floor (IslandTerrain::mfSeaFloorElevation). Island
		// slots that are not yet GPU-resident (startup, mid-load before RestorationSweep, evicted-slot grace
		// window) alias this placeholder; ocean-bottom keeps their footprint submerged under the water instead of
		// rendering a sea-level plane that pokes through the surface.
		uint16_t* pPixels = reinterpret_cast<uint16_t*>(data.data());
		pPixels[0] = DirectX::PackedVector::XMConvertFloatToHalf(gpIslandTerrain->mfSeaFloorElevation);
		pPixels[1] = DirectX::PackedVector::XMConvertFloatToHalf(-common::kfShoreSdfMaxMeters);
	});

	CreatePlaceholderTexture(mIslandPlaceholderColor, "IslandPlaceholderColor", 0, VK_FORMAT_R8G8B8A8_UNORM, 1, VK_IMAGE_VIEW_TYPE_2D, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		*reinterpret_cast<uint32_t*>(data.data()) = 0xFF808080ui32;
	});

	CreatePlaceholderTexture(mIslandPlaceholderNormals, "IslandPlaceholderNormals", 0, VK_FORMAT_R8G8_UNORM, 1, VK_IMAGE_VIEW_TYPE_2D, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		*reinterpret_cast<uint16_t*>(data.data()) = 0x8080ui32;
	});

	CreatePlaceholderTexture(mIslandPlaceholderAmbientOcclusion, "IslandPlaceholderAmbientOcclusion", 0, VK_FORMAT_R8_UNORM, 1, VK_IMAGE_VIEW_TYPE_2D, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		*reinterpret_cast<uint8_t*>(data.data()) = 0xFFui32;
	});

	// All-zero RGBA disables rock, sand, snow, and flow until the real BC7 mask chunk adopts.
	// Bindless slots permit different formats: this placeholder uses R8G8B8A8, while island masks use BC7.
	CreatePlaceholderTexture(mIslandPlaceholderMasks, "IslandPlaceholderMasks", 0, VK_FORMAT_R8G8B8A8_UNORM, 1, VK_IMAGE_VIEW_TYPE_2D, [](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		*reinterpret_cast<uint32_t*>(data.data()) = 0x00000000ui32;
	});

	// Create deferred textures from ChunkHeader metadata for all texture chunks (real GPU resources allocated when data arrives)
	for (const auto& [rCrc, rLazyChunk] : gpFileManager->mpPackChunks->mLazyChunkMap)
	{
		if (!(rLazyChunk.header.flags & common::ChunkFlags::kTexture))
		{
			continue;
		}

		bool bCubemap = rLazyChunk.header.flags & common::ChunkFlags::kCubemap;
		int64_t iArrayLayers = static_cast<int64_t>(rLazyChunk.header.textureHeader.uiArrayLayers);
		VkImageViewType vkImageViewType = bCubemap ? VK_IMAGE_VIEW_TYPE_CUBE : (iArrayLayers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D);

		// Store metadata and point at white placeholder (no GPU allocation until data arrives)
		auto [it, bInserted] = mTextureMap.try_emplace(rCrc);
		ASSERT(bInserted);
		it->second.InitDeferred(TextureInfo
		{
			.textureFlags = {},
			.name = rLazyChunk.header.pcPath,
			.uiCrc = rCrc,
			.vkImageCreateFlags = bCubemap ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : static_cast<VkImageCreateFlags>(0),
			.vkFormat = rLazyChunk.header.textureHeader.vkFormat,
			.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(rLazyChunk.header.textureHeader.iTextureWidth), .height = static_cast<uint32_t>(rLazyChunk.header.textureHeader.iTextureHeight), .depth = 1},
			.iMipLevels = rLazyChunk.header.textureHeader.iMipLevels,
			.iArrayLayers = iArrayLayers,
			.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
			.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
			.vkImageViewType = vkImageViewType,
			.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
			.eTextureLayout = TextureLayout::kShaderReadOnly,
		}, PlaceholderImageView(vkImageViewType));
	}

	// Pre-fill texture arrays with white placeholders for lazy index assignment
	// Extra slots reserved for pre-blurred lighting texture copies
	mTextureDescriptors.mImageInfos.resize(static_cast<size_t>(std::ssize(mTextureMap) + kiLightingBlurSlots), {.sampler = nullptr, .imageView = mWhiteTexture.mVkImageView, .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});

	mTextureDescriptors.Create();

	// Initialize island texture pointers sized to kiMaxIslands for shader descriptor arrays.
	// .data() pointer-stability across this manager's lifetime is load-bearing: each array's .data()
	// pointer is the map key in TextureDescriptors::mBindlessArrayConsumers. Do not re-resize these
	// vectors after this point — a re-resize would dangle the registry keys.
	mRenderTargetTextures.mElevationTextures.resize(shaders::kiMaxIslands);
	mRenderTargetTextures.mColorTextures.resize(shaders::kiMaxIslands);
	mRenderTargetTextures.mNormalsTextures.resize(shaders::kiMaxIslands);
	mRenderTargetTextures.mAmbientOcclusionTextures.resize(shaders::kiMaxIslands);
	mRenderTargetTextures.mMasksTextures.resize(shaders::kiMaxIslands);

	// Device-loss recovery resets per-template slot residency so AcquireTextureSlot re-registers all five channels; elevation stays on its
	// placeholder until the four chunk-backed channels are ready. Without the reset, the initialization fan-out leaves islands on placeholders.
	gpIslandTerrainResidency->ResetTextureSlots();

	// Island textures load dynamically per ClientSessionRuntime::StartTerrainPreparation. TextureDescriptors
	// owns the slot writes; these fixed vectors keep the stable backing addresses it registers.
	mTextureDescriptors.InitializeIslandSlots();

	gpProfileManager->BootStop(kBootTimerTextureUpload);

	// Create per-framebuffer command buffers for batched QFOT acquire barriers (before InitializeBootTextures -> ProcessPendingTextures)
	CreateAcquireCommandBuffers();
}

void TextureManager::InitializeBootTextures()
{
	// Make sure to start the texture upload thread before WaitForTextures because it will wait on texture availability
	gpTextureUploadManager->StartThread();

	// Replay every registered lighting-texture request: registration runs once at startup, after the first Graphics
	// construction, so without this a full recreate would strand these textures on the white placeholder forever (the
	// set is still empty on that first boot, making this a no-op). One batched call rather than a per-CRC
	// per-texture request loop: registration requests at kNormal, and the batch locks and wakes the loader once.
	common::ScopedWorkbufferArena scopedWorkbufferArena = common::gpThreadLocal->mWorkbuffer.Push();
	for (common::crc_t crc : gpTextureUploadManager->mLightingTextureCrcs)
	{
		common::gpThreadLocal->mWorkbuffer.PushBack<common::crc_t>(crc);
	}
	gpFileManager->mpPackChunks->mLoader.RequestChunkLoad(common::gpThreadLocal->mWorkbuffer.Span<common::crc_t>(), LoadPriority::kRealtime);

	ScopedBootTimer scopedBootTimer(kBootTimerWaitForPriorityTextures);
	const TerrainStyleEntry& rRockStyle = kpTerrainRockStyles[gTerrainRockTexture.GetIndex()];
	const TerrainStyleEntry& rBeachStyle = kpTerrainBeachStyles[gTerrainBeachTexture.GetIndex()];
	const TerrainStyleEntry& rGrassStyle = kpTerrainGrassStyles[gTerrainGrassTexture.GetIndex()];
	const TerrainStyleEntry& rSoilStyle = kpTerrainSoilStyles[gTerrainSoilTexture.GetIndex()];
	const common::crc_t pBootTextureCrcs[]
	{
		kIrradianceCubemapCrcs[gPbrIblIrradianceTexture.GetIndex()],
		kPrefilteredCubemapCrcs[gPbrIblPrefilteredTexture.GetIndex()],
		kPrefilteredCubemapCrcs[gWaterSkyboxTexture.GetIndex()],
		kRawCubemapCrcs[gHexShieldSkyboxTexture.GetIndex()],
		rRockStyle.albedoCrc,
		rRockStyle.normalCrc,
		data::kTexturesTerrainBC5RockNormal2jpgCrc,
		data::kTexturesTerrainBC5RockNormal4jpgCrc,
		rBeachStyle.albedoCrc,
		rBeachStyle.normalCrc,
		data::kTexturesTerrainBC5SandNormal1pngCrc,
		data::kTexturesTerrainBC5SandNormal2pngCrc,
		rGrassStyle.albedoCrc,
		rGrassStyle.normalCrc,
		rSoilStyle.albedoCrc,
		rSoilStyle.normalCrc,
		kpNoiseTextureCrcs[gTerrainMacroBreakupNoiseTexture.GetIndex()],
		kpNoiseTextureCrcs[gWaterColorNoiseTexture.GetIndex()],
		kpNoiseTextureCrcs[gSmokeSpreadNoiseOneTexture.GetIndex()],
		kpNoiseTextureCrcs[gSmokeSpreadNoiseTwoTexture.GetIndex()],
		kpNoiseTextureCrcs[gWindSpreadNoiseTexture.GetIndex()],
		kpWaterNormalCrcs[gWaterNormalIndexOne.GetIndex()],
		kpWaterNormalCrcs[gWaterNormalIndexTwo.GetIndex()],
		kpWaterNormalCrcs[gWaterNormalIndexThree.GetIndex()],
		kpWaterFoamCrcs[gWaterFoamTextureIndex.GetIndex()],
		kpNoiseTextureCrcs[gWaterFoamBreakupTextureIndex.GetIndex()],
		kpWaterDepthLutCrcs[gWaterDepthLookupTableTexture.GetIndex()],
		kpSmokePuffCrcs[gSmokePuffTexture.GetIndex()],
		kpWindTrailCrcs[gWindTrailTexture.GetIndex()],
		kpWindRadialCrcs[gWindRadialTexture.GetIndex()],
		kpExplosionLightCrcs[gExplosionLightTexture.GetIndex()],
		kpParticleLongCrcs[gExplosionParticleTexture.GetIndex()],
		kpExplosionFlipbookStyles[gExplosionFlipbookTextureIndex.GetIndex()].crc,
	};
	WaitForTextures(pBootTextureCrcs);
}

TextureManager::~TextureManager()
{
	mTextureDescriptors.Destroy();

	vkDestroyCommandPool(gpDeviceManager->mVkDevice, mAcquireVkCommandPool, nullptr);

	DestroySamplers();
	mRenderTargetTextures.DestroyLightingTextures();
}

void TextureManager::DestroyScreenDependentResources()
{
	mTextureDescriptors.Destroy();

	vkDestroyCommandPool(gpDeviceManager->mVkDevice, mAcquireVkCommandPool, nullptr);
	mAcquireVkCommandPool = VK_NULL_HANDLE;
	mAcquireVkCommandBuffers.clear();

	mRenderTargetTextures.DestroyLightingTextures();
	mRenderTargetTextures.mBloomTextures.clear();
}

void TextureManager::CreateScreenDependentResources()
{
	mRenderTargetTextures.Create();

	mTextureDescriptors.Create();

	CreateAcquireCommandBuffers();
}

void TextureManager::CreateAcquireCommandBuffers()
{
	VkCommandPoolCreateInfo vkCommandPoolCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.pNext = nullptr,
		.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
		.queueFamilyIndex = static_cast<uint32_t>(gpInstanceManager->miGraphicsQueueFamilyIndex),
	};
	CHECK_VK(vkCreateCommandPool(gpDeviceManager->mVkDevice, &vkCommandPoolCreateInfo, nullptr, &mAcquireVkCommandPool));

	int64_t iFramebufferCount = std::ssize(gpSwapchainManager->mFramebuffers);
	mAcquireVkCommandBuffers.resize(static_cast<size_t>(iFramebufferCount));
	VkCommandBufferAllocateInfo vkCommandBufferAllocateInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.pNext = nullptr,
		.commandPool = mAcquireVkCommandPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = static_cast<uint32_t>(iFramebufferCount),
	};
	CHECK_VK(vkAllocateCommandBuffers(gpDeviceManager->mVkDevice, &vkCommandBufferAllocateInfo, mAcquireVkCommandBuffers.data()));
}

void TextureManager::DestroySamplers()
{
	for (VkSampler& rVkSampler : mpSamplersVkSampler)
	{
		vkDestroySampler(gpDeviceManager->mVkDevice, rVkSampler, nullptr);
		rVkSampler = VK_NULL_HANDLE;
	}
}

void TextureManager::CreateSamplers()
{
	if (gMaximumAnisotropy.mfCurrent > gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxSamplerAnisotropy)
	{
		gMaximumAnisotropy.Reset(gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxSamplerAnisotropy);
	}

	VkSamplerCreateInfo vkSmokeSamplerCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		.pNext = nullptr,
		.flags = 0,
		.magFilter = VK_FILTER_LINEAR,
		.minFilter = VK_FILTER_LINEAR,
		.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
		.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		.mipLodBias = 0.0f,
		.anisotropyEnable = VK_FALSE,
		.maxAnisotropy = 0.0f,
		.compareEnable = VK_FALSE,
		.compareOp = VK_COMPARE_OP_ALWAYS,
		.minLod = 0.0f,
		.maxLod = 14.0f,
		.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
		.unnormalizedCoordinates = VK_FALSE,
	};
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSmokeSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotSmoke]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotSmoke], "Smoke");

	// Wind sampler: linear filtering for smooth advection + clamp-to-edge preserves energy at boundaries
	vkSmokeSamplerCreateInfo.magFilter = VK_FILTER_LINEAR;
	vkSmokeSamplerCreateInfo.minFilter = VK_FILTER_LINEAR;
	vkSmokeSamplerCreateInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	vkSmokeSamplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	vkSmokeSamplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	vkSmokeSamplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSmokeSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotWindClamp]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotWindClamp], "WindClamp");

	VkSamplerCreateInfo vkSamplerCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		.pNext = nullptr,
		.flags = 0,
		.magFilter = VK_FILTER_LINEAR,
		.minFilter = VK_FILTER_LINEAR,
		.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
		.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.mipLodBias = 0.0f,
		.anisotropyEnable = VK_FALSE,
		.maxAnisotropy = 1.0f,
		.compareEnable = VK_FALSE,
		.compareOp = VK_COMPARE_OP_ALWAYS,
		.minLod = 0.0f,
		.maxLod = 14.0f,
		.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
		.unnormalizedCoordinates = VK_FALSE,
	};
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotLinearClamp]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotLinearClamp], "LinearClamp");

	vkSamplerCreateInfo.anisotropyEnable = gAnisotropy.Get<bool>() ? VK_TRUE : VK_FALSE;
	vkSamplerCreateInfo.maxAnisotropy = gMaximumAnisotropy.mfCurrent;
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotClamp]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotClamp], "Clamp");

	// Dedicated sampler for the per-island R16G16_SFLOAT heightmap (IslandTerrain bindless elevation array).
	// Mirrors mpSamplersVkSampler[kSamplerSlotClamp]; R16G16_SFLOAT linear filtering is spec-mandated (16-bit-float family),
	// so this stays LINEAR unconditionally.
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotElevation]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotElevation], "Elevation");

	vkSamplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
	vkSamplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
	vkSamplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotBorder]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotBorder], "Border");
	// White border (opaque 1.0): the shadow texture is inverse (1.0 = fully lit / no shadow), so any sample beyond the
	// texture extent reads "no shadow" instead of smearing the edge.
	vkSamplerCreateInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotBorderWhite]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotBorderWhite], "BorderWhite");
	vkSamplerCreateInfo.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	vkSamplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	vkSamplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	vkSamplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotRepeat]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotRepeat], "Repeat");

	vkSamplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
	vkSamplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
	vkSamplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotMirroredRepeat]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotMirroredRepeat], "MirroredRepeat");

	vkSamplerCreateInfo.anisotropyEnable = VK_FALSE;
	vkSamplerCreateInfo.maxAnisotropy = 1.0f;
	CHECK_VK(vkCreateSampler(gpDeviceManager->mVkDevice, &vkSamplerCreateInfo, nullptr, &mpSamplersVkSampler[kSamplerSlotMirroredRepeatLinear]));
	VkName(VK_OBJECT_TYPE_SAMPLER, mpSamplersVkSampler[kSamplerSlotMirroredRepeatLinear], "MirroredRepeatLinear");
}

VkSampler TextureManager::GetSampler(DescriptorFlags_t flags)
{
	// Sampler flags are mutually exclusive.
	struct FlagToSlotEntry
	{
		DescriptorFlags eFlag;
		SamplerSlot eSlot;
	};
	static constexpr FlagToSlotEntry kpFlagToSlot[]
	{
		{.eFlag = DescriptorFlags::kSamplerElevation, .eSlot = kSamplerSlotElevation},
		{.eFlag = DescriptorFlags::kSamplerClamp, .eSlot = kSamplerSlotClamp},
		{.eFlag = DescriptorFlags::kSamplerBorder, .eSlot = kSamplerSlotBorder},
		{.eFlag = DescriptorFlags::kSamplerBorderWhite, .eSlot = kSamplerSlotBorderWhite},
		{.eFlag = DescriptorFlags::kSamplerRepeat, .eSlot = kSamplerSlotRepeat},
		{.eFlag = DescriptorFlags::kSamplerMirroredRepeat, .eSlot = kSamplerSlotMirroredRepeat},
		{.eFlag = DescriptorFlags::kSamplerMirroredRepeatLinear, .eSlot = kSamplerSlotMirroredRepeatLinear},
		{.eFlag = DescriptorFlags::kSamplerSmoke, .eSlot = kSamplerSlotSmoke},
		{.eFlag = DescriptorFlags::kSamplerWindClamp, .eSlot = kSamplerSlotWindClamp},
	};

	int64_t iSamplerFlagCount = 0;
	for (const FlagToSlotEntry& rEntry : kpFlagToSlot)
	{
		iSamplerFlagCount += (flags & rEntry.eFlag ? 1 : 0);
	}
	ASSERT(iSamplerFlagCount <= 1);

	for (const FlagToSlotEntry& rEntry : kpFlagToSlot)
	{
		if (flags & rEntry.eFlag)
		{
			return mpSamplersVkSampler[rEntry.eSlot];
		}
	}

	// Unflagged descriptors sample internal render targets. They need linear clamp filtering, but player-facing
	// anisotropy applies only to the explicitly flagged image-render samplers.
	return mpSamplersVkSampler[kSamplerSlotLinearClamp];
}

void TextureManager::ProcessPendingTextures(int64_t iFramebufferIndex)
{
	// Set before the idle early-out: RestorationSweep records into this framebuffer's acquire command buffer afterwards.
	miAcquireFramebufferIndex = iFramebufferIndex;

	// kGpuUploadComplete awaits transfer-queue adoption; kDiskLoaded uses the same-queue or re-armed recorded fallback.
	// Both record into the acquire command buffer and queue descriptor publication, so they run inside a bindless write epoch.
	// The pending-adoption counter excludes kUploading and provides an O(1) idle check.
	if (gpTextureUploadManager->miPendingAdoptions.load(std::memory_order_relaxed) == 0)
	{
		return;
	}

	{
		// Every taken elevation is adopted in this call: teardown subtracts only the untaken list from the counter.
		// Heap: the taken list is freed here, inside Graphics::UpdateFrameResidency.
		ScopedSuppressAllocationTracking suppress;
		for (common::crc_t islandCrc : gpTextureUploadManager->TakeCompletedElevations())
		{
			// Eviction requires a resident template and residency requires adopted elevation, so the minted template
			// that requested this upload is still waiting for it.
			IslandTemplate& rTemplate = gpIslandTerrain->mIslands.at(islandCrc);
			ASSERT(rTemplate.iTextureSlot >= 0 && !rTemplate.bGpuResident);
			LazyChunk& rLazyChunk = gpFileManager->mpPackChunks->mLazyChunkMap.at(islandCrc);
			rTemplate.elevationTexture.AdoptTransferredImage(rLazyChunk.vkUploadImage, rLazyChunk.vmaAllocation);
			rTemplate.elevationTexture.RecordAcquireBarrier(EnsureAcquireCommandBufferBegun());
			gpTextureUploadManager->miPendingAdoptions.fetch_sub(1, std::memory_order_relaxed); // completed elevation adopted: disarm the pending-adoption counter
		}
	}

	int64_t iAdoptedCount = 0;
	static constexpr int64_t kiMaxAdoptionsPerFrame = 4;

	for (auto& [rCrc, rTexture] : mTextureMap)
	{
		LazyChunk& rLazyChunk = gpFileManager->mpPackChunks->mLazyChunkMap.at(rCrc);
		ChunkState eState = rLazyChunk.eState.value.load(std::memory_order_acquire);

		if (eState >= ChunkState::kReady)
		{
			continue;
		}

		if (eState != ChunkState::kGpuUploadComplete && eState != ChunkState::kDiskLoaded)
		{
			continue;
		}

		// A lighting texture is blurred at adoption; once this acquire command buffer holds a blur, it waits for a later frame.
		bool bBlurDeferred = (mFlags & TextureManagerFlags::kBlurRecorded) && gpTextureUploadManager->mLightingTextureCrcs.contains(rCrc);
		if (bBlurDeferred)
		{
			continue;
		}

		if (eState == ChunkState::kGpuUploadComplete)
		{
			// Adopt the GPU-uploaded image (sets mVkImage and creates VkImageView)
			rTexture.AdoptTransferredImage(rLazyChunk.vkUploadImage, rLazyChunk.vmaAllocation);
			rTexture.RecordAcquireBarrier(EnsureAcquireCommandBufferBegun());
		}
		else
		{
			// kDiskLoaded: no GPU-uploaded image to adopt, so the upload is recorded here.

			TextureUploadManager::ValidateTextureDimensions(rLazyChunk);
			int64_t iExpectedBytes = common::ComputeImageByteSize(rTexture.mInfo.vkFormat, rTexture.mInfo.vkExtent3D.width, rTexture.mInfo.vkExtent3D.height, rTexture.mInfo.iMipLevels, rTexture.mInfo.iArrayLayers, rTexture.mInfo.vkExtent3D.depth);
			ASSERT(iExpectedBytes > 0 && iExpectedBytes <= rLazyChunk.iDataSize);

			{
				// Heap: the recorded create allocates its staging buffer and retirement entry inside Graphics::UpdateFrameResidency.
				ScopedSuppressAllocationTracking suppress;
				RetireStagingBuffer(rTexture.RecordCreate(EnsureAcquireCommandBufferBegun(), rTexture.mInfo, [&](std::span<std::byte> data, int64_t iPosition)
				{
					std::memcpy(data.data(), &rLazyChunk.pData[iPosition], static_cast<int64_t>(data.size_bytes()));
				}));
			}
		}

		// Freeing the CPU buffer here (on the main thread) cannot race the upload thread: kGpuUploadComplete means UploadThread
		// finished this chunk and released ownership, and no upload thread owns a kDiskLoaded chunk, whose pixels RecordCreate
		// already copied into staging. The free precedes the kReady store, so a kReady texture holds no buffer and a later
		// whole reload allocates a new one.
		gpFileManager->mpPackChunks->FreeLazyChunkBuffer(rLazyChunk);
		mTextureDescriptors.UpdateDescriptorsForTexture(rCrc, rTexture);

		rLazyChunk.eState.value.store(ChunkState::kReady, std::memory_order_release);
		gpTextureUploadManager->miPendingAdoptions.fetch_sub(1, std::memory_order_relaxed); // adoptable -> kReady: disarm the pending-adoption counter

		if (gpTextureUploadManager->mLightingTextureCrcs.contains(rCrc))
		{
			BlurLightingTexture(rCrc, miAcquireFramebufferIndex, EnsureAcquireCommandBufferBegun());
			mFlags.Set(TextureManagerFlags::kBlurRecorded);
		}

		// Only one fallback upload a frame; transfer adoptions stop at kiMaxAdoptionsPerFrame
		if (eState == ChunkState::kDiskLoaded)
		{
			break;
		}

		if (++iAdoptedCount >= kiMaxAdoptionsPerFrame)
		{
			break;
		}
	}
}

VkCommandBuffer TextureManager::EnsureAcquireCommandBufferBegun()
{
	VkCommandBuffer vkAcquireCommandBuffer = mAcquireVkCommandBuffers.at(miAcquireFramebufferIndex);
	if (mFlags & TextureManagerFlags::kAcquireCommandBufferBegun)
	{
		return vkAcquireCommandBuffer;
	}

	VkCommandBufferBeginInfo vkCommandBufferBeginInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.pNext = nullptr,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
		.pInheritanceInfo = nullptr,
	};
	CHECK_VK(vkBeginCommandBuffer(vkAcquireCommandBuffer, &vkCommandBufferBeginInfo));
	mFlags.Set(TextureManagerFlags::kAcquireCommandBufferBegun);
	return vkAcquireCommandBuffer;
}

void TextureManager::EndAcquireCommandBuffer()
{
	mFlags.Set(TextureManagerFlags::kBlurRecorded, false);
	if (!(mFlags & TextureManagerFlags::kAcquireCommandBufferBegun))
	{
		return;
	}

	// CommandBufferManager prepends this acquire buffer to Global or, on a world-hidden frame, submits it alone on the main thread.
	// The non-atomic kPendingAcquireBarriers flag and miAcquireFramebufferIndex are written on the main thread in
	// Graphics::UpdateFrameResidency; SubmitGlobalToQueue reads them on mSubmitGlobal. Publication depends on that worker's Wake/Wait edge.
	CHECK_VK(vkEndCommandBuffer(mAcquireVkCommandBuffers.at(miAcquireFramebufferIndex)));
	mFlags.Set(TextureManagerFlags::kAcquireCommandBufferBegun, false);
	mFlags.Set(TextureManagerFlags::kPendingAcquireBarriers);
}

VkCommandBuffer TextureManager::PendingAcquireCommandBuffer() const
{
	if (!(mFlags & TextureManagerFlags::kPendingAcquireBarriers))
	{
		return VK_NULL_HANDLE;
	}

	return mAcquireVkCommandBuffers.at(miAcquireFramebufferIndex);
}

void TextureManager::WaitForTextures(std::span<const common::crc_t> crcs)
{
	ScopedSlowOperation scopedSlowOperation(kGraphics, "Required texture readiness wait");
	gpFileManager->mpPackChunks->mLoader.RequestChunkLoad(crcs, LoadPriority::kRealtime);

	// Boot and device recreation: no frame is in flight and each pass waits its own acquire submission, so every set is writable.
	TextureDescriptors::ScopedBindlessWriteEpoch bindlessWriteEpoch(mTextureDescriptors, TextureDescriptors::kiAllFramebuffers);
	for (common::crc_t crc : crcs)
	{
		LazyChunk& rLazyChunk = gpFileManager->mpPackChunks->mLazyChunkMap.at(crc);

		// Upload in progress — spin until upload thread finishes and ProcessPendingTextures adopts
		while (rLazyChunk.eState.value.load(std::memory_order_acquire) < ChunkState::kReady)
		{
			gpTextureUploadManager->RethrowException();

			gpTextureUploadManager->SignalFrame();

			std::this_thread::yield();
			ProcessPendingTextures(0);
			EndAcquireCommandBuffer();

			// Flush pending acquire barriers since we're not in the render loop
			VkCommandBuffer vkAcquireCommandBuffer = PendingAcquireCommandBuffer();
			if (vkAcquireCommandBuffer != VK_NULL_HANDLE)
			{
				VkFenceCreateInfo vkFenceCreateInfo
				{
					.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
					.pNext = nullptr,
					.flags = 0,
				};
				VkFence vkFence = VK_NULL_HANDLE;
				CHECK_VK(vkCreateFence(gpDeviceManager->mVkDevice, &vkFenceCreateInfo, nullptr, &vkFence));

				VkSubmitInfo vkSubmitInfo
				{
					.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
					.pNext = nullptr,
					.waitSemaphoreCount = 0,
					.pWaitSemaphores = nullptr,
					.pWaitDstStageMask = nullptr,
					.commandBufferCount = 1,
					.pCommandBuffers = &vkAcquireCommandBuffer,
					.signalSemaphoreCount = 0,
					.pSignalSemaphores = nullptr,
				};
				CHECK_VK(vkQueueSubmit(gpDeviceManager->mGraphicsVkQueue, 1, &vkSubmitInfo, vkFence));
				CHECK_VK(vkWaitForFences(gpDeviceManager->mVkDevice, 1, &vkFence, VK_TRUE, std::numeric_limits<uint64_t>::max()));

				vkDestroyFence(gpDeviceManager->mVkDevice, vkFence, nullptr);
				mFlags.Set(TextureManagerFlags::kPendingAcquireBarriers, false);
			}
		}
	}
	mTextureDescriptors.PublishAllFramebuffers();
}

void TextureManager::WaitForTextures(std::span<Texture* const> textures)
{
	common::ScopedWorkbufferArena scopedWorkbufferArena = common::gpThreadLocal->mWorkbuffer.Push();
	for (Texture* pTexture : textures)
	{
		common::gpThreadLocal->mWorkbuffer.PushBack<common::crc_t>(pTexture->mInfo.uiCrc);
	}

	WaitForTextures(common::gpThreadLocal->mWorkbuffer.Span<common::crc_t>());
}

void TextureManager::RetireStagingBuffer(std::unique_ptr<StagingBuffer> pStagingBuffer)
{
	// Heap: the entry persists across frames; retired inside Graphics::UpdateFrameResidency.
	ScopedSuppressAllocationTracking suppress;
	mRetiredStagingBuffers.push_back({.pStagingBuffer = std::move(pStagingBuffer), .uiFramebufferMask = AllFramebuffersMask()});
}

void TextureManager::RetireImage(Texture& rTexture)
{
	ASSERT(rTexture.mVkImage != VK_NULL_HANDLE);
	// Heap: the entry persists across frames; retired inside Graphics::UpdateFrameResidency.
	ScopedSuppressAllocationTracking suppress;
	mRetiredImages.push_back({.pTexture = std::make_unique<Texture>(std::move(rTexture)), .uiFramebufferMask = AllFramebuffersMask()});
}

void TextureManager::MarkFramebufferWaited(int64_t iFramebuffer)
{
	uint32_t uiClearMask = ~(1ui32 << static_cast<uint32_t>(iFramebuffer));
	for (RetiredStagingBuffer& rRetired : mRetiredStagingBuffers)
	{
		rRetired.uiFramebufferMask &= uiClearMask;
	}
	for (RetiredImage& rRetired : mRetiredImages)
	{
		rRetired.uiFramebufferMask &= uiClearMask;
	}
}

void TextureManager::DestroyUnheldRetiredResources()
{
	std::erase_if(mRetiredStagingBuffers, [](const RetiredStagingBuffer& rRetired)
	{
		return rRetired.uiFramebufferMask == 0;
	});
	std::erase_if(mRetiredImages, [](const RetiredImage& rRetired)
	{
		return rRetired.uiFramebufferMask == 0;
	});
}

void TextureManager::DestroyAllRetiredResources()
{
	mRetiredStagingBuffers.clear();
	mRetiredImages.clear();
}

void RegisterLightingTextureCrc(common::crc_t crc)
{
	gpFileManager->mpPackChunks->mLoader.RequestChunkLoad(std::span(&crc, 1), LoadPriority::kNormal);
	// Heap: unordered_set insert during startup registration
	ScopedSuppressAllocationTracking suppress;
	gpTextureUploadManager->mLightingTextureCrcs.insert(crc);
	// Each registered lighting texture consumes one of the kiLightingBlurSlots reserved descriptor slots.
	ASSERT(static_cast<int64_t>(gpTextureUploadManager->mLightingTextureCrcs.size()) <= kiLightingBlurSlots);
}

void TextureManager::BlurLightingTexture(common::crc_t crc, int64_t iDescriptorSet, VkCommandBuffer vkCommandBuffer)
{
	mTextureDescriptors.AssertSetsWritable(iDescriptorSet);
	// Heap: GPU textures for pre-blurred lighting
	ScopedSuppressAllocationTracking suppress;

	Texture& rSource = mTextureMap.at(crc);
	int64_t iBlurWidth = static_cast<int64_t>(rSource.mInfo.vkExtent3D.width) * 2i64;
	int64_t iBlurHeight = static_cast<int64_t>(rSource.mInfo.vkExtent3D.height) * 2i64;

	// The source extent is fixed per CRC, so later blurs rewrite both images in place.
	auto [itIntermediate, bFirstBlur] = mBlurIntermediateTextures.try_emplace(crc);
	auto itResult = mBlurredLightingTextures.try_emplace(crc).first;
	Texture& rIntermediate = itIntermediate->second;
	Texture& rResult = itResult->second;
	if (bFirstBlur)
	{
		// kUndefined: Texture::Create submits no layout transition; the first barrier below records it.
		TextureInfo blurInfo
		{
			.textureFlags = {},
			.name = "LightingBlurIntermediate",
			.vkImageCreateFlags = 0,
			.vkFormat = shaders::kVkFormatLightingBlur,
			.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iBlurWidth), .height = static_cast<uint32_t>(iBlurHeight), .depth = 1},
			.iMipLevels = 1,
			.iArrayLayers = 1,
			.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
			.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
			.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
			.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
			.eTextureLayout = TextureLayout::kUndefined,
		};
		rIntermediate.Create(blurInfo);
		blurInfo.name = "LightingBlurResult";
		rResult.Create(blurInfo);
	}

	Pipeline& rHorizontalBlur = gpPipelineManager->mpPipelines[kPipelineLightingBlurH];
	Pipeline& rVerticalBlur = gpPipelineManager->mpPipelines[kPipelineLightingBlurV];

	PipelineDescriptorWriter::UpdateImageDescriptorInSet(rHorizontalBlur, iDescriptorSet, 0, mpSamplersVkSampler[kSamplerSlotLinearClamp], rSource.mVkImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
	PipelineDescriptorWriter::UpdateImageDescriptorInSet(rHorizontalBlur, iDescriptorSet, 1, VK_NULL_HANDLE, rIntermediate.mVkImageView, VK_IMAGE_LAYOUT_GENERAL, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
	PipelineDescriptorWriter::UpdateImageDescriptorInSet(rVerticalBlur, iDescriptorSet, 0, mpSamplersVkSampler[kSamplerSlotLinearClamp], rIntermediate.mVkImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
	PipelineDescriptorWriter::UpdateImageDescriptorInSet(rVerticalBlur, iDescriptorSet, 1, VK_NULL_HANDLE, rResult.mVkImageView, VK_IMAGE_LAYOUT_GENERAL, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);

	int32_t iWidth = static_cast<int32_t>(iBlurWidth);
	int32_t iHeight = static_cast<int32_t>(iBlurHeight);
	float fSigma = gLightingBlurSigma.mfCurrent;
	float fPackedW = static_cast<float>(static_cast<int32_t>(gLightingBlurSampleCount.mfCurrent)) + gLightingBlurEdgeFalloff.mfCurrent / 100.0f;

	// From kShaderReadOnly, the barrier orders this in-place rewrite after earlier frames' reads on the same queue.
	TextureLayout ePreviousLayout = bFirstBlur ? TextureLayout::kUndefined : TextureLayout::kShaderReadOnly;
	rIntermediate.TransitionImageLayout(vkCommandBuffer, ePreviousLayout, TextureLayout::kComputeReadWrite);
	rResult.TransitionImageLayout(vkCommandBuffer, ePreviousLayout, TextureLayout::kComputeReadWrite);

	// Horizontal pass: source → intermediate
	rHorizontalBlur.RecordCompute(iDescriptorSet, vkCommandBuffer, TileCount(iBlurWidth), TileCount(iBlurHeight), 1, {std::bit_cast<float>(iWidth), std::bit_cast<float>(iHeight), fSigma, fPackedW});

	// Transition intermediate: storage write → shader read for V pass sampler
	rIntermediate.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly);

	// Vertical pass: intermediate → result
	rVerticalBlur.RecordCompute(iDescriptorSet, vkCommandBuffer, TileCount(iBlurWidth), TileCount(iBlurHeight), 1, {std::bit_cast<float>(iWidth), std::bit_cast<float>(iHeight), fSigma, fPackedW});

	// Transition result back to shader read for bindless sampling
	rResult.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly);

	// A reblur leaves the bindless element unchanged, so only the first blur publishes it.
	if (bFirstBlur)
	{
		mTextureDescriptors.UpdateDescriptorsForTexture(crc ^ TextureDescriptors::kBlurSalt, rResult);
	}
}

void TextureManager::ReblurAllLightingTextures()
{
	for (common::crc_t crc : gpTextureUploadManager->mLightingTextureCrcs)
	{
		// A registered CRC can be a cross-pack reference with no chunk in this pack set; IsChunkReady reports it
		//   not ready, so it stays unblurred like the request path leaves it
		if (gpFileManager->mpPackChunks->IsChunkReady(crc))
		{
			// Executed before the next blur rewrites the blur pipelines' set 0.
			OneShotCommandBuffer oneShotCommandBuffer;
			BlurLightingTexture(crc, 0, oneShotCommandBuffer.mVkCommandBuffer);
			oneShotCommandBuffer.Execute();
		}
	}
}

bool TextureManager::HasPendingPointLightBlurs() const
{
	for (const PointLightsType& rType : PointLightsInterpolate::sTypes)
	{
		if (rType.pTextureIndexWrapper == nullptr)
		{
			continue;
		}
		common::crc_t crc = rType.textureCrcs[rType.pTextureIndexWrapper->GetIndex()];
		if (!gpTextureUploadManager->mLightingTextureCrcs.contains(crc))
		{
			return true;
		}

		if (gpFileManager->mpPackChunks->IsChunkReady(crc) && !mBlurredLightingTextures.contains(crc))
		{
			return true;
		}
	}
	return false;
}

void TextureManager::ProcessPendingPointLightBlurs()
{
	for (const PointLightsType& rType : PointLightsInterpolate::sTypes)
	{
		if (rType.pTextureIndexWrapper == nullptr)
		{
			continue;
		}
		common::crc_t crc = rType.textureCrcs[rType.pTextureIndexWrapper->GetIndex()];
		if (!gpTextureUploadManager->mLightingTextureCrcs.contains(crc))
		{
			RegisterLightingTextureCrc(crc);
		}
		if (gpFileManager->mpPackChunks->IsChunkReady(crc) && !mBlurredLightingTextures.contains(crc) && !(mFlags & TextureManagerFlags::kBlurRecorded))
		{
			BlurLightingTexture(crc, miAcquireFramebufferIndex, EnsureAcquireCommandBufferBegun());
			mFlags.Set(TextureManagerFlags::kBlurRecorded);
		}
	}
}

} // namespace engine

#endif // defined(BT_CLIENT)
