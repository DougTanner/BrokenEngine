#include "HexShields.h"

#if defined(BT_CLIENT)

#include "Graphics/Objects/PipelineDescriptorWriter.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/WrapperBase.h"

#include "Profile/ProfileRows.h"

namespace engine
{

constexpr float kfAdjust = 20.0f;
constexpr int64_t kiDynamicBufferInitialCapacity = 256;

void HexShieldsInterpolate::GraphicsResources()
{
	// One buffer shared by the main and lighting pipelines.
	gpBufferManager->CreateDynamicBuffer(kuiCrc, kBufferMain, kpcName, sizeof(shaders::HexShieldLayout), kiDynamicBufferInitialCapacity);
	gpPipelineManager->mDynamicPipelines.CreatePipelineHexShields(kuiCrc, kpcName);
	gpPipelineManager->mDynamicPipelines.CreatePipelineHexShieldsLighting(kuiCrc, kpcName);
}

static int64_t siRendered = 0;

void HexShieldsInterpolate::BeginRender([[maybe_unused]] int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates)
{
	siRendered = 0;

	int64_t iTotalCapacity = AccumulateRenderCapacity(renderInterpolates, [](const game::FrameInterpolate& rInterpolate) -> const HexShieldsInterpolate&
	{
		return rInterpolate.hexShields;
	});

	if (iTotalCapacity == 0)
	{
		return;
	}

	if (Buffer* pBuffer = gpBufferManager->ResizeDynamicBufferIfNeeded(kuiCrc, kBufferMain, kpcName, sizeof(shaders::HexShieldLayout), iTotalCapacity, iCommandBuffer); pBuffer != nullptr)
	{
		PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineHexShields].at(kuiCrc), iCommandBuffer, 2, pBuffer);
		PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineHexShieldsLighting].at(kuiCrc), iCommandBuffer, 2, pBuffer);
	}
}

void HexShieldsInterpolate::Render([[maybe_unused]] const game::FrameInterpolate& __restrict rFrameInterpolate, [[maybe_unused]] int64_t iCommandBuffer)
{
	const HexShieldsInterpolate& rCurrent = rFrameInterpolate.hexShields;
	const RenderBasis& rBasis = rFrameInterpolate.renderBasis;

	if (rCurrent.iCount == 0)
	{
		return;
	}

	auto [pLayouts, iBufferCapacity] = gpBufferManager->GetDynamicStorageBuffer<shaders::HexShieldLayout>(kuiCrc, kBufferMain, iCommandBuffer);
	ASSERT(siRendered + rCurrent.iCount <= iBufferCapacity);

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		// Rebase the cell-local position once into the camera cell for all subsequent uses.
		XMVECTOR vecLocalPosition = rCurrent.pVecPositions[i];
		const HexShieldsType& rType = sTypes.at(rCurrent.puiTypeIndices[i]);

		XMFLOAT4A f4Position {};
		XMStoreFloat4A(&f4Position, Rebase(rBasis, vecLocalPosition));
		if (!engine::gpCamera->InVisibleArea(engine::gpCamera->mf4RenderVisibleArea, f4Position, kfAdjust, kfAdjust, kfAdjust, kfAdjust))
		{
			continue;
		}

		shaders::HexShieldLayout& rLayout = pLayouts[siRendered];
		rLayout.f4Position = f4Position;
		rLayout.f3x4Transform[0] = rCurrent.pf4Transforms[0][i];
		rLayout.f3x4Transform[1] = rCurrent.pf4Transforms[1][i];
		rLayout.f3x4Transform[2] = rCurrent.pf4Transforms[2][i];
		rLayout.f3x4TransformNormal[0] = rCurrent.pf4TransformNormals[0][i];
		rLayout.f3x4TransformNormal[1] = rCurrent.pf4TransformNormals[1][i];
		rLayout.f3x4TransformNormal[2] = rCurrent.pf4TransformNormals[2][i];

		DirectX::PackedVector::XMUBYTEN4 color(rType.uiColor);
		XMStoreFloat4(&rLayout.f4Color, DirectX::PackedVector::XMLoadUByteN4(&color));
		if (gpIsolatedVisibleEffect != nullptr && rType.pLightingIntensityWrapper != gpIsolatedVisibleEffect)
		{
			rLayout.f4Color.w = 0.0f;
		}
		DirectX::PackedVector::XMUBYTEN4 lightingColor(rType.uiLightingColor);
		XMStoreFloat4(&rLayout.f4LightingColor, DirectX::PackedVector::XMLoadUByteN4(&lightingColor));

		for (int64_t j = 0; j < shaders::kiHexShieldDirections; ++j)
		{
			rLayout.pf4Directions[j] = rCurrent.pf4Directions[j][i];
			rLayout.pfVertexIntensities[j] = rCurrent.pfVertexIntensities[j][i];
			rLayout.pfFragmentIntensities[j] = rCurrent.pfFragmentIntensities[j][i];
		}

		float fLightingArea = rType.pLightingAreaWrapper != nullptr ? rType.pLightingAreaWrapper->mfCurrent : rType.fLightingArea;
		float fLightingIntensity = rType.pLightingIntensityWrapper != nullptr ? rType.pLightingIntensityWrapper->mfCurrent : rCurrent.pfLightingIntensities[i];
		if (fLightingArea <= 0.0f || (gpIsolatedLightingDeposit != nullptr && rType.pLightingIntensityWrapper != gpIsolatedLightingDeposit))
		{
			fLightingIntensity = 0.0f;
		}

		rLayout.fLightingIntensity = fLightingIntensity;
		rLayout.fSize = rCurrent.pfSizes[i];
		rLayout.fColorMix = rCurrent.pfColorMixes[i];
		rLayout.fMinimumIntensity = rType.fMinimumIntensity;
		rLayout.fLightingArea = fLightingArea;

		++siRendered;
	}
}

void HexShieldsInterpolate::EndRender([[maybe_unused]] int64_t iCommandBuffer)
{
	if constexpr (kbProfiling)
	{
		gpProfileManager->GetCpuCounter(kCpuCounterHexShieldsRendered).iCount = siRendered;
	}
	// Visible shields always draw in the main pass; lighting deposits only on refresh frames.
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineHexShields].at(kuiCrc)->WriteIndirectBuffer(iCommandBuffer, siRendered);
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineHexShieldsLighting].at(kuiCrc)->WriteIndirectBuffer(iCommandBuffer, gbLightingRefreshFrame ? siRendered : 0);
}

} // namespace engine

#endif // BT_CLIENT
