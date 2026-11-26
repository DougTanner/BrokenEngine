#if defined(BT_CLIENT)

#include "RenderTargetTextures.h"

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
	// Both water pipelines sample Gerstner displacement and normals computed by WaterDisplacement.comp.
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

	TextureInfo complexTextureInfo
	{
		.textureFlags = {},
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatWaterFftComplex,
		.vkExtent3D = {.width = shaders::kiWaterFftSize, .height = shaders::kiWaterFftSize, .depth = 1},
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
		.vkExtent3D = {.width = shaders::kiWaterFftSize, .height = shaders::kiWaterFftSize, .depth = 1},
		.iMipLevels = shaders::kiWaterFftMipLevels,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};

	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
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

void RenderTargetTextures::CreateWaterFoamTextures()
{
	gbWaterFoamReset = true;
	int64_t iWidth = gWaterFoamTextureSize.Get<int64_t>();
	int64_t iHeight = iWidth / 2;
	int64_t iMipLevels = static_cast<int64_t>(std::bit_width(static_cast<uint32_t>(iWidth)));
	TextureInfo foamTextureInfo
	{
		.textureFlags = {},
		.name = "WaterFoamCurrent",
		.vkImageCreateFlags = 0,
		.vkFormat = shaders::kVkFormatWaterFoam,
		.vkExtent3D = {.width = static_cast<uint32_t>(iWidth), .height = static_cast<uint32_t>(iHeight), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	};
	mWaterFoamCurrentTexture.Create(foamTextureInfo);
	foamTextureInfo.name = "WaterFoamHistory";
	foamTextureInfo.iMipLevels = iMipLevels;
	foamTextureInfo.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	mWaterFoamHistoryTexture.Create(foamTextureInfo);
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
	int64_t iPassCount = static_cast<int64_t>(gSpreadPassCount.mfCurrent);
	OneShotCommandBuffer oneShotCommandBuffer;
	for (Texture& rLightingTexture : mpLightingTextures)
	{
		rLightingTexture.RecordClearColor(oneShotCommandBuffer.mVkCommandBuffer);
	}
	for (int64_t i = 0; i < iPassCount; ++i)
	{
		for (Texture& rSpreadTexture : mpSpreadTextures[i])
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
		.vkFormat = shaders::kVkFormatElevation,
		.vkExtent3D = VkExtent3D {.width = static_cast<uint32_t>(iTerrainElevationTextureX), .height = static_cast<uint32_t>(iTerrainElevationTextureY), .depth = 1},
		.iMipLevels = 1,
		.iArrayLayers = 1,
		.vkSampleCountFlagBits = VK_SAMPLE_COUNT_1_BIT,
		.vkImageUsageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, // TRANSFER_SRC: agent dump_render_target readback
		.vkImageViewType = VK_IMAGE_VIEW_TYPE_2D,
		.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT,
		.vkRenderPassAttachmentLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.vkRenderPassFinalImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.vkRenderPassClearColorValue = {gpIslandTerrain->mfSeaFloorElevation, 0.0f, 0.0f, 1.0f},
		.eTextureLayout = TextureLayout::kShaderReadOnly,
	});
}

} // namespace engine

#endif // defined(BT_CLIENT)
