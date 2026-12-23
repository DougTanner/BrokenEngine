#if defined(BT_CLIENT)

#include "RenderTargetTextures.h"

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/ShadowWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "TextureManager.h"

namespace engine
{

void RenderTargetTextures::Create()
{
	CreateLightingTextures();
	CreateShadowTextures();
	CreateSmokeTextures();
	CreateWindTextures();
	CreateObjectShadowsTextures();
	CreateTerrainTextures();
	CreateWaterDisplacementTextures();
	CreateWaterFftTextures();
	CreateWaterFoamTextures();
}

void RenderTargetTextures::CreateWaterDisplacementTextures()
{
	// Water.vert (kPipelineWater) samples combined wave displacement and normals computed by WaterDisplacement.comp.
	// The texel grid matches the LOD0 vertex grid built in BufferManager::CreateWaterMesh via WaterDetailTextureSize.
	auto [iWaterX, iWaterY] = TextureManager::WaterDetailTextureSize(gWaterShapeDetail.mfCurrent);
	TextureInfo waterTextureInfo
	{
		.textureFlags = {},
		.name = "WaterDisplacement",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatWaterDisplacement,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iWaterX), .height = static_cast<uint32_t>(iWaterY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};
	mWaterDisplacementTexture.Create(waterTextureInfo);
	waterTextureInfo.name = "WaterDisplacementNormal";
	mWaterDisplacementNormalTexture.Create(waterTextureInfo);
}

void RenderTargetTextures::CreateWaterFftTextures()
{
	gbWaterFftSpectrumDirty = true;

	static constexpr std::string_view kpH0Names[shaders::kiWaterFftCascadeCount] = {"WaterFftH0_0", "WaterFftH0_1", "WaterFftH0_2"};
	static constexpr std::string_view kpScratchANames[shaders::kiWaterFftCascadeCount][2] = {{"WaterFftScratchA0_0", "WaterFftScratchA1_0"}, {"WaterFftScratchA0_1", "WaterFftScratchA1_1"}, {"WaterFftScratchA0_2", "WaterFftScratchA1_2"}};
	static constexpr std::string_view kpScratchBNames[shaders::kiWaterFftCascadeCount][2] = {{"WaterFftScratchB0_0", "WaterFftScratchB1_0"}, {"WaterFftScratchB0_1", "WaterFftScratchB1_1"}, {"WaterFftScratchB0_2", "WaterFftScratchB1_2"}};
	static constexpr std::string_view kpDisplacementNames[shaders::kiWaterFftCascadeCount] = {"WaterFftDisplacement0", "WaterFftDisplacement1", "WaterFftDisplacement2"};
	static constexpr std::string_view kpDerivativesNames[shaders::kiWaterFftCascadeCount] = {"WaterFftDerivatives0", "WaterFftDerivatives1", "WaterFftDerivatives2"};

	int64_t piResolutions[shaders::kiWaterFftCascadeCount] =
	{
		gWaterMediumCascadeZeroResolution.Get<int64_t>(),
		gWaterMediumCascadeOneResolution.Get<int64_t>(),
		gWaterMediumCascadeTwoResolution.Get<int64_t>(),
	};

	TextureInfo complexTextureInfo
	{
		.textureFlags = {},
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatWaterFftComplex,
		.vkExtent3D = {},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_STORAGE_BIT,
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kComputeReadWrite,
	};

	TextureInfo outputTextureInfo
	{
		.textureFlags = {},
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatWaterFftOutput,
		.vkExtent3D = {},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};

	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		int64_t iResolution = piResolutions[i];
		complexTextureInfo.vkExtent3D = {.width = static_cast<uint32_t>(iResolution), .height = static_cast<uint32_t>(iResolution), .depth = 1};
		outputTextureInfo.vkExtent3D = {.width = static_cast<uint32_t>(iResolution), .height = static_cast<uint32_t>(iResolution), .depth = 1};
		outputTextureInfo.iMipLevels = static_cast<int64_t>(std::bit_width(static_cast<uint32_t>(iResolution)));

		complexTextureInfo.name = kpH0Names[i];
		mpWaterFftH0Textures[i].Create(complexTextureInfo);

		for (int64_t j = 0; j < 2; ++j)
		{
			complexTextureInfo.name = kpScratchANames[i][j];
			mpWaterFftScratchATextures[i][j].Create(complexTextureInfo);
			complexTextureInfo.name = kpScratchBNames[i][j];
			mpWaterFftScratchBTextures[i][j].Create(complexTextureInfo);
		}

		outputTextureInfo.name = kpDisplacementNames[i];
		mpWaterFftDisplacementTextures[i].Create(outputTextureInfo);
		outputTextureInfo.name = kpDerivativesNames[i];
		mpWaterFftDerivativesTextures[i].Create(outputTextureInfo);

		mppWaterFftDisplacementTextures[i] = &mpWaterFftDisplacementTextures[i];
		mppWaterFftDerivativesTextures[i] = &mpWaterFftDerivativesTextures[i];
	}
}

int64_t RenderTargetTextures::WaterFoamTileBorder(int64_t iTileTextureDensity)
{
	return static_cast<int64_t>(std::bit_floor(static_cast<uint64_t>(iTileTextureDensity)));
}

void RenderTargetTextures::CreateWaterFoamTextures()
{
	gbWaterFoamReset = true;
	int64_t iTileSize = gWaterFoamTileSize.Get<int64_t>();
	// The most tiles any lattice alignment of the widest gameplay span can keep: up to floor(span / tile) + 2 overlap it,
	// plus the ring on both sides.
	XMFLOAT2 f2Span = CameraBase::GameplayCeilingVisibleSpan();
	int64_t iTilesX = static_cast<int64_t>(std::floor(static_cast<double>(f2Span.x) / static_cast<double>(iTileSize))) + 4;
	int64_t iTilesY = static_cast<int64_t>(std::floor(static_cast<double>(f2Span.y) / static_cast<double>(iTileSize))) + 4;
	int64_t iTileTextureDensity = gWaterFoamTileTextureDensity.Get<int64_t>();
	int64_t iLayerSide = iTileSize * iTileTextureDensity + 2 * WaterFoamTileBorder(iTileTextureDensity);
	TextureInfo textureInfo
	{
		.textureFlags = {},
		.name = "WaterFoam",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatWaterFoam,
		.vkExtent3D = {.width = static_cast<uint32_t>(iLayerSide), .height = static_cast<uint32_t>(iLayerSide), .depth = 1},
		.iMipLevels = static_cast<int64_t>(std::bit_width(static_cast<uint32_t>(iLayerSide))),
		.iArrayLayers = 0,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};
	VkDeviceSize vkMaximumAllocationSize = gpInstanceManager->mVkPhysicalDeviceVulkan11Properties.maxMemoryAllocationSize;
	int64_t iLayerLimit = static_cast<int64_t>(gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxImageArrayLayers);
	while (true)
	{
		if (iTilesX * iTilesY > iLayerLimit)
		{
			// Scale both axes by the square root of iLayerLimit / (iTilesX * iTilesY); the shorter axis floors to at least
			// one, and the longer axis takes no more than the layers left for it.
			double fScale = std::sqrt(static_cast<double>(iLayerLimit) / static_cast<double>(iTilesX * iTilesY));
			int64_t& riShort = iTilesX <= iTilesY ? iTilesX : iTilesY;
			int64_t& riLong = iTilesX <= iTilesY ? iTilesY : iTilesX;
			riShort = std::max(1i64, static_cast<int64_t>(std::floor(static_cast<double>(riShort) * fScale)));
			riLong = std::min(static_cast<int64_t>(std::floor(static_cast<double>(riLong) * fScale)), iLayerLimit / riShort);
		}
		textureInfo.iArrayLayers = iTilesX * iTilesY;
		// Measure the driver's padded size for the whole mip chain rather than estimating it, since tiling padding has no
		// bound; while it exceeds one allocation, cut the layers in proportion, at least one per pass. An image the device
		// rejects as above maxResourceSize reports no size, so halve the layer limit and refit instead.
		std::optional<VkDeviceSize> optionalSize = Texture::MemorySize(textureInfo);
		if (!optionalSize)
		{
			iLayerLimit = textureInfo.iArrayLayers / 2;
			continue;
		}
		if (*optionalSize <= vkMaximumAllocationSize)
		{
			break;
		}
		VkDeviceSize vkLayers = static_cast<VkDeviceSize>(textureInfo.iArrayLayers);
		iLayerLimit = std::min(textureInfo.iArrayLayers - 1, static_cast<int64_t>(vkLayers * vkMaximumAllocationSize / *optionalSize));
	}
	miWaterFoamTileSize = iTileSize;
	miWaterFoamTileTextureDensity = iTileTextureDensity;
	miWaterFoamTilesX = iTilesX;
	miWaterFoamTilesY = iTilesY;
	mWaterFoamTexture.Create(textureInfo);
}

void RenderTargetTextures::CreateShadowTextures()
{
	// Fixed-world-size shadow texels: size the texture by gExtraArea, which PopulateShadowArea divides back out, so
	// the texel scale is constant across zoom and extra area (no pop/shimmer); closer zoom uses a centered
	// sub-window, farther crops. Clamp AFTER the multiply (DetailTextureSize clamps pre-multiply); cap the
	// width at (limit/3)*2 so the 1.5x-wide elevation texture still fits maxImageDimension2D. Force the
	// width even (below) so the 1.5x elevation width stays integer; dispatch ceil-divides so no block multiple.

	// Re-arm the temporal first-frame guard: mShadowHistoryTexture below is (re)created with undefined contents,
	// so PopulateShadowArea must blend pure-current for one frame before reusing history. Mirrors gbSmokeClear
	// (and CreateWindTextures' creation-time hard clear).
	gbShadowTemporalReset = true;

	auto [iBaseX, iBaseY] = TextureManager::DetailTextureSize(gShadowRenderMultiplier.mfCurrent);
	int64_t iLimit = static_cast<int64_t>(gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxImageDimension2D);
	int64_t iShadowTextureX = std::min(static_cast<int64_t>(std::lround(static_cast<float>(iBaseX) * gExtraArea.mfCurrent)), (iLimit / 3) * 2);
	iShadowTextureX &= ~1i64;
	int64_t iShadowTextureY = std::min(static_cast<int64_t>(std::lround(static_cast<float>(iBaseY) * gExtraArea.mfCurrent)), iLimit);
	LOG(kGraphics, kDebug, "iShadowTexture: {} x {}", iShadowTextureX, iShadowTextureY);
	mShadowElevationTexture.Create(
	{
		.textureFlags = {TextureFlags::kRenderPass},
		.name = "ShadowElevation",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatElevation,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iShadowTextureX + iShadowTextureX / 2), .height = static_cast<uint32_t>(iShadowTextureY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.vkRenderPassAttachmentLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.vkRenderPassFinalImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.vkRenderPassClearColorValue = {gpIslandTerrain->mfSeaFloorElevation, 0.0f, 0.0f, 1.0f},
		.eTextureLayout = TextureLayout::kShaderReadOnly,
		.vkRenderPassDestinationStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
	});
	TextureInfo shadowTextureInfo
	{
		.textureFlags = {},
		.name = "Shadow",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatShadow,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iShadowTextureX), .height = static_cast<uint32_t>(iShadowTextureY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kComputeReadWrite,
	};
	mShadowTexture.Create(shadowTextureInfo);
	shadowTextureInfo.eTextureLayout = TextureLayout::kShaderReadOnly;
	shadowTextureInfo.name = "ShadowBlur";
	mShadowBlurTexture.Create(shadowTextureInfo);
	shadowTextureInfo.name = "ShadowBlurIntermediate";
	mShadowBlurIntermediateTexture.Create(shadowTextureInfo);
	shadowTextureInfo.name = "ShadowHistory";
	mShadowHistoryTexture.Create(shadowTextureInfo);
}

void RenderTargetTextures::CreateSmokeTextures()
{
	gbSmokeClear = true;

	int64_t iGradientSize = 128;
	mSmokeGradientTexture.Create(
	{
		.textureFlags = {},
		.name = "SmokeTrailGradient",
		.vkImageCreateFlags = 0,
		.vkFormat = VK_FORMAT_R16_UNORM,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iGradientSize), .height = static_cast<uint32_t>(iGradientSize), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	},
	[&](std::span<std::byte> data, [[maybe_unused]] int64_t iPosition)
	{
		float fCenter = static_cast<float>(iGradientSize) * 0.5f;
		float fAlpha = gSmokeTrailAlpha.mfCurrent;

		uint16_t* puiColor = reinterpret_cast<uint16_t*>(data.data());
		for (int64_t j = 0; j < iGradientSize; ++j)
		{
			for (int64_t i = 0; i < iGradientSize; ++i)
			{
				float fX = -fCenter + 0.5f + static_cast<float>(i);
				float fY = fCenter - 0.5f - static_cast<float>(j);
				// Texels outside the inscribed circle take the edge value; unclamped, 1 - fDistance is a negative pow base.
				float fDistance = std::min(std::sqrt(fX * fX + fY * fY) / fCenter, 1.0f);
				float fIntensity = 1.0f - std::pow(fDistance, fAlpha) / (std::pow(fDistance, fAlpha) + std::pow((1.0f - fDistance), fAlpha));

				int64_t iRed = static_cast<int64_t>(static_cast<float>(std::numeric_limits<uint16_t>::max()) * fIntensity);
				puiColor[j * iGradientSize + i] = static_cast<uint16_t>(iRed);
			}
		}
	});

	TextureInfo smokeTextureInfo
	{
		.textureFlags = {TextureFlags::kRenderPass},
		.name = "SmokeOne",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatSmoke,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(SmokeSimulationPixels()), .height = static_cast<uint32_t>(SmokeSimulationPixelsY()), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback (shared by SmokeOne/SmokeTwo)
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.vkRenderPassAttachmentLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
		.vkRenderPassInitialImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		.vkRenderPassFinalImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};
	mSmokeTextureOne.Create(smokeTextureInfo);
	smokeTextureInfo.name = "SmokeTwo";
	smokeTextureInfo.vkRenderPassInitialImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	mSmokeTextureTwo.Create(smokeTextureInfo);

	// Smoke spread only rewrites occupancy-active tiles, so both ping-pong textures must start at zero.
	OneShotCommandBuffer oneShotCommandBuffer;
	mSmokeTextureOne.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
	mSmokeTextureTwo.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
	oneShotCommandBuffer.Execute();
}

void RenderTargetTextures::CreateWindTextures()
{
	TextureInfo windTextureInfo
	{
		.textureFlags = {TextureFlags::kRenderPass},
		.name = "WindOne",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatWind,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(SmokeSimulationPixels()), .height = static_cast<uint32_t>(SmokeSimulationPixelsY()), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.vkRenderPassAttachmentLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
		.vkRenderPassInitialImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		.vkRenderPassFinalImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};
	mWindTextureOne.Create(windTextureInfo);
	windTextureInfo.name = "WindTwo";
	mWindTextureTwo.Create(windTextureInfo);

	// Occupancy describes these textures' contents, so it is replaced exactly when they are and sized from their new extent.
	gpBufferManager->CreateWindHierarchicalBuffers();

	// Wind spread writes only occupancy-active tiles, leaving inactive texels untouched for smoke to sample, so clear both
	// ping-pong textures once at creation so inactive texels contain zero.
	ClearWindTextures();
}

void RenderTargetTextures::ClearWindTextures()
{
	OneShotCommandBuffer oneShotCommandBuffer;
	mWindTextureOne.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
	mWindTextureTwo.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
	VkBufferMemoryBarrier pVkWindOccupancyInitializationBarriers[2] {};
	for (int64_t i = 0; i < 2; ++i)
	{
		vkCmdFillBuffer(oneShotCommandBuffer.mVkCommandBuffer, gpBufferManager->mpWindOccupancyVkBuffers[i], 0, static_cast<VkDeviceSize>(gpBufferManager->miWindOccupancyBufferSize), 0);
		pVkWindOccupancyInitializationBarriers[i] = Buffer::WholeBufferBarrier(VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, gpBufferManager->mpWindOccupancyVkBuffers[i]);
	}
	vkCmdPipelineBarrier(oneShotCommandBuffer.mVkCommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, static_cast<uint32_t>(std::size(pVkWindOccupancyInitializationBarriers)), pVkWindOccupancyInitializationBarriers, 0, nullptr);
	oneShotCommandBuffer.Execute();
}

void RenderTargetTextures::ClearLightingTextures()
{
	// Re-arm the temporal first-frame guard so the lighting layer blends pure current on its first refresh after creation or re-enable.
	gbLightingTemporalReset = true;

	static constexpr VkClearColorValue kVkAmbientClearColor {{0.0f, 0.0f, 0.0f, 1.0f}};
	OneShotCommandBuffer oneShotCommandBuffer;
	for (Texture& rLightingTexture : mpLightingTextures)
	{
		rLightingTexture.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
	}
	for (std::array<Texture, 3>& rSpreadTextures : mSpreadTextures)
	{
		for (Texture& rSpreadTexture : rSpreadTextures)
		{
			rSpreadTexture.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
		}
	}
	for (int64_t i = 0; i < 3; ++i)
	{
		mpCombineTextures[i].RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
		mpLightingHistoryTextures[i].RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
	}
	mAmbientCombineTexture.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer, kVkAmbientClearColor);
	oneShotCommandBuffer.Execute();
}

void RenderTargetTextures::CreateObjectShadowsTextures()
{
	gbObjectShadowsReset = true;

	auto [iObjectShadowsRenderTextureX, iObjectShadowsRenderTextureY] = TextureManager::ExtraAreaDetailTextureSize(gObjectShadowsRenderMultiplier.mfCurrent);
	mObjectShadowsTexture.Create(
	{
		.textureFlags = {TextureFlags::kRenderPass},
		.name = "ObjectShadows",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatObjectShadows,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iObjectShadowsRenderTextureX), .height = static_cast<uint32_t>(iObjectShadowsRenderTextureY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.vkRenderPassAttachmentLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.vkRenderPassFinalImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.vkRenderPassClearColorValue = {0.0f, 0.0f, 0.0f, 0.0f},
		.eTextureLayout = TextureLayout::kShaderReadOnly,
		.vkRenderPassDestinationStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
	});

	auto [iObjectShadowsBlurTextureX, iObjectShadowsBlurTextureY] = TextureManager::ExtraAreaDetailTextureSize(gObjectShadowsBlurMultiplier.mfCurrent);
	TextureInfo objectShadowsBlurTextureInfo
	{
		.textureFlags = {},
		.name = "ObjectShadowsBlur",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatObjectShadows,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iObjectShadowsBlurTextureX), .height = static_cast<uint32_t>(iObjectShadowsBlurTextureY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};
	mObjectShadowsBlurTexture.Create(objectShadowsBlurTextureInfo);
	objectShadowsBlurTextureInfo.name = "ObjectShadowsBlurIntermediate";
	mObjectShadowsBlurIntermediateTexture.Create(objectShadowsBlurTextureInfo);
}

void RenderTargetTextures::CreateTerrainTextures()
{
	if constexpr (kbDebugPrintf)
	{
		mLogTexture.Create(
		{
			.textureFlags = {TextureFlags::kRenderPass},
			.name = "Log",
			.vkImageCreateFlags = 0,
			.vkFormat = VK_FORMAT_R8G8B8A8_UNORM,
			.vkExtent3D = VkExtent3D {.width = 32, .height = 32, .depth = 1},
			.iMipLevels = 1,
			.iArrayLayers = 1,
			.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
			.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
			.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
			.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
			.vkRenderPassAttachmentLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
			.vkRenderPassFinalImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			.vkRenderPassClearColorValue = {0.0f, 0.0f, 0.0f, 1.0f},
			.eTextureLayout = TextureLayout::kShaderReadOnly,
		});
	}

	auto [iTerrainElevationTextureX, iTerrainElevationTextureY] = TextureManager::DetailTextureSize(gTerrainElevationTextureMultiplier.mfCurrent);
	mTerrainElevationTexture.Create(
	{
		.textureFlags = {TextureFlags::kRenderPass},
		.name = "Elevation",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatTerrainElevationComposite,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iTerrainElevationTextureX), .height = static_cast<uint32_t>(iTerrainElevationTextureY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.vkRenderPassAttachmentLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.vkRenderPassFinalImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.vkRenderPassClearColorValue = {gpIslandTerrain->mfSeaFloorElevation, -common::kfShoreSdfMaxMeters, -common::kfShoreSdfMaxMeters, 0.0f},
		.eTextureLayout = TextureLayout::kShaderReadOnly,
		.vkRenderPassDestinationStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
	});
}

// TextureInfo keeps the name view and Vulkan object naming reads its data(), so per-pass names need static storage.
constexpr std::string_view kpCombineNames[3] {"CombineRed", "CombineGreen", "CombineBlue"};
constexpr std::string_view kAmbientCombineName = "CombineAmbient";
constexpr std::string_view kpHistoryNames[3] {"LightingHistoryRed", "LightingHistoryGreen", "LightingHistoryBlue"};
static std::string sppSpreadNames[shaders::kiMaxSpreadPasses][3];
static std::string sppSpreadOnlyNames[shaders::kiMaxSpreadPasses][3];

void RenderTargetTextures::DestroyLightingTextures()
{
	miDebugTextureCount = 0;

	for (int64_t i = 0; i < 3; ++i)
	{
		mpCombineTextures[i].Destroy();
		mpLightingHistoryTextures[i].Destroy();
	}
	mAmbientCombineTexture.Destroy();

	for (VkFramebuffer vkFramebuffer : mSpreadVkFramebuffers)
	{
		if (vkFramebuffer != VK_NULL_HANDLE)
		{
			vkDestroyFramebuffer(gpDeviceManager->mVkDevice, vkFramebuffer, nullptr);
		}
	}
	mSpreadVkFramebuffers.clear();
	mSpreadTextures.clear();
	mSpreadOnlyTextures.clear();

	if (mSpreadVkRenderPass != VK_NULL_HANDLE)
	{
		vkDestroyRenderPass(gpDeviceManager->mVkDevice, mSpreadVkRenderPass, nullptr);
		mSpreadVkRenderPass = VK_NULL_HANDLE;
	}

	if (mLightingVkFramebuffer != VK_NULL_HANDLE)
	{
		vkDestroyFramebuffer(gpDeviceManager->mVkDevice, mLightingVkFramebuffer, nullptr);
		mLightingVkFramebuffer = VK_NULL_HANDLE;
		vkDestroyRenderPass(gpDeviceManager->mVkDevice, mLightingVkRenderPass, nullptr);
		mLightingVkRenderPass = VK_NULL_HANDLE;
	}
}

void RenderTargetTextures::CreateLightingTextures()
{
	DestroyLightingTextures();

	float fSpreadMultiplierStart = gSpreadTextureMultiplierStart.mfCurrent;
	float fSpreadMultiplierEnd = gSpreadTextureMultiplierEnd.mfCurrent;
	int64_t iPassCount = gSpreadPassCount.Get<int64_t>();
	ASSERT(iPassCount >= 1 && iPassCount <= shaders::kiMaxSpreadPasses);
	auto [iSpreadPassZeroX, iSpreadPassZeroY] = TextureManager::ExtraAreaDetailTextureSize(fSpreadMultiplierStart);
	[[maybe_unused]] auto [iDesiredDepositX, iDesiredDepositY] = TextureManager::ExtraAreaDetailTextureSize(gLightingDepositTextureMultiplier.mfCurrent);
	int64_t iLimit = static_cast<int64_t>(gpInstanceManager->mVkPhysicalDeviceProperties.limits.maxImageDimension2D);
	int64_t iMaxScale = std::min(iLimit / iSpreadPassZeroX, iLimit / iSpreadPassZeroY);
	int64_t iMaxMipExponent = static_cast<int64_t>(std::bit_width(static_cast<uint64_t>(iMaxScale))) - 1;
	float fDesiredRatio = static_cast<float>(iDesiredDepositX) / static_cast<float>(iSpreadPassZeroX);
	int64_t iDesiredMipExponent = fDesiredRatio > 1.0f ? static_cast<int64_t>(std::lround(std::log2(fDesiredRatio))) : 0i64;
	int64_t iMipExponent = std::clamp(iDesiredMipExponent, 0i64, iMaxMipExponent);
	// Size deposit to an exact 2^k multiple of spread pass 0 with k+1 mips so every mip blit is an exact 2:1 box average landing 1:1 on pass 0.
	int64_t iLightingTextureX = iSpreadPassZeroX << iMipExponent;
	int64_t iLightingTextureY = iSpreadPassZeroY << iMipExponent;
	int64_t iLightingMipLevels = iMipExponent + 1;
	bool bGenerateDepositMips = iLightingMipLevels > 1;
	// Create 3 lighting textures without individual render passes
	TextureInfo lightingTextureInfo
	{
		.textureFlags = {},
		.name = "RedLighting",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatLighting,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iLightingTextureX), .height = static_cast<uint32_t>(iLightingTextureY), .depth = 1},
		.iMipLevels = iLightingMipLevels,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, // TRANSFER_SRC: mip blits + agent dump_render_target; TRANSFER_DST: mip blits + ClearLightingTextures
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};
	mpLightingTextures[0].Create(lightingTextureInfo);
	lightingTextureInfo.name = "GreenLighting";
	mpLightingTextures[1].Create(lightingTextureInfo);
	lightingTextureInfo.name = "BlueLighting";
	mpLightingTextures[2].Create(lightingTextureInfo);

	VkAttachmentDescription pVkAttachmentDescriptions[3] {};
	for (VkAttachmentDescription& rVkAttachmentDescription : pVkAttachmentDescriptions)
	{
		rVkAttachmentDescription = VkAttachmentDescription
		{
			.flags = 0,
			.format = shaders::kVkFormatLighting,
			.samples = VK_SAMPLE_COUNT_1_BIT,
			.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
			.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
			.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
			.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
			.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
			.finalLayout = bGenerateDepositMips ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		};
	}
	VkAttachmentReference pVkAttachmentReferences[3]
	{
		{.attachment = 0, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
		{.attachment = 1, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
		{.attachment = 2, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
	};
	VkSubpassDescription vkSubpassDescription
	{
		.flags = 0,
		.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
		.inputAttachmentCount = 0,
		.pInputAttachments = nullptr,
		.colorAttachmentCount = 3,
		.pColorAttachments = pVkAttachmentReferences,
		.pResolveAttachments = nullptr,
		.pDepthStencilAttachment = nullptr,
		.preserveAttachmentCount = 0,
		.pPreserveAttachments = nullptr,
	};
	// The UNDEFINED transition and clear must wait for the previous frame's shader reads of these shared textures: the implicit
	// external dependency the spec supplies is TOP_OF_PIPE/0 and orders nothing, and frames overlap up to the swapchain image count.
	VkSubpassDependency pVkSubpassDependencies[2]
	{
		{
			.srcSubpass = VK_SUBPASS_EXTERNAL,
			.dstSubpass = 0,
			.srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
			.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
			.srcAccessMask = 0, // Write-after-read needs execution ordering only
			.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
			.dependencyFlags = 0,
		},
		{
			.srcSubpass = 0,
			.dstSubpass = VK_SUBPASS_EXTERNAL,
			.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
			.dstStageMask = static_cast<VkPipelineStageFlags>(bGenerateDepositMips ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT),
			.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
			.dstAccessMask = static_cast<VkAccessFlags>(bGenerateDepositMips ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_SHADER_READ_BIT),
			.dependencyFlags = 0,
		},
	};
	VkRenderPassCreateInfo vkRenderPassCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
		.pNext = nullptr,
		.flags = 0,
		.attachmentCount = static_cast<uint32_t>(std::size(pVkAttachmentDescriptions)),
		.pAttachments = pVkAttachmentDescriptions,
		.subpassCount = 1,
		.pSubpasses = &vkSubpassDescription,
		.dependencyCount = static_cast<uint32_t>(std::size(pVkSubpassDependencies)),
		.pDependencies = pVkSubpassDependencies,
	};
	CHECK_VK(vkCreateRenderPass(gpDeviceManager->mVkDevice, &vkRenderPassCreateInfo, nullptr, &mLightingVkRenderPass));
	VkName(VK_OBJECT_TYPE_RENDER_PASS, mLightingVkRenderPass, "LightingMRT");

	VkImageView pVkImageViews[3] {};
	for (int64_t i = 0; i < 3; ++i)
	{
		pVkImageViews[i] = mpLightingTextures[i].mStorageVkImageView != VK_NULL_HANDLE ? mpLightingTextures[i].mStorageVkImageView : mpLightingTextures[i].mVkImageView;
	}
	VkFramebufferCreateInfo vkFramebufferCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
		.pNext = nullptr,
		.flags = 0,
		.renderPass = mLightingVkRenderPass,
		.attachmentCount = static_cast<uint32_t>(std::size(pVkImageViews)),
		.pAttachments = pVkImageViews,
		.width = static_cast<uint32_t>(iLightingTextureX),
		.height = static_cast<uint32_t>(iLightingTextureY),
		.layers = 1,
	};
	CHECK_VK(vkCreateFramebuffer(gpDeviceManager->mVkDevice, &vkFramebufferCreateInfo, nullptr, &mLightingVkFramebuffer));
	VkName(VK_OBJECT_TYPE_FRAMEBUFFER, mLightingVkFramebuffer, "LightingMRT");

	// Size all spread containers up front before creating textures or taking element addresses.
	mSpreadTextures = std::vector<std::array<Texture, 3>>(iPassCount);
	mSpreadOnlyTextures = std::vector<std::array<Texture, 3>>(iPassCount);
	mSpreadVkFramebuffers.assign(iPassCount, VK_NULL_HANDLE);
	static constexpr std::string_view kpColorNames[3] {"Red", "Green", "Blue"};
	for (int64_t i = 0; i < iPassCount; ++i)
	{
		float fInterpolationFraction = (iPassCount > 1) ? static_cast<float>(i) / static_cast<float>(iPassCount - 1) : 0.0f;
		float fMultiplier = fSpreadMultiplierStart + fInterpolationFraction * (fSpreadMultiplierEnd - fSpreadMultiplierStart);
		auto [iPassX, iPassY] = i == 0 ? std::make_tuple(iSpreadPassZeroX, iSpreadPassZeroY) : TextureManager::ExtraAreaDetailTextureSize(fMultiplier);
		for (int64_t j = 0; j < 3; ++j)
		{
			sppSpreadNames[i][j] = std::format("Spread{}_{}", kpColorNames[j], i);
			mSpreadTextures.at(i)[j].Create(TextureInfo
			{
				.textureFlags = {},
				.name = sppSpreadNames[i][j],
				.vkImageCreateFlags = 0,
				.vkFormat = shaders::kVkFormatLighting,
				.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iPassX), .height = static_cast<uint32_t>(iPassY), .depth = 1},
				.iMipLevels = 1,
				.iArrayLayers = 1,
				.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
				.vkImageUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, // TRANSFER_SRC: agent dump_render_target readback; TRANSFER_DST: ClearLightingTextures
				.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
				.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
				.eTextureLayout = TextureLayout::kShaderReadOnly,
			});
			sppSpreadOnlyNames[i][j] = std::format("SpreadOnly{}_{}", kpColorNames[j], i);
			mSpreadOnlyTextures.at(i)[j].Create(TextureInfo
			{
				.textureFlags = {},
				.name = sppSpreadOnlyNames[i][j],
				.vkImageCreateFlags = 0,
				.vkFormat = shaders::kVkFormatLighting,
				.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iPassX), .height = static_cast<uint32_t>(iPassY), .depth = 1},
				.iMipLevels = 1,
				.iArrayLayers = 1,
				.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
				.vkImageUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
				.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
				.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
				.eTextureLayout = TextureLayout::kShaderReadOnly,
			});
		}
	}

	// Locations 0–2: accumulated (fed to next spread pass). Locations 3–5: spread-only (read by combine).
	VkAttachmentDescription pVkSpreadAttachmentDescriptions[6] {};
	VkAttachmentReference pVkSpreadAttachmentReferences[6] {};
	for (int64_t i = 0; i < 6; ++i)
	{
		pVkSpreadAttachmentDescriptions[i] = VkAttachmentDescription
		{
			.flags = 0,
			.format = shaders::kVkFormatLighting,
			.samples = VK_SAMPLE_COUNT_1_BIT,
			.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
			.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
			.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
			.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
			.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
			.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		};
		pVkSpreadAttachmentReferences[i] = {.attachment = static_cast<uint32_t>(i), .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
	}
	VkSubpassDescription vkSpreadSubpassDescription
	{
		.flags = 0,
		.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
		.inputAttachmentCount = 0,
		.pInputAttachments = nullptr,
		.colorAttachmentCount = 6,
		.pColorAttachments = pVkSpreadAttachmentReferences,
		.pResolveAttachments = nullptr,
		.pDepthStencilAttachment = nullptr,
		.preserveAttachmentCount = 0,
		.pPreserveAttachments = nullptr,
	};
	// The UNDEFINED transition and clear must wait for the previous frame's shader reads of these shared textures: the implicit
	// external dependency the spec supplies is TOP_OF_PIPE/0 and orders nothing, and frames overlap up to the swapchain image count.
	VkSubpassDependency pVkSpreadSubpassDependencies[2]
	{
		{
			.srcSubpass = VK_SUBPASS_EXTERNAL,
			.dstSubpass = 0,
			.srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
			.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
			.srcAccessMask = 0, // Write-after-read needs execution ordering only
			.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
			.dependencyFlags = 0,
		},
		{
			.srcSubpass = 0,
			.dstSubpass = VK_SUBPASS_EXTERNAL,
			.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
			.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
			.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
			.dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
			.dependencyFlags = 0,
		},
	};
	VkRenderPassCreateInfo vkSpreadRenderPassCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
		.pNext = nullptr,
		.flags = 0,
		.attachmentCount = static_cast<uint32_t>(std::size(pVkSpreadAttachmentDescriptions)),
		.pAttachments = pVkSpreadAttachmentDescriptions,
		.subpassCount = 1,
		.pSubpasses = &vkSpreadSubpassDescription,
		.dependencyCount = static_cast<uint32_t>(std::size(pVkSpreadSubpassDependencies)),
		.pDependencies = pVkSpreadSubpassDependencies,
	};
	CHECK_VK(vkCreateRenderPass(gpDeviceManager->mVkDevice, &vkSpreadRenderPassCreateInfo, nullptr, &mSpreadVkRenderPass));
	VkName(VK_OBJECT_TYPE_RENDER_PASS, mSpreadVkRenderPass, "SpreadMRT");

	for (int64_t i = 0; i < iPassCount; ++i)
	{
		VkImageView pVkSpreadImageViews[6]
		{
			mSpreadTextures.at(i)[0].mVkImageView,
			mSpreadTextures.at(i)[1].mVkImageView,
			mSpreadTextures.at(i)[2].mVkImageView,
			mSpreadOnlyTextures.at(i)[0].mVkImageView,
			mSpreadOnlyTextures.at(i)[1].mVkImageView,
			mSpreadOnlyTextures.at(i)[2].mVkImageView,
		};
		VkFramebufferCreateInfo vkSpreadFramebufferCreateInfo
		{
			.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
			.pNext = nullptr,
			.flags = 0,
			.renderPass = mSpreadVkRenderPass,
			.attachmentCount = static_cast<uint32_t>(std::size(pVkSpreadImageViews)),
			.pAttachments = pVkSpreadImageViews,
			.width = mSpreadTextures.at(i)[0].mInfo.vkExtent3D.width,
			.height = mSpreadTextures.at(i)[0].mInfo.vkExtent3D.height,
			.layers = 1,
		};
		CHECK_VK(vkCreateFramebuffer(gpDeviceManager->mVkDevice, &vkSpreadFramebufferCreateInfo, nullptr, &mSpreadVkFramebuffers.at(i)));
		VkName(VK_OBJECT_TYPE_FRAMEBUFFER, mSpreadVkFramebuffers.at(i), std::format("SpreadMRT_{}", i).c_str());
	}

	// LightingTemporal.comp blends last-refresh history into the tone-mapped UNORM directional outputs in place.
	// LightingHistoryCopy.comp copies the result to history and derives the ambient target.
	auto [iCombineX, iCombineY] = TextureManager::ExtraAreaDetailTextureSize(std::max(fSpreadMultiplierStart, fSpreadMultiplierEnd));
	// TRANSFER_SRC: agent dump_render_target readback; TRANSFER_DST: ClearLightingTextures.
	TextureInfo combineTextureInfo
	{
		.textureFlags = {},
		.name = kpCombineNames[0],
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatCombine,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iCombineX), .height = static_cast<uint32_t>(iCombineY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};

	for (int64_t i = 0; i < 3; ++i)
	{
		combineTextureInfo.name = kpCombineNames[i];
		mpCombineTextures[i].Create(combineTextureInfo);
		combineTextureInfo.name = kpHistoryNames[i];
		mpLightingHistoryTextures[i].Create(combineTextureInfo);
	}
	combineTextureInfo.name = kAmbientCombineName;
	mAmbientCombineTexture.Create(combineTextureInfo);

	ClearLightingTextures();

	// Final output points to combine textures (tone-mapped UNORM)
	for (int64_t i = 0; i < 3; ++i)
	{
		mppLightingFinalTextures[i] = &mpCombineTextures[i];
		mppLightingDepositTextures[i] = &mpLightingTextures[i];
	}

	RegisterDebugTextures();
}

void RenderTargetTextures::RegisterDebugTextures()
{
	int64_t iPassCount = std::ssize(mSpreadTextures);

	// Terrain.frag samples color/normal/AO directly from bindless per-island textures.
	static constexpr int64_t kiTerrainDebugSlotCount = 1;
	mppDebugTextures[0] = &mTerrainElevationTexture;
	mppDebugTexturesB[0] = &mTerrainElevationTexture;
	mppDebugTexturesC[0] = &mTerrainElevationTexture;
	mpiDebugTextureFormats[0] = shaders::kiDebugTextureFormatTerrainElevation;

	mppDebugTextures[kiTerrainDebugSlotCount + 0] = &mpLightingTextures[0];
	mppDebugTexturesB[kiTerrainDebugSlotCount + 0] = &mpLightingTextures[0];
	mppDebugTexturesC[kiTerrainDebugSlotCount + 0] = &mpLightingTextures[0];
	mpiDebugTextureFormats[kiTerrainDebugSlotCount + 0] = shaders::kiDebugTextureFormatFloat16LinearVisibleArea;

	mppDebugTextures[kiTerrainDebugSlotCount + 1] = &mpLightingTextures[0];
	mppDebugTexturesB[kiTerrainDebugSlotCount + 1] = &mpLightingTextures[0];
	mppDebugTexturesC[kiTerrainDebugSlotCount + 1] = &mpLightingTextures[0];
	mpiDebugTextureFormats[kiTerrainDebugSlotCount + 1] = shaders::kiDebugTextureFormatFloat16DepositDirectionCombined;

	for (int64_t i = 0; i < iPassCount; ++i)
	{
		int64_t iSlot = kiTerrainDebugSlotCount + 2 + i;
		mppDebugTextures[iSlot] = &mSpreadTextures.at(i)[0];
		mppDebugTexturesB[iSlot] = &mSpreadTextures.at(i)[1];
		mppDebugTexturesC[iSlot] = &mSpreadTextures.at(i)[2];
		mpiDebugTextureFormats[iSlot] = shaders::kiDebugTextureFormatFloat16SpreadDirectionCombined;
	}

	int64_t iCombineSlot = kiTerrainDebugSlotCount + 2 + iPassCount;
	mppDebugTextures[iCombineSlot] = &mpCombineTextures[0];
	mppDebugTexturesB[iCombineSlot] = &mpCombineTextures[0];
	mppDebugTexturesC[iCombineSlot] = &mpCombineTextures[0];
	mpiDebugTextureFormats[iCombineSlot] = shaders::kiDebugTextureFormatUnormLightingDirectional;

	miDebugTextureCount = kiTerrainDebugSlotCount + 3 + iPassCount;

	// Overwrite unused tail slots unconditionally so shrinking pass count leaves no pointers to destroyed spread textures.
	for (int64_t i = miDebugTextureCount; i < shaders::kiMaxDebugTextures; ++i)
	{
		mppDebugTextures[i] = &mpLightingTextures[0];
		mppDebugTexturesB[i] = &mpLightingTextures[0];
		mppDebugTexturesC[i] = &mpLightingTextures[0];
	}

	if (gDebugTextureIndex.mfCurrent >= static_cast<float>(miDebugTextureCount))
	{
		gDebugTextureIndex.Set(static_cast<float>(miDebugTextureCount - 1));
	}
}

} // namespace engine

#endif // defined(BT_CLIENT)
