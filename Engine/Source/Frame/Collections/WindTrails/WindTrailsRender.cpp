#include "WindTrails.h"

#if defined(BT_CLIENT)

#include "Data/Shader.h"
#include "Graphics/Objects/PipelineDescriptorWriter.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/WindWrappersBase.h"
#include "Ui/WrapperBase.h"

namespace engine
{

constexpr int64_t kiDynamicBufferInitialCapacity = 8'192;

static int64_t siRendered = 0;

void WindTrailsInterpolate::GraphicsResources()
{
	gpBufferManager->CreateDynamicBuffer(kuiCrc, kBufferMain, kpcName, sizeof(shaders::QuadLayout), kiDynamicBufferInitialCapacity);
	common::crc_t uiTextureCrc = TextureManager::kpWindTrailCrcs[gWindTrailTexture.GetIndex()];
	gpPipelineManager->mDynamicPipelines.CreateDepositPipeline(kDynamicPipelineWindDepositA, kuiCrc, kpcName, data::kShadersQuadsQuadsVisibleAreavertCrc, data::kShadersWindWindDepositfragCrc, gpTextureManager->mRenderTargetTextures.mWindTextureOne, {.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp}, .textureCrc = uiTextureCrc, .ePickerSlot = TexturePickerSlot::kWindTrail}, &gpBufferManager->mpWindOccupancyVkBuffers[0]);
	gpPipelineManager->mDynamicPipelines.CreateDepositPipeline(kDynamicPipelineWindDepositB, kuiCrc, kpcName, data::kShadersQuadsQuadsVisibleAreavertCrc, data::kShadersWindWindDepositfragCrc, gpTextureManager->mRenderTargetTextures.mWindTextureTwo, {.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp}, .textureCrc = uiTextureCrc, .ePickerSlot = TexturePickerSlot::kWindTrail}, &gpBufferManager->mpWindOccupancyVkBuffers[1]);
}

void WindTrailsInterpolate::BeginRender([[maybe_unused]] int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates)
{
	siRendered = 0;

	EraseStaleRenderState(sPreviousPositions, renderInterpolates, [](const game::FrameInterpolate& rInterpolate) -> const std::flat_map<WindTrailsInterpolate::id_t, int64_t>&
	{
		return rInterpolate.windTrails.idToIndexMap;
	});

	if (!gWindEnabled.Get<bool>())
	{
		return;
	}

	int64_t iTotalCapacity = AccumulateRenderCapacity(renderInterpolates, [](const game::FrameInterpolate& rInterpolate) -> const WindTrailsInterpolate&
	{
		return rInterpolate.windTrails;
	});

	if (iTotalCapacity == 0)
	{
		return;
	}

	if (Buffer* pBuffer = gpBufferManager->ResizeDynamicBufferIfNeeded(kuiCrc, kBufferMain, kpcName, sizeof(shaders::QuadLayout), iTotalCapacity, iCommandBuffer); pBuffer != nullptr)
	{
		PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositA].at(kuiCrc), iCommandBuffer, 1, pBuffer);
		PipelineDescriptorWriter::UpdateStorageBuffer(*gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositB].at(kuiCrc), iCommandBuffer, 1, pBuffer);
	}
}

void WindTrailsInterpolate::Render([[maybe_unused]] const game::FrameInterpolate& __restrict rFrameInterpolate, [[maybe_unused]] int64_t iCommandBuffer)
{
	const WindTrailsInterpolate& rCurrent = rFrameInterpolate.windTrails;
	// sPreviousPositions caches a trail's position in its own cell's frame, which is the frame this render reads it
	// back in, so the cache needs no conversion of its own.
	const RenderBasis& rBasis = rFrameInterpolate.renderBasis;

	if (gbGameplayPaused || !gWindEnabled.Get<bool>())
	{
		// Heap: unordered_map insertions/lookups for per-trail previous positions
		ScopedSuppressAllocationTracking suppress;

		for (const auto& [rId, rIndex] : rCurrent.idToIndexMap)
		{
			sPreviousPositions.insert_or_assign(rId, rCurrent.pVecPositions[rIndex]);
		}
		return;
	}

	if (rCurrent.iCount == 0)
	{
		return;
	}

	auto [pQuadLayouts, iBufferCapacity] = gpBufferManager->GetDynamicStorageBuffer<shaders::QuadLayout>(kuiCrc, kBufferMain, iCommandBuffer);
	ASSERT(siRendered + rCurrent.iCount <= iBufferCapacity);

	{
		// Heap: unordered_map insertions/lookups for per-trail previous positions
		ScopedSuppressAllocationTracking suppress;

		for (const auto& [rId, rIndex] : rCurrent.idToIndexMap)
		{
			XMVECTOR vecLocalPosition = rCurrent.pVecPositions[rIndex];
			float fIntensity = rCurrent.pfIntensities[rIndex];
			float fWidth = rCurrent.pfWidths[rIndex];

			// Every trail, culled and zero-motion ones included, stores its current position as the next render's
			// previous; a new entry starts at the current position, so its trail has zero motion this render.
			XMVECTOR vecLocalPreviousPosition = std::exchange(sPreviousPositions.try_emplace(rId, vecLocalPosition).first->second, vecLocalPosition);

			XMFLOAT4A f4Position {};
			if (!IsPointVisible(Rebase(rBasis, vecLocalPosition), f4Position))
			{
				continue;
			}

			float fLengthMultiplier = rCurrent.pfLengthMultipliers[rIndex];

			XMVECTOR vecBasePosition = ProjectToBaseHeight(vecLocalPosition, rBasis);
			XMVECTOR vecBasePreviousPosition = ProjectToBaseHeight(vecLocalPreviousPosition, rBasis);

			// The two ends can project to different terrain heights; WindDeposit.frag reads the direction's X and Y as a unit vector.
			XMVECTOR vecDisplacement = XMVectorSetZ(XMVectorSubtract(vecBasePosition, vecBasePreviousPosition), 0.0f);
			vecDisplacement = XMVectorScale(vecDisplacement, fLengthMultiplier);
			vecBasePreviousPosition = XMVectorSubtract(vecBasePosition, vecDisplacement);
			float fDistance = XMVectorGetX(XMVector3Length(vecDisplacement));
			if (fDistance <= 0.001f)
			{
				continue;
			}

			XMVECTOR vecDirectionNormal = XMVector3Normalize(vecDisplacement);

			XMVECTOR vecPerpendicularNormal = XMVector3Cross(vecDirectionNormal, XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f));

			XMVECTOR vecFrontLeft = XMVectorAdd(vecBasePosition, XMVectorScale(vecPerpendicularNormal, fWidth));
			XMVECTOR vecFrontRight = XMVectorSubtract(vecBasePosition, XMVectorScale(vecPerpendicularNormal, fWidth));
			XMVECTOR vecBackLeft = XMVectorAdd(vecBasePreviousPosition, XMVectorScale(vecPerpendicularNormal, fWidth));
			XMVECTOR vecBackRight = XMVectorSubtract(vecBasePreviousPosition, XMVectorScale(vecPerpendicularNormal, fWidth));

			float fWindDirectionX = XMVectorGetX(vecDirectionNormal);
			float fWindDirectionY = XMVectorGetY(vecDirectionNormal);

			XMFLOAT4A f4Vertex {};

			XMStoreFloat4A(&f4Vertex, vecFrontLeft);
			pQuadLayouts[siRendered].pf4VerticesTextureCoordinates[0] = {f4Vertex.x, f4Vertex.y, 0.0f, 1.0f};
			XMStoreFloat4A(&f4Vertex, vecFrontRight);
			pQuadLayouts[siRendered].pf4VerticesTextureCoordinates[1] = {f4Vertex.x, f4Vertex.y, 1.0f, 1.0f};
			XMStoreFloat4A(&f4Vertex, vecBackLeft);
			pQuadLayouts[siRendered].pf4VerticesTextureCoordinates[2] = {f4Vertex.x, f4Vertex.y, 0.0f, 0.0f};
			XMStoreFloat4A(&f4Vertex, vecBackRight);
			pQuadLayouts[siRendered].pf4VerticesTextureCoordinates[3] = {f4Vertex.x, f4Vertex.y, 1.0f, 0.0f};

			XMFLOAT4A f4Parameters = {fIntensity, fWindDirectionX, fWindDirectionY, 0.0f};
			pQuadLayouts[siRendered].pf4Parameters[0] = f4Parameters;
			pQuadLayouts[siRendered].pf4Parameters[1] = f4Parameters;
			pQuadLayouts[siRendered].pf4Parameters[2] = f4Parameters;
			pQuadLayouts[siRendered].pf4Parameters[3] = f4Parameters;

			pQuadLayouts[siRendered].f4Parameters = {};
			pQuadLayouts[siRendered].uiColor = 0xFFFFFFFF;

			++siRendered;
		}
	}
}

void WindTrailsInterpolate::EndRender([[maybe_unused]] int64_t iCommandBuffer)
{
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositA].at(kuiCrc)->WriteIndirectBuffer(iCommandBuffer, giWindTextureIndex == 0 ? siRendered : 0);
	gpPipelineManager->mDynamicPipelines.mpPipelineMaps[kDynamicPipelineWindDepositB].at(kuiCrc)->WriteIndirectBuffer(iCommandBuffer, giWindTextureIndex == 1 ? siRendered : 0);
}

} // namespace engine

#endif // BT_CLIENT
