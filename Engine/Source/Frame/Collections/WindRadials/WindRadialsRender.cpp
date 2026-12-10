#include "WindRadials.h"

#if defined(BT_CLIENT)

#include "Data/Shader.h"
#include "Graphics/Objects/PipelineDescriptorWriter.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/WindWrappersBase.h"
#include "Ui/WrapperBase.h"

namespace engine
{

constexpr int64_t kiDynamicBufferInitialCapacity = 512;

void WindRadialsInterpolate::GraphicsResources()
{
	gpBufferManager->CreateDynamicBuffer(kuiCrc, kBufferMain, kpcName, sizeof(shaders::AxisAlignedQuadLayout), kiDynamicBufferInitialCapacity);
	common::crc_t uiTextureCrc = TextureManager::kpParticleSquareCrcs[gWindRadialTexture.GetIndex()];
	gpPipelineManager->mDynamicPipelines.CreateDepositPipeline(kDynamicPipelineWindDepositAxisAlignedA, kuiCrc, kpcName, data::kShadersQuadsQuadsAxisAlignedVisibleAreavertCrc, data::kShadersWindWindDepositfragCrc, gpTextureManager->mRenderTargetTextures.mWindTextureOne, {.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp}, .textureCrc = uiTextureCrc, .ePickerSlot = TexturePickerSlot::kWindRadial}, &gpBufferManager->mpWindOccupancyVkBuffers[0]);
	gpPipelineManager->mDynamicPipelines.CreateDepositPipeline(kDynamicPipelineWindDepositAxisAlignedB, kuiCrc, kpcName, data::kShadersQuadsQuadsAxisAlignedVisibleAreavertCrc, data::kShadersWindWindDepositfragCrc, gpTextureManager->mRenderTargetTextures.mWindTextureTwo, {.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp}, .textureCrc = uiTextureCrc, .ePickerSlot = TexturePickerSlot::kWindRadial}, &gpBufferManager->mpWindOccupancyVkBuffers[1]);
}

static int64_t siRendered = 0;

void WindRadialsInterpolate::BeginRender([[maybe_unused]] int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates)
{
	siRendered = 0;

	if (!gWindEnabled.Get<bool>())
	{
		return;
	}

	int64_t iTotalCapacity = AccumulateRenderCapacity(renderInterpolates, [](const game::FrameInterpolate& rInterpolate) -> const WindRadialsInterpolate&
	{
		return rInterpolate.windRadials;
	});

	if (iTotalCapacity == 0)
	{
		return;
	}

	if (Buffer* pBuffer = gpBufferManager->ResizeDynamicBufferIfNeeded(kuiCrc, kBufferMain, kpcName, sizeof(shaders::AxisAlignedQuadLayout), iTotalCapacity, iCommandBuffer); pBuffer != nullptr)
	{
		PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositAxisAlignedA].at(kuiCrc), iCommandBuffer, 1, pBuffer);
		PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositAxisAlignedB].at(kuiCrc), iCommandBuffer, 1, pBuffer);
	}
}

void WindRadialsInterpolate::Render([[maybe_unused]] const game::FrameInterpolate& __restrict rFrameInterpolate, [[maybe_unused]] int64_t iCommandBuffer)
{
	const WindRadialsInterpolate& rCurrent = rFrameInterpolate.windRadials;
	const RenderBasis& rBasis = rFrameInterpolate.renderBasis;

	if (gbGameplayPaused || !gWindEnabled.Get<bool>())
	{
		return;
	}

	if (rCurrent.iCount == 0)
	{
		return;
	}

	auto [pLayouts, iBufferCapacity] = gpBufferManager->GetDynamicStorageBuffer<shaders::AxisAlignedQuadLayout>(kuiCrc, kBufferMain, iCommandBuffer);
	ASSERT(siRendered + rCurrent.iCount <= iBufferCapacity);

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		// Positions are local to the rendered cell; the basis converts them into the camera cell's frame.
		XMVECTOR vecLocalPosition = rCurrent.pVecPositions[i];
		float fIntensity = rCurrent.pfIntensities[i];
		float fSize = rCurrent.pfSizes[i];

		XMFLOAT4A f4Position {};
		if (!IsPointVisible(Rebase(rBasis, vecLocalPosition), f4Position))
		{
			continue;
		}

		XMVECTOR vecBasePosition = ProjectToBaseHeight(vecLocalPosition, rBasis);
		XMStoreFloat4A(&f4Position, vecBasePosition);

		// WindDeposit.frag interprets .w = 1.0 as radial wind.
		XMFLOAT4A f4Parameters = {fIntensity, 0.0f, 0.0f, 1.0f};
		BuildAxisAlignedQuad(pLayouts[siRendered], f4Position, fSize, f4Parameters, 0xFFFFFFFF);

		++siRendered;
	}
}

void WindRadialsInterpolate::EndRender([[maybe_unused]] int64_t iCommandBuffer)
{
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositAxisAlignedA].at(kuiCrc)->WriteIndirectBuffer(iCommandBuffer, giWindTextureIndex == 0 ? siRendered : 0);
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositAxisAlignedB].at(kuiCrc)->WriteIndirectBuffer(iCommandBuffer, giWindTextureIndex == 1 ? siRendered : 0);
}

} // namespace engine

#endif // BT_CLIENT
