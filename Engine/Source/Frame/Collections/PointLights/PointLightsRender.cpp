#include "PointLights.h"

#if defined(BT_CLIENT)

#include "Data/Shader.h"
#include "Graphics/Objects/PipelineDescriptorWriter.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/PbrWrappersBase.h"
#include "Ui/WrapperBase.h"

#include "Profile/ProfileRows.h"

namespace engine
{

constexpr int64_t kiDynamicBufferInitialCapacity = 8'192;

void PointLightsInterpolate::GraphicsResources()
{
	gpBufferManager->CreateDynamicBuffer(kCrc, kBufferMain, kpcName, sizeof(shaders::AxisAlignedQuadLayout), kiDynamicBufferInitialCapacity);
	gpPipelineManager->mDynamicPipelines.CreateAreaLightingPipeline(kDynamicPipelineAxisAlignedLighting, kCrc, kpcName, data::kShadersQuadsQuadsAxisAlignedVisibleAreavertCrc, data::kShadersLightingPointLightfragCrc);
	Buffer* pVisibleLightsBuffers = gpBufferManager->CreateDynamicBuffer(kCrc, kBufferVisibleLights, kpcName, sizeof(shaders::VisibleLightQuadLayout), kiDynamicBufferInitialCapacity);
	gpPipelineManager->mDynamicPipelines.CreatePipelineVisibleLights(kCrc, kpcName, pVisibleLightsBuffers);
}

static int64_t siRendered = 0; // Visible-sprite cursor
static int64_t siDepositsRendered = 0; // Deposit cursor

void PointLightsInterpolate::BeginRender([[maybe_unused]] int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates)
{
	siRendered = 0;
	siDepositsRendered = 0;

	int64_t iTotalCapacity = AccumulateRenderCapacity(renderInterpolates, [](const game::FrameInterpolate& rInterpolate) -> const PointLightsInterpolate&
	{
		return rInterpolate.pointLights;
	});

	if (iTotalCapacity == 0)
	{
		return;
	}

	if (gbLightingRefreshFrame)
	{
		if (Buffer* pBuffer = gpBufferManager->ResizeDynamicBufferIfNeeded(kCrc, kBufferMain, kpcName, sizeof(shaders::AxisAlignedQuadLayout), iTotalCapacity, iCommandBuffer); pBuffer != nullptr)
		{
			PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineAxisAlignedLighting].at(kCrc), iCommandBuffer, 1, pBuffer);
		}
	}
	if (Buffer* pBuffer = gpBufferManager->ResizeDynamicBufferIfNeeded(kCrc, kBufferVisibleLights, kpcName, sizeof(shaders::VisibleLightQuadLayout), iTotalCapacity, iCommandBuffer); pBuffer != nullptr)
	{
		PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineVisibleLights].at(kCrc), iCommandBuffer, 2, pBuffer);
	}
}

void PointLightsInterpolate::Render([[maybe_unused]] const game::FrameInterpolate& __restrict rFrameInterpolate, [[maybe_unused]] int64_t iCommandBuffer)
{
	const PointLightsInterpolate& rCurrent = rFrameInterpolate.pointLights;
	const RenderBasis& rBasis = rFrameInterpolate.renderBasis;

	if (rCurrent.iCount == 0)
	{
		return;
	}

	shaders::AxisAlignedQuadLayout* pPointLightsLayouts = nullptr;
	if (gbLightingRefreshFrame)
	{
		auto [pLayouts, iPointLightsBufferCapacity] = gpBufferManager->GetDynamicStorageBuffer<shaders::AxisAlignedQuadLayout>(kCrc, kBufferMain, iCommandBuffer);
		ASSERT(siDepositsRendered + rCurrent.iCount <= iPointLightsBufferCapacity);
		pPointLightsLayouts = pLayouts;
	}
	auto [pVisibleLightsLayouts, iVisibleLightsBufferCapacity] = gpBufferManager->GetDynamicStorageBuffer<shaders::VisibleLightQuadLayout>(kCrc, kBufferVisibleLights, iCommandBuffer);
	ASSERT(siRendered + rCurrent.iCount <= iVisibleLightsBufferCapacity);

	XMVECTOR vecCameraRightNormal = XMVector3Normalize(XMMatrixTranspose(engine::gpCamera->mMatView).r[0]);
	XMVECTOR vecCameraUpNormal = XMVector3Normalize(XMMatrixTranspose(engine::gpCamera->mMatView).r[1]);
	float fVisibleLightIntensity = gVisibleLightIntensity.mfCurrent;

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		// Positions are local to the rendered cell; the basis converts them into the camera cell's frame.
		XMVECTOR vecLocalPosition = rCurrent.pVecPositions[i];
		const PointLightsType& rType = PointLightsInterpolate::sTypes.at(rCurrent.puiTypeIndices[i]);
		float fRotation = rCurrent.pfRotations[i];
		float fVisibleIntensity = rCurrent.pfVisibleIntensities[i];
		float fLightingArea = rCurrent.pfLightingAreas[i];
		float fLightingIntensity = rCurrent.pfLightingIntensities[i];
		if (rCurrent.puiControllerTypeIndices[i] == kiInvalidControllerType)
		{
			// Owner-synced lights take live tuning from their type; controlled lights keep their animated values.
			fVisibleIntensity = rType.pVisibleIntensityWrapper != nullptr ? rType.pVisibleIntensityWrapper->mfCurrent : rType.fVisibleIntensity;
			fLightingArea = rType.pLightingAreaWrapper != nullptr ? rType.pLightingAreaWrapper->mfCurrent : rType.fLightingArea;
			fLightingIntensity = rType.pLightingIntensityWrapper != nullptr ? rType.pLightingIntensityWrapper->mfCurrent : rType.fLightingIntensity;
		}
		fVisibleIntensity *= fVisibleLightIntensity;

		common::crc_t uiCrc = rType.uiCrc;
		if (rType.pTextureIndexWrapper != nullptr)
		{
			// Keep the resident type texture until both the newly picked source texture and its lighting blur exist.
			common::crc_t uiSelectedCrc = rType.textureCrcs[rType.pTextureIndexWrapper->GetIndex()];
			if (gpTextureManager->mBlurredLightingTextures.contains(uiSelectedCrc))
			{
				uiCrc = uiSelectedCrc;
			}
		}
		const Wrapper* pEffectKey = rCurrent.puiControllerTypeIndices[i] == kiInvalidControllerType ? rType.pLightingIntensityWrapper : PointLightsInterpolate::sControllerTypes.at(rCurrent.puiControllerTypeIndices[i]).ppLightingIntensityScales[0];

		// The visible sprite uses the position in the camera cell's frame before base-height projection.
		float fVisibleArea = rCurrent.pfVisibleAreas[i];
		XMFLOAT4A f4VisiblePosition {};
		if (fVisibleArea > 0.0f && fVisibleIntensity > 0.0f && (gpIsolatedVisibleEffect == nullptr || pEffectKey == gpIsolatedVisibleEffect) && IsPointVisible(Rebase(rBasis, vecLocalPosition), f4VisiblePosition))
		{
			int64_t iTextureIndex = gpTextureManager->mTextureDescriptors.CrcToIndex(uiCrc);

			shaders::VisibleLightQuadLayout& rVisibleLayout = pVisibleLightsLayouts[siRendered];

			if (rType.bCameraAligned)
			{
				XMVECTOR vecCenter = XMLoadFloat4A(&f4VisiblePosition);
				XMVECTOR vecRight = XMVectorScale(vecCameraRightNormal, fVisibleArea);
				XMVECTOR vecUp = XMVectorScale(vecCameraUpNormal, fVisibleArea);
				XMFLOAT4A f4Corner {};
				XMStoreFloat4A(&f4Corner, XMVectorAdd(XMVectorSubtract(vecCenter, vecRight), vecUp));
				rVisibleLayout.pf4Vertices[0] = {f4Corner.x, f4Corner.y, f4Corner.z, 1.0f};
				XMStoreFloat4A(&f4Corner, XMVectorAdd(XMVectorAdd(vecCenter, vecRight), vecUp));
				rVisibleLayout.pf4Vertices[1] = {f4Corner.x, f4Corner.y, f4Corner.z, 1.0f};
				XMStoreFloat4A(&f4Corner, XMVectorSubtract(XMVectorSubtract(vecCenter, vecRight), vecUp));
				rVisibleLayout.pf4Vertices[2] = {f4Corner.x, f4Corner.y, f4Corner.z, 1.0f};
				XMStoreFloat4A(&f4Corner, XMVectorSubtract(XMVectorAdd(vecCenter, vecRight), vecUp));
				rVisibleLayout.pf4Vertices[3] = {f4Corner.x, f4Corner.y, f4Corner.z, 1.0f};
			}
			else
			{
				rVisibleLayout.pf4Vertices[0] = {f4VisiblePosition.x - fVisibleArea, f4VisiblePosition.y + fVisibleArea, f4VisiblePosition.z, 1.0f};
				rVisibleLayout.pf4Vertices[1] = {f4VisiblePosition.x + fVisibleArea, f4VisiblePosition.y + fVisibleArea, f4VisiblePosition.z, 1.0f};
				rVisibleLayout.pf4Vertices[2] = {f4VisiblePosition.x - fVisibleArea, f4VisiblePosition.y - fVisibleArea, f4VisiblePosition.z, 1.0f};
				rVisibleLayout.pf4Vertices[3] = {f4VisiblePosition.x + fVisibleArea, f4VisiblePosition.y - fVisibleArea, f4VisiblePosition.z, 1.0f};
			}

			rVisibleLayout.pf4TextureCoordinates[0] = {0.0f, 0.0f, 0.0f, 0.0f};
			rVisibleLayout.pf4TextureCoordinates[1] = {1.0f, 0.0f, 0.0f, 0.0f};
			rVisibleLayout.pf4TextureCoordinates[2] = {0.0f, 1.0f, 0.0f, 0.0f};
			rVisibleLayout.pf4TextureCoordinates[3] = {1.0f, 1.0f, 0.0f, 0.0f};

			rVisibleLayout.puiColors[0] = rType.uiColor;
			rVisibleLayout.puiColors[1] = rType.uiColor;
			rVisibleLayout.puiColors[2] = rType.uiColor;
			rVisibleLayout.puiColors[3] = rType.uiColor;

			rVisibleLayout.fIntensity = fVisibleIntensity;
			rVisibleLayout.fRotation = fRotation;
			rVisibleLayout.uiTextureIndex = static_cast<uint32_t>(iTextureIndex);

			++siRendered;
		}

		// Deposits bypass visible-sprite culling. Vulkan clips the quads after the vertex shader maps f4LightingArea to clip space.
		if (gbLightingRefreshFrame && fLightingArea > 0.0f && (gpIsolatedLightingDeposit == nullptr || pEffectKey == gpIsolatedLightingDeposit))
		{
			// The minimum widens both sides of the deposit, and the intensity drops by the square of the old-to-new side ratio, so
			// the total cast light stays. A deposit narrower than the minimum changes brightness with its place between texels.
			// fLightingArea is a half size.
			float fMinimumLightingArea = 0.5f * gfMinimumLightingDepositMeters;
			if (fLightingArea < fMinimumLightingArea)
			{
				float fRatio = fLightingArea / fMinimumLightingArea;
				fLightingIntensity *= fRatio * fRatio;
				fLightingArea = fMinimumLightingArea;
			}

			XMFLOAT4A f4ProjectedPosition {};
			XMStoreFloat4A(&f4ProjectedPosition, ProjectToBaseHeight(vecLocalPosition, rBasis));

			float fBlurredTextureIndex = gpTextureManager->mTextureDescriptors.CrcToBlurredIndex(uiCrc);
			XMFLOAT4A f4Parameters {};
			f4Parameters.x = fBlurredTextureIndex;
			f4Parameters.y = fLightingIntensity;
			f4Parameters.z = fRotation;
			BuildAxisAlignedQuad(pPointLightsLayouts[siDepositsRendered], f4ProjectedPosition, fLightingArea, f4Parameters);
			pPointLightsLayouts[siDepositsRendered].uiColor = rType.uiColor;
			++siDepositsRendered;
		}
	}
}

void PointLightsInterpolate::EndRender([[maybe_unused]] int64_t iCommandBuffer)
{
	if constexpr (kbProfiling)
	{
		gpProfileManager->GetCpuCounter(kCpuCounterPointLightsRendered).iCount = siRendered;
	}
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineAxisAlignedLighting].at(kCrc)->WriteIndirectBuffer(iCommandBuffer, siDepositsRendered);
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineVisibleLights].at(kCrc)->WriteIndirectBuffer(iCommandBuffer, siRendered);
}

} // namespace engine

#endif // BT_CLIENT
