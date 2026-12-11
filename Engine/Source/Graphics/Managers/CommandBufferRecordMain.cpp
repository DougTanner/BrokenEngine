#if defined(BT_CLIENT)

#include "CommandBufferRecordMain.h"

#include "Frame/IslandTerrain.h"
#include "Graphics/Islands.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/LightingWrappersBase.h"
#include "CommandBufferManager.h"

namespace engine
{

static VkImageBlit MakeAdjacentMipBlit(int64_t iDestinationMip, int64_t iSourceWidth, int64_t iSourceHeight, int64_t iDestinationWidth, int64_t iDestinationHeight, int64_t iLayerCount)
{
	return
	{
		.srcSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = static_cast<uint32_t>(iDestinationMip - 1), .baseArrayLayer = 0, .layerCount = static_cast<uint32_t>(iLayerCount)},
		.srcOffsets =
		{
			{.x = 0, .y = 0, .z = 0},
			{.x = static_cast<int32_t>(iSourceWidth), .y = static_cast<int32_t>(iSourceHeight), .z = 1},
		},
		.dstSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = static_cast<uint32_t>(iDestinationMip), .baseArrayLayer = 0, .layerCount = static_cast<uint32_t>(iLayerCount)},
		.dstOffsets =
		{
			{.x = 0, .y = 0, .z = 0},
			{.x = static_cast<int32_t>(iDestinationWidth), .y = static_cast<int32_t>(iDestinationHeight), .z = 1},
		},
	};
}

void CommandBufferRecordMain::Record(int64_t iFramebuffer)
{
	CommandBuffers& rCommandBuffers = gpCommandBufferManager->mPerFramebufferCommandBuffers.at(iFramebuffer);
	int64_t iCommandBuffer = iFramebuffer;

	VkCommandBufferBeginInfo vkCommandBufferBeginInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.pNext = nullptr,
		.flags = 0,
		.pInheritanceInfo = nullptr,
	};

	VkCommandBuffer vkCommandBuffer = rCommandBuffers.mMainVkCommandBuffer;
	CHECK_VK(vkBeginCommandBuffer(vkCommandBuffer, &vkCommandBufferBeginInfo));
	gpProfileManager->ResetQueryPools(iCommandBuffer, vkCommandBuffer, kGpuTimerMain, kGpuTimerUiRender);

	if constexpr (kbDebugPrintf)
	{
		gpTextureManager->mRenderTargetTextures.mLogTexture.RecordBeginRenderPass(vkCommandBuffer);
		gpPipelineManager->mpPipelines[kPipelineLog].RecordDraw(iCommandBuffer, vkCommandBuffer, 1, 0, {static_cast<float>(iCommandBuffer), 0.0f, 0.0f, 0.0f});
		vkCmdEndRenderPass(vkCommandBuffer);
	}

	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerMain);

	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerMainUniformCopy);
	gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).RecordCopy(vkCommandBuffer);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerMainUniformCopy);

	if (gLightingEnabled.Get<bool>())
	{
		RecordLightingDeposit(vkCommandBuffer, iCommandBuffer);
		RecordLightingSpreadPipeline(vkCommandBuffer, iCommandBuffer);
	}
	RecordSmokeEmit(vkCommandBuffer, iCommandBuffer);
	RecordWindDeposits(vkCommandBuffer, iCommandBuffer);
	RecordObjectShadows(vkCommandBuffer, iCommandBuffer);
	RecordObjectShadowsBlur(vkCommandBuffer, iCommandBuffer);
	RecordWaterFft(vkCommandBuffer, iCommandBuffer);
	RecordWaterDisplacement(vkCommandBuffer, iCommandBuffer);
	RecordWaterFoam(vkCommandBuffer, iCommandBuffer);

	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerMain);

	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerImage);
	RecordImageRenderPass(vkCommandBuffer, iCommandBuffer);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerImage);

	CHECK_VK(vkEndCommandBuffer(vkCommandBuffer));
}

void CommandBufferRecordMain::RecordLightingDeposit(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingDeposit);

	RenderTargetTextures& rRenderTargetTextures = gpTextureManager->mRenderTargetTextures;
	VkClearValue pVkClearValues[3] {};
	VkRenderPassBeginInfo vkRenderPassBeginInfo
	{
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
		.pNext = nullptr,
		.renderPass = rRenderTargetTextures.mLightingVkRenderPass,
		.framebuffer = rRenderTargetTextures.mLightingVkFramebuffer,
		.renderArea = {.offset = {.x = 0, .y = 0}, .extent = {.width = rRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D.width, .height = rRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D.height}},
		.clearValueCount = static_cast<uint32_t>(std::size(pVkClearValues)),
		.pClearValues = pVkClearValues,
	};
	vkCmdBeginRenderPass(vkCommandBuffer, &vkRenderPassBeginInfo, VK_SUBPASS_CONTENTS_INLINE);
	for (DynamicPipelineType eType : DynamicPipelines::kpeLightingDepositPipelineTypes)
	{
		for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[eType])
		{
			pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(shaders::kiAreaSelectorLighting), 0.0f, 0.0f, 0.0f});
		}
	}
	vkCmdEndRenderPass(vkCommandBuffer);

	// When deposit has multiple mips, generate linear mips 1..L-1 in place from mip 0 (which exited the render pass in
	// TRANSFER_SRC_OPTIMAL) and return every mip to SHADER_READ_ONLY_OPTIMAL; a 1-mip deposit exits directly in SHADER_READ_ONLY_OPTIMAL.
	int64_t iMipLevels = rRenderTargetTextures.mpLightingTextures[0].mInfo.iMipLevels;
	if (iMipLevels > 1)
	{
		int64_t iWidth = static_cast<int64_t>(rRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D.width);
		int64_t iHeight = static_cast<int64_t>(rRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D.height);
		auto MakeBarrier = [](VkImage vkImage, int64_t iBaseMip, int64_t iLevelCount, VkImageLayout vkOldLayout, VkImageLayout vkNewLayout, VkAccessFlags vkSourceAccess, VkAccessFlags vkDestinationAccess) -> VkImageMemoryBarrier
		{
			return
			{
				.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
				.pNext = nullptr,
				.srcAccessMask = vkSourceAccess,
				.dstAccessMask = vkDestinationAccess,
				.oldLayout = vkOldLayout,
				.newLayout = vkNewLayout,
				.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
				.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
				.image = vkImage,
				.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .baseMipLevel = static_cast<uint32_t>(iBaseMip), .levelCount = static_cast<uint32_t>(iLevelCount), .baseArrayLayer = 0, .layerCount = 1},
			};
		};
		auto TransitionDepositMips = [&](int64_t iBaseMip, int64_t iLevelCount, VkImageLayout vkOldLayout, VkImageLayout vkNewLayout, VkAccessFlags vkSourceAccess, VkAccessFlags vkDestinationAccess, VkPipelineStageFlags vkSourceStage, VkPipelineStageFlags vkDestinationStage)
		{
			VkImageMemoryBarrier pVkBarriers[3] {};
			for (int64_t j = 0; j < 3; ++j)
			{
				pVkBarriers[j] = MakeBarrier(rRenderTargetTextures.mpLightingTextures[j].mVkImage, iBaseMip, iLevelCount, vkOldLayout, vkNewLayout, vkSourceAccess, vkDestinationAccess);
			}
			vkCmdPipelineBarrier(vkCommandBuffer, vkSourceStage, vkDestinationStage, 0, 0, nullptr, 0, nullptr, static_cast<uint32_t>(std::size(pVkBarriers)), pVkBarriers);
		};

		TransitionDepositMips(1, iMipLevels - 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
		for (int64_t i = 1; i < iMipLevels; ++i)
		{
			if (i > 1)
			{
				TransitionDepositMips(i - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
			}
			int64_t iNextWidth = iWidth / 2;
			int64_t iNextHeight = iHeight / 2;
			VkImageBlit vkBlit = MakeAdjacentMipBlit(i, iWidth, iHeight, iNextWidth, iNextHeight, 1);
			for (const Texture& rTexture : rRenderTargetTextures.mpLightingTextures)
			{
				vkCmdBlitImage(vkCommandBuffer, rTexture.mVkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rTexture.mVkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &vkBlit, VK_FILTER_LINEAR);
			}
			iWidth = iNextWidth;
			iHeight = iNextHeight;
		}

		VkImageMemoryBarrier pVkFinalBarriers[6] {};
		for (int64_t j = 0; j < 3; ++j)
		{
			VkImage vkImage = rRenderTargetTextures.mpLightingTextures[j].mVkImage;
			pVkFinalBarriers[j * 2] = MakeBarrier(vkImage, 0, iMipLevels - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
			pVkFinalBarriers[j * 2 + 1] = MakeBarrier(vkImage, iMipLevels - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
		}
		vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, static_cast<uint32_t>(std::size(pVkFinalBarriers)), pVkFinalBarriers);
	}

	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingDeposit);
}

void CommandBufferRecordMain::RecordLightingSpreadPipeline(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	RenderTargetTextures& rRenderTargetTextures = gpTextureManager->mRenderTargetTextures;

	VkMemoryBarrier vkComputeBarrier
	{
		.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
		.pNext = nullptr,
		.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
		.dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
	};

	// Phase 1: Radial spread passes (fragment shader with MRT, chained: deposit → spread[0] → spread[1] → ...)
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingSpread);
	{
		int64_t iSpreadPassCount = std::ssize(rRenderTargetTextures.mSpreadTextures);
		VkMemoryBarrier vkSpreadBarrier
		{
			.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
			.pNext = nullptr,
			.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
			.dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
		};

		for (int64_t i = 0; i < iSpreadPassCount; ++i)
		{
			int64_t iPassWidth = rRenderTargetTextures.mSpreadTextures.at(i)[0].mInfo.vkExtent3D.width;
			int64_t iPassHeight = rRenderTargetTextures.mSpreadTextures.at(i)[0].mInfo.vkExtent3D.height;
			VkClearValue pVkSpreadClearValues[6] {};
			VkRenderPassBeginInfo vkSpreadRenderPassBeginInfo
			{
				.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
				.pNext = nullptr,
				.renderPass = rRenderTargetTextures.mSpreadVkRenderPass,
				.framebuffer = rRenderTargetTextures.mSpreadVkFramebuffers.at(i),
				.renderArea = {.offset = {.x = 0, .y = 0}, .extent = {.width = static_cast<uint32_t>(iPassWidth), .height = static_cast<uint32_t>(iPassHeight)}},
				.clearValueCount = static_cast<uint32_t>(std::size(pVkSpreadClearValues)),
				.pClearValues = pVkSpreadClearValues,
			};
			// RenderLightingSpreadIndirect gates this indirect instance count on both gbLightingRefreshFrame and
			// lighting deposit presence. Begin/end and the clear stay unconditional: on a cadence skip or empty
			// refresh, LOAD_OP_CLEAR zeroes all 6 attachments, matching a gather over an all-zero deposit.
			// LightingSpread.frag reads only the pass index (.z).
			vkCmdBeginRenderPass(vkCommandBuffer, &vkSpreadRenderPassBeginInfo, VK_SUBPASS_CONTENTS_INLINE);
			gpPipelineManager->mSpreadPipelines.at(i).RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {0.0f, 0.0f, static_cast<float>(i), 0.0f});
			vkCmdEndRenderPass(vkCommandBuffer);

			// Barrier between spread passes (color attachment write → fragment shader read for next pass)
			if (i < iSpreadPassCount - 1)
			{
				vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &vkSpreadBarrier, 0, nullptr, 0, nullptr);
			}
		}

		// Final barrier: last spread output → combine compute shader read
		vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &vkSpreadBarrier, 0, nullptr, 0, nullptr);
	}
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingSpread);

	// Phase 2: Combine (tone map accumulate float16 → UNORM). The refresh predicate zeroes the indirect dispatch on skipped frames.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingCombine);
	for (Texture& rCombineTexture : rRenderTargetTextures.mpCombineTextures)
	{
		rCombineTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadWrite);
	}
	gpPipelineManager->mCombinePipeline.RecordComputeIndirect(iCommandBuffer, vkCommandBuffer);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingCombine);

	// Phase 3: Temporal accumulation reprojects + EMA-blends the previous directional history into the 3 directional
	// combine outputs in place, then the history-copy compute pipeline publishes the blended result into distinct
	// directional history images and derives the ambient combine target from those finalized values.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingTemporal);
	auto TransitionCombineAndHistory = [&](TextureLayout eCombineNewLayout, TextureLayout eHistoryOldLayout, TextureLayout eHistoryNewLayout)
	{
		for (int64_t j = 0; j < static_cast<int64_t>(std::size(rRenderTargetTextures.mpCombineTextures)); ++j)
		{
			rRenderTargetTextures.mpCombineTextures[j].TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, eCombineNewLayout);
			rRenderTargetTextures.mpLightingHistoryTextures[j].TransitionImageLayout(vkCommandBuffer, eHistoryOldLayout, eHistoryNewLayout);
		}
	};
	TransitionCombineAndHistory(TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadOnly);

	gpPipelineManager->mLightingTemporalPipeline.RecordComputeIndirect(iCommandBuffer, vkCommandBuffer);

	// Same-layout transitions make temporal writes visible to the history-copy shader, whose independent storage outputs
	// preserve temporal's no-sampled/output-alias contract.
	TransitionCombineAndHistory(TextureLayout::kComputeReadWrite, TextureLayout::kComputeReadOnly, TextureLayout::kComputeReadWrite);
	rRenderTargetTextures.mAmbientCombineTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadWrite);
	gpPipelineManager->mLightingHistoryCopyPipeline.RecordComputeIndirect(iCommandBuffer, vkCommandBuffer);

	TransitionCombineAndHistory(TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly);
	rRenderTargetTextures.mAmbientCombineTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerLightingTemporal);

	// Final barrier: compute → fragment (combine textures are now readable by fragment shaders)
	vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &vkComputeBarrier, 0, nullptr, 0, nullptr);
}

void CommandBufferRecordMain::RecordSmokeEmit(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerSmokeEmit);

	Texture& rSmokeTextureOne = gpTextureManager->mRenderTargetTextures.mSmokeTextureOne;
	Texture& rSmokeTextureTwo = gpTextureManager->mRenderTargetTextures.mSmokeTextureTwo;

	// Clear TextureTwo on a Smoke toggle or recreation. Global spread precedes Main, so the next spread refresh drains
	// stale occupancy.
	rSmokeTextureTwo.RecordBeginRenderPass(vkCommandBuffer);
	gpPipelineManager->mpPipelines[kPipelineSmokeClearB].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {0.0f, 0.0f, 0.0f, 0.0f});
	vkCmdEndRenderPass(vkCommandBuffer);

	rSmokeTextureOne.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kColorAttachment);
	rSmokeTextureOne.RecordBeginRenderPass(vkCommandBuffer);
	gpPipelineManager->mpPipelines[kPipelineSmokeClearA].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {0.0f, 0.0f, 0.0f, 0.0f});
	XMFLOAT4 f4DepositPushConstants {static_cast<float>(shaders::kiAreaSelectorSmoke), 0.0f, 0.0f, 0.0f};
	for ([[maybe_unused]] const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineSmokeAxisAligned])
	{
		pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, f4DepositPushConstants);
	}
	for ([[maybe_unused]] const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineSmoke])
	{
		pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, f4DepositPushConstants);
	}
	vkCmdEndRenderPass(vkCommandBuffer);

	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerSmokeEmit);
}

void CommandBufferRecordMain::RecordWindDeposits(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	// Wind-deposit commands stay fixed even when disabled; their disabled-state cost is low.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerWindDeposit);
	gpTextureManager->mRenderTargetTextures.mWindTextureOne.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kColorAttachment);
	gpTextureManager->mRenderTargetTextures.mWindTextureOne.RecordBeginRenderPass(vkCommandBuffer);
	for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositA])
	{
		pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(shaders::kiAreaSelectorSmoke), 0.0f, 0.0f, 0.0f});
	}
	for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositAxisAlignedA])
	{
		pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(shaders::kiAreaSelectorSmoke), 0.0f, 0.0f, 0.0f});
	}
	vkCmdEndRenderPass(vkCommandBuffer);

	gpTextureManager->mRenderTargetTextures.mWindTextureTwo.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kColorAttachment);
	gpTextureManager->mRenderTargetTextures.mWindTextureTwo.RecordBeginRenderPass(vkCommandBuffer);
	for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositB])
	{
		pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(shaders::kiAreaSelectorSmoke), 0.0f, 0.0f, 0.0f});
	}
	for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositAxisAlignedB])
	{
		pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(shaders::kiAreaSelectorSmoke), 0.0f, 0.0f, 0.0f});
	}
	vkCmdEndRenderPass(vkCommandBuffer);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerWindDeposit);
}

void CommandBufferRecordMain::RecordObjectShadows(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	// Object-shadow commands stay fixed across the continuous day cycle, which has no explicit feature toggle; their cost is low.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerObjectShadows);
	gpTextureManager->mRenderTargetTextures.mObjectShadowsTexture.RecordBeginRenderPass(vkCommandBuffer);
	for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpModelPipelineMaps[kDynamicModelPipelineModelShadow])
	{
		pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {0.0f, static_cast<float>(shaders::kiModelRenderingModeShadow), 0.0f, 0.0f}, ModelDrawPass::kOpaque);
	}
	vkCmdEndRenderPass(vkCommandBuffer);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerObjectShadows);
}

void CommandBufferRecordMain::RecordObjectShadowsBlur(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	// Global writes both group counts every frame, Z = 0 on a frame that skips the object-shadow refresh. The transitions
	// still run and keep the blurred texture's contents, which consumers sample until the next refresh.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerObjectShadowsBlur);
	gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurIntermediateTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadWrite);
	gpPipelineManager->mpPipelines[kPipelineObjectShadowsBlurH].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer);
	gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurIntermediateTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, TextureLayout::kComputeReadOnly);
	gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadWrite);
	gpPipelineManager->mpPipelines[kPipelineObjectShadowsBlurV].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer);
	gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly);
	gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurIntermediateTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadOnly, TextureLayout::kShaderReadOnly);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerObjectShadowsBlur);
}

void CommandBufferRecordMain::RecordWaterFft(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	int64_t iActiveCascadeCount = WaterFftActiveCascadeCount();
	if (iActiveCascadeCount == 0)
	{
		return;
	}

	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFft);

	VkMemoryBarrier vkComputeWriteReadBarrier
	{
		.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
		.pNext = nullptr,
		.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
		.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
	};

	// Pass 1: H0 spectrum evaluation (indirectly dispatched as (0, 0, 0) unless spectrum sliders or textures changed).
	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftSpectrumPipelines[i].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(i), 0.0f, 0.0f, 0.0f});
	}
	vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &vkComputeWriteReadBarrier, 0, nullptr, 0, nullptr);

	// Pass 2: Hermitian time evolution and complex-channel packing into ScratchA.
	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftTimeStepPipelines[i].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(i), 0.0f, 0.0f, 0.0f});
	}
	vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &vkComputeWriteReadBarrier, 0, nullptr, 0, nullptr);

	// Pass 3a: Horizontal Stockham radix-2 synthesis IFFT (ScratchA -> ScratchB).
	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftInversePipelines[i].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(i), static_cast<float>(shaders::kiWaterFftInversePassHorizontal), 0.0f, 0.0f});
	}
	vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &vkComputeWriteReadBarrier, 0, nullptr, 0, nullptr);

	// Pass 3b: Vertical Stockham radix-2 synthesis IFFT (ScratchB -> ScratchA).
	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftInversePipelines[i].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(i), static_cast<float>(shaders::kiWaterFftInversePassVertical), 0.0f, 0.0f});
	}

	RenderTargetTextures& rTextures = gpTextureManager->mRenderTargetTextures;
	static constexpr int64_t kiMaxOutputTextureCount = shaders::kiWaterFftCascadeCount * 2;
	int64_t piBaseWidths[shaders::kiWaterFftCascadeCount] {};
	int64_t piMipLevels[shaders::kiWaterFftCascadeCount] {};
	int64_t iMaxMipLevels = 0;
	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		piBaseWidths[i] = static_cast<int64_t>(rTextures.mpWaterFftDisplacementTextures[i].mInfo.vkExtent3D.width);
		piMipLevels[i] = rTextures.mpWaterFftDisplacementTextures[i].mInfo.iMipLevels;
		iMaxMipLevels = std::max(iMaxMipLevels, piMipLevels[i]);
	}
	static constexpr VkPipelineStageFlags kVkFftReadStages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;

	auto TransitionOutputMips = [&](auto&& rRangeForCascade, VkImageLayout vkOldLayout, VkImageLayout vkNewLayout, VkAccessFlags vkSourceAccess, VkAccessFlags vkDestinationAccess, VkPipelineStageFlags vkSourceStage, VkPipelineStageFlags vkDestinationStage)
	{
		VkImageMemoryBarrier pVkBarriers[kiMaxOutputTextureCount] {};
		int64_t iBarrierCount = 0;
		for (int64_t i = 0; i < iActiveCascadeCount; ++i)
		{
			auto [iBaseMip, iLevelCount] = rRangeForCascade(i);
			if (iLevelCount <= 0)
			{
				continue;
			}
			VkImage pVkPair[2] = {rTextures.mpWaterFftDisplacementTextures[i].mVkImage, rTextures.mpWaterFftDerivativesTextures[i].mVkImage};
			for (VkImage vkImage : pVkPair)
			{
				pVkBarriers[iBarrierCount++] =
				{
					.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
					.pNext = nullptr,
					.srcAccessMask = vkSourceAccess,
					.dstAccessMask = vkDestinationAccess,
					.oldLayout = vkOldLayout,
					.newLayout = vkNewLayout,
					.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
					.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
					.image = vkImage,
					.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .baseMipLevel = static_cast<uint32_t>(iBaseMip), .levelCount = static_cast<uint32_t>(iLevelCount), .baseArrayLayer = 0, .layerCount = 1},
				};
			}
		}
		vkCmdPipelineBarrier(vkCommandBuffer, vkSourceStage, vkDestinationStage, 0, 0, nullptr, 0, nullptr, static_cast<uint32_t>(iBarrierCount), pVkBarriers);
	};

	auto MipZero = []([[maybe_unused]] int64_t iCascade)
	{
		return std::pair<int64_t, int64_t> {0, 1};
	};

	// Pass 4: Transition mip 0 of output textures to GENERAL (simultaneously ordering vertical IFFT writes to ScratchA) and merge.
	vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &vkComputeWriteReadBarrier, 0, nullptr, 0, nullptr);
	TransitionOutputMips(MipZero, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT, kVkFftReadStages, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
	for (int64_t i = 0; i < iActiveCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftMergePipelines[i].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(i), 0.0f, 0.0f, 0.0f});
	}

	// In-place mipmap generation per active cascade with per-mip barriers returning all levels to SHADER_READ_ONLY_OPTIMAL.
	TransitionOutputMips(MipZero, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
	TransitionOutputMips([&](int64_t i)
	{
		return std::pair<int64_t, int64_t> {1, piMipLevels[i] - 1};
	}, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, kVkFftReadStages, VK_PIPELINE_STAGE_TRANSFER_BIT);

	for (int64_t iMip = 1; iMip < iMaxMipLevels; ++iMip)
	{
		auto PreviousMipIfActive = [&](int64_t i)
		{
			return std::pair<int64_t, int64_t> {iMip - 1, iMip < piMipLevels[i] ? 1 : 0};
		};
		if (iMip > 1)
		{
			TransitionOutputMips(PreviousMipIfActive, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
		}
		for (int64_t i = 0; i < iActiveCascadeCount; ++i)
		{
			if (iMip >= piMipLevels[i])
			{
				continue;
			}
			int64_t iSourceWidth = piBaseWidths[i] >> (iMip - 1);
			int64_t iDestinationWidth = piBaseWidths[i] >> iMip;
			VkImageBlit vkBlit = MakeAdjacentMipBlit(iMip, iSourceWidth, iSourceWidth, iDestinationWidth, iDestinationWidth, 1);
			VkImage pVkPair[2] = {rTextures.mpWaterFftDisplacementTextures[i].mVkImage, rTextures.mpWaterFftDerivativesTextures[i].mVkImage};
			for (VkImage vkImage : pVkPair)
			{
				vkCmdBlitImage(vkCommandBuffer, vkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &vkBlit, VK_FILTER_LINEAR);
			}
		}
		TransitionOutputMips(PreviousMipIfActive, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, kVkFftReadStages);
	}
	TransitionOutputMips([&](int64_t i)
	{
		return std::pair<int64_t, int64_t> {piMipLevels[i] - 1, 1};
	}, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, kVkFftReadStages);

	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFft);
}

void CommandBufferRecordMain::RecordWaterDisplacement(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	// RGBA16F combined wave displacement and Jacobian normals let Water.vert fetch each result per vertex without summing the low and medium wave bands.
	// RenderWaterMain in WaterMainUniforms.cpp writes indirect dispatch dimensions for the active LOD region; the shader bounds-checks iWaterActiveQuad*.
	// Global renders elevation before Main, and Main waits on Global completion, so the displacement compute sees it.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterDisplacement);
	gpTextureManager->mRenderTargetTextures.mWaterDisplacementTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadWrite);
	gpTextureManager->mRenderTargetTextures.mWaterDisplacementNormalTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kShaderReadOnly, TextureLayout::kComputeReadWrite);
	gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer);
	gpTextureManager->mRenderTargetTextures.mWaterDisplacementTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly);
	gpTextureManager->mRenderTargetTextures.mWaterDisplacementNormalTexture.TransitionImageLayout(vkCommandBuffer, TextureLayout::kComputeReadWrite, TextureLayout::kShaderReadOnly);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterDisplacement);
}

void CommandBufferRecordMain::RecordWaterFoam(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	if (!WaterFoamActive())
	{
		return;
	}

	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFoam);
	Texture& rFoam = gpTextureManager->mRenderTargetTextures.mWaterFoamTexture;
	int64_t iWidth = static_cast<int64_t>(rFoam.mInfo.vkExtent3D.width);
	int64_t iHeight = static_cast<int64_t>(rFoam.mInfo.vkExtent3D.height);
	int64_t iMipLevels = rFoam.mInfo.iMipLevels;
	int64_t iLayerCount = rFoam.mInfo.iArrayLayers;
	auto TransitionFoam = [&](int64_t iMip, int64_t iCount, VkImageLayout vkOldLayout, VkImageLayout vkNewLayout, VkAccessFlags vkSourceAccess, VkAccessFlags vkDestinationAccess, VkPipelineStageFlags vkSourceStage, VkPipelineStageFlags vkDestinationStage)
	{
		VkImageMemoryBarrier vkBarrier
		{
			.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
			.pNext = nullptr,
			.srcAccessMask = vkSourceAccess,
			.dstAccessMask = vkDestinationAccess,
			.oldLayout = vkOldLayout,
			.newLayout = vkNewLayout,
			.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.image = rFoam.mVkImage,
			.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .baseMipLevel = static_cast<uint32_t>(iMip), .levelCount = static_cast<uint32_t>(iCount), .baseArrayLayer = 0, .layerCount = static_cast<uint32_t>(iLayerCount)},
		};
		vkCmdPipelineBarrier(vkCommandBuffer, vkSourceStage, vkDestinationStage, 0, 0, nullptr, 0, nullptr, 1, &vkBarrier);
	};
	static constexpr VkPipelineStageFlags kVkFoamReadStages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;

	// Kept tiles update mip 0 in place, each invocation reading and writing only its own texel.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFoamCompute);
	TransitionFoam(0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, kVkFoamReadStages, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
	gpPipelineManager->mpPipelines[kPipelineWaterFoam].RecordComputeIndirect(iCommandBuffer, vkCommandBuffer);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFoamCompute);

	// Per-layer mips over every layer, with per-mip barriers returning each level to shader-read.
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFoamHistory);
	TransitionFoam(0, 1, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
	TransitionFoam(1, iMipLevels - 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, kVkFoamReadStages, VK_PIPELINE_STAGE_TRANSFER_BIT);
	for (int64_t i = 1; i < iMipLevels; ++i)
	{
		if (i > 1)
		{
			TransitionFoam(i - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
		}
		int64_t iNextWidth = std::max(1i64, iWidth / 2);
		int64_t iNextHeight = std::max(1i64, iHeight / 2);
		VkImageBlit vkBlit = MakeAdjacentMipBlit(i, iWidth, iHeight, iNextWidth, iNextHeight, iLayerCount);
		vkCmdBlitImage(vkCommandBuffer, rFoam.mVkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rFoam.mVkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &vkBlit, VK_FILTER_LINEAR);
		TransitionFoam(i - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, kVkFoamReadStages);
		iWidth = iNextWidth;
		iHeight = iNextHeight;
	}
	TransitionFoam(iMipLevels - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, kVkFoamReadStages);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFoamHistory);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerWaterFoam);
}

void CommandBufferRecordMain::RecordImageRenderPass(VkCommandBuffer vkCommandBuffer, int64_t iCommandBuffer)
{
	Pipeline* pPipelines = gpPipelineManager->mpPipelines;
	{
		RenderPassFlags_t renderPassFlags {RenderPassFlags::kDepth};
		renderPassFlags.Set(RenderPassFlags::kClear);
		if (gMultisampling.Get<bool>())
		{
			renderPassFlags.Set(RenderPassFlags::kMultisampling);
		}
		Texture::RecordBeginRenderPass(vkCommandBuffer, gpSwapchainManager->mHdrVkRenderPass, gpSwapchainManager->mHdrVkFramebuffer, gpGraphics->mFramebufferVkExtent2D, gpGraphics->mHdrVkClearColorValue, renderPassFlags);
	}

	// UI depth pre-pass: depth-only quads at ImGui window positions; every unused slot holds a zero rectangle
	auto RecordUiDepth = [&]()
	{
		Pipeline& rUiPrepass = pPipelines[kPipelineUiDepthPrepass];
		vkCmdBindPipeline(vkCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, rUiPrepass.mVkPipeline);
		VkDescriptorSet pVkUiPrepassSets[2] = {gpTextureManager->mTextureDescriptors.mGlobalDescriptorSets.at(iCommandBuffer), rUiPrepass.mVkDescriptorSets.at(iCommandBuffer)};
		vkCmdBindDescriptorSets(vkCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, rUiPrepass.mVkPipelineLayout, 0, 2, pVkUiPrepassSets, 0, nullptr);
		vkCmdDraw(vkCommandBuffer, 6, static_cast<uint32_t>(ImGuiManager::kiMaxUiRectangles), 0, 0);
	};
	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerUiDepth);
	RecordUiDepth();
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerUiDepth);

	auto RecordOpaqueModels = [&]()
	{
		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerObjects);
		for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpModelPipelineMaps[kDynamicModelPipelineModel])
		{
			pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {0.0f, static_cast<float>(shaders::kiModelRenderingModeCamera), 0.0f, 0.0f}, ModelDrawPass::kOpaque);
		}
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerObjects);
	};

	bool bDebugTextureMode = false;
	if constexpr (kbDebugInput)
	{
		if (gDebugTexture.Get<bool>())
		{
			pPipelines[kPipelineDebugTexture].RecordDraw(iCommandBuffer, vkCommandBuffer, 1, 0);
			bDebugTextureMode = true;
		}
	}

	if (!bDebugTextureMode)
	{
		if (!(gpGraphics->mFlags & GraphicsFlags::kDrawModelsOverWorld))
		{
			RecordOpaqueModels();
		}

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerTerrain);
		// Per-template terrain draws: one indirect draw per IslandTemplate (count fixed at boot
		// from gpIslandTerrain->mIslandCrcsSorted). The stable arena is bound once; each acquired
		// framebuffer's indirect record supplies its template's arena offset and mesh-visible count.
		// Inactive templates have instanceCount=0 → zero instances rendered. Subscription changes update
		// only those per-frame records, so the command buffer remains record-once.
		pPipelines[kPipelineTerrain].RecordBindPipelineAndDescriptors(iCommandBuffer, vkCommandBuffer);
		vkCmdBindIndexBuffer(vkCommandBuffer, gpIslands->mIslandMeshArena.mDeviceLocalVkBuffer, 0, VK_INDEX_TYPE_UINT32);
		VkDeviceSize vkVertexOffset = 0;
		vkCmdBindVertexBuffers(vkCommandBuffer, 0, 1, &gpIslands->mIslandMeshArena.mDeviceLocalVkBuffer, &vkVertexOffset);
		for (int64_t i = 0; i < gpIslands->miTemplateCount; ++i)
		{
			vkCmdDrawIndexedIndirect(vkCommandBuffer, gpIslands->mIslandsIndirectVkBuffers.at(iCommandBuffer), static_cast<VkDeviceSize>(i) * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
		}
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerTerrain);

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerWater);
		pPipelines[kPipelineWater].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {0.0f, 0.0f, 0.0f, 0.0f});
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerWater);

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerHexShields);
		for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineHexShields])
		{
			pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(shaders::kiAreaSelectorVisible), 0.0f, 0.0f, 0.0f});
		}
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerHexShields);

		if (gpGraphics->mFlags & GraphicsFlags::kDrawModelsOverWorld)
		{
			VkClearAttachment vkClearAttachment
			{
				.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
				.clearValue = {.depthStencil = {.depth = kfMaxDepth}},
			};
			VkClearRect vkClearRect
			{
				.rect = {.extent = gpGraphics->mFramebufferVkExtent2D},
				.baseArrayLayer = 0,
				.layerCount = 1,
			};
			vkCmdClearAttachments(vkCommandBuffer, 1, &vkClearAttachment, 1, &vkClearRect);
			RecordUiDepth();
			RecordOpaqueModels();
		}

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerTransparentObjects);
		// Transparent model pass (after all opaque geometry and water for correct blending)
		for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpModelPipelineMaps[kDynamicModelPipelineModel])
		{
			if (pPipeline->mFlags & ModelPipelineFlags::kHasTransparentMaterials)
			{
				pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {0.0f, static_cast<float>(shaders::kiModelRenderingModeCamera), 0.0f, 0.0f}, ModelDrawPass::kTransparent);
			}
		}
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerTransparentObjects);

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerLongParticlesRender);
		pPipelines[kPipelineLongParticlesRender].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerLongParticlesRender);

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerSquareParticlesRender);
		pPipelines[kPipelineSquareParticlesRender].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerSquareParticlesRender);

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerFlipbookParticlesRender);
		for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineFlipbookParticles])
		{
			pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer, {static_cast<float>(shaders::kiAreaSelectorVisible), 0.0f, 0.0f, 0.0f});
		}
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerFlipbookParticlesRender);

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerVisibleLights);
		for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineVisibleLights])
		{
			pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
		}
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerVisibleLights);

		gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerBillboards);
		for (const auto& [rCrc, pPipeline] : gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineBillboards])
		{
			pPipeline->RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
		}
		gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerBillboards);

		if constexpr (kbDebugRender)
		{
			pPipelines[kPipelineDebugBox].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
			pPipelines[kPipelineDebugSphere].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
			pPipelines[kPipelineDebugCircle].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
			pPipelines[kPipelineDebugLine].RecordDrawIndirect(iCommandBuffer, vkCommandBuffer);
		}
	}

	gpProfileManager->GpuStart(iCommandBuffer, vkCommandBuffer, kGpuTimerSceneResolve);
	vkCmdEndRenderPass(vkCommandBuffer);
	gpProfileManager->GpuStop(iCommandBuffer, vkCommandBuffer, kGpuTimerSceneResolve);
}

} // namespace engine

#endif // defined(BT_CLIENT)
