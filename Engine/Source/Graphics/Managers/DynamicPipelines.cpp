#if defined(BT_CLIENT)

#include "Graphics/Managers/DynamicPipelines.h"

#include "Data/Model.h"
#include "Data/Shader.h"
#include "Data/Texture.h"
#include "File/PackChunks.h"
#include "Ui/HexShieldWrappersBase.h"

namespace engine
{

DynamicPipelines::DynamicPipelines(std::unordered_map<common::crc_t, Shader>& rShaders)
: mrShaders(rShaders)
{
}

// Resolves a model scene CRC to its model buffer + animation-aware vertex shader CRC (shared by the model + model-shadow pipeline creators).
static void ResolveModelChunkShaders(common::crc_t sceneCrc, Buffer*& rpModelBuffer, common::crc_t& rVertexShaderCrc)
{
	const std::unordered_map<common::crc_t, EagerChunk>& rChunkMap = gpFileManager->mpPackChunks->GetEagerChunkMap();
	auto sceneIt = rChunkMap.find(sceneCrc);
	if (sceneIt == rChunkMap.end())
	{
		throw std::ios_base::failure("DynamicPipelines scene");
	}

	if (!(sceneIt->second.pHeader->flags & common::ChunkFlags::kScene))
	{
		throw std::ios_base::failure("DynamicPipelines scene");
	}

	const common::SceneHeader& rSceneHeader = sceneIt->second.pHeader->sceneHeader;
	auto modelIt = gpBufferManager->mModelMap.find(rSceneHeader.modelCrc);
	if (modelIt == gpBufferManager->mModelMap.end())
	{
		throw std::ios_base::failure("DynamicPipelines scene");
	}

	rpModelBuffer = &modelIt->second;
	rVertexShaderCrc = rSceneHeader.bHasAnimation ? data::kShadersModelModelSkinnedvertCrc : data::kShadersModelModelStaticvertCrc;
}

Pipeline* DynamicPipelines::AddPipeline(DynamicPipelineType eType, common::crc_t crc, const PipelineInfo& rPipelineInfo)
{
	Pipeline* pPipeline = mPipelines.emplace_back(std::make_unique<Pipeline>()).get();
	pPipeline->Create(rPipelineInfo);
	mpPipelineMaps[eType].insert_or_assign(crc, pPipeline);
	return pPipeline;
}

ModelPipeline* DynamicPipelines::CreateModelPipeline(const ModelPipelineSpec& rModelPipelineSpec)
{
	std::unique_ptr<ModelPipeline> pModelPipeline = std::make_unique<ModelPipeline>();
	pModelPipeline->Create(rModelPipelineSpec.sceneCrc, rModelPipelineSpec.pipelineInfo, rModelPipelineSpec.bIsPipelineShadow);

	ModelPipeline* pResult = pModelPipeline.get();
	mModelPipelines.push_back(std::move(pModelPipeline));

	return pResult;
}

void DynamicPipelines::CreateModelPipelines(common::crc_t crc, std::string_view name, common::crc_t sceneCrc, int64_t iInitialCapacity)
{
	Buffer* pStorageBuffers = gpBufferManager->CreateDynamicBuffer(crc, kBufferMain, name, sizeof(shaders::ModelLayout), iInitialCapacity);
	CreateMainModelPipeline(crc, name, sceneCrc, pStorageBuffers);
	CreateShadowModelPipeline(crc, name, sceneCrc, pStorageBuffers);
}

void DynamicPipelines::UpdateModelPipelineDescriptors(common::crc_t crc, int64_t iCommandBuffer, int64_t iBinding, Buffer* pBuffer)
{
	mpModelPipelineMaps[kDynamicModelPipelineModel].at(crc)->UpdateStorageBufferDescriptors(iCommandBuffer, iBinding, pBuffer);
	mpModelPipelineMaps[kDynamicModelPipelineModelShadow].at(crc)->UpdateStorageBufferDescriptors(iCommandBuffer, iBinding, pBuffer);
}

void DynamicPipelines::WriteModelPipelineIndirectBuffers(common::crc_t crc, int64_t iCommandBuffer, int64_t iCount)
{
	mpModelPipelineMaps[kDynamicModelPipelineModel].at(crc)->WriteIndirectBuffer(iCommandBuffer, iCount);
	mpModelPipelineMaps[kDynamicModelPipelineModelShadow].at(crc)->WriteIndirectBuffer(iCommandBuffer, gbObjectShadowsRefreshFrame ? iCount : 0);
}

void DynamicPipelines::RequestModelPipelineTextures(common::crc_t crc)
{
	mpModelPipelineMaps[kDynamicModelPipelineModel].at(crc)->RequestTextures();
	mpModelPipelineMaps[kDynamicModelPipelineModelShadow].at(crc)->RequestTextures();
}

void DynamicPipelines::RequestModelPipelineTextures(std::span<const common::crc_t> crcs, std::span<const bool> presentFlags)
{
	ASSERT(crcs.size() == presentFlags.size());
	for (int64_t i = 0; i < std::ssize(crcs); ++i)
	{
		if (presentFlags[i])
		{
			RequestModelPipelineTextures(crcs[i]);
		}
	}
}

void DynamicPipelines::CreateMainModelPipeline(common::crc_t crc, std::string_view name, common::crc_t sceneCrc, Buffer* pStorageBuffers)
{
	if (mpModelPipelineMaps[kDynamicModelPipelineModel].contains(crc))
	{
		return;
	}

	// Trust boundary: ResolveModelChunkShaders validates the pack-derived scene kind and model reference before
	// PipelineInfo consumes them; ModelPipeline::Create validates scene-header counts and material ranges. This
	// boot-required model pipeline logs kError and propagates to ProcessMain's try/catch (HandleException — crash
	// report + exit), matching the boot hard-fail tier.
	try
	{
		Buffer* pModelBuffer = nullptr;
		common::crc_t vertexShaderCrc = 0;
		ResolveModelChunkShaders(sceneCrc, pModelBuffer, vertexShaderCrc);

		ModelPipeline* pPipeline = CreateModelPipeline(
		{
			.sceneCrc = sceneCrc,
			.pipelineInfo =
			{
				.name = name,
				.flags = {PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants, PipelineFlags::kDepthTest, PipelineFlags::kDepthWrite, PipelineFlags::kCullBack, PipelineFlags::kSampleShading, PipelineFlags::kUpdateAfterBind, PipelineFlags::kMultiSet},
				.ppShaders = {&mrShaders.at(vertexShaderCrc), &mrShaders.at(data::kShadersModelModelfragCrc)},
				.pVertexBuffer = pModelBuffer,
				.descriptorInfos =
				{
					{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
					{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
					{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = pStorageBuffers},
				},
			},
			.bIsPipelineShadow = false,
		});

		mpModelPipelineMaps[kDynamicModelPipelineModel].insert_or_assign(crc, pPipeline);
	}
	catch (const std::ios_base::failure& rException)
	{
		char pcHex[20] {};
		LOG(kLoading, kError, "Corrupt scene chunk for {}model pipeline \"{}\" (scene CRC {}): {}", "", name, common::ToHex(std::span(pcHex), sceneCrc), rException.what());
		throw;
	}
}

void DynamicPipelines::CreateShadowModelPipeline(common::crc_t crc, std::string_view name, common::crc_t sceneCrc, Buffer* pStorageBuffers)
{
	if (mpModelPipelineMaps[kDynamicModelPipelineModelShadow].contains(crc))
	{
		return;
	}

	// Trust boundary: ResolveModelChunkShaders validates the pack-derived scene kind and model reference before
	// PipelineInfo consumes them; ModelPipeline::Create validates scene-header counts and material ranges. This
	// boot-required model pipeline logs kError and propagates to ProcessMain's try/catch (HandleException — crash
	// report + exit), matching the boot hard-fail tier.
	std::string_view pipelineName = name;
	try
	{
		Buffer* pModelBuffer = nullptr;
		common::crc_t vertexShaderCrc = 0;
		ResolveModelChunkShaders(sceneCrc, pModelBuffer, vertexShaderCrc);

		// Create shadow variant of pipeline name (stored in map to outlive this function)
		std::string& rShadowName = mShadowPipelineNames.insert_or_assign(crc, std::string(name) + "Shadow").first->second;
		pipelineName = rShadowName;

		ModelPipeline* pPipelineShadow = CreateModelPipeline(
		{
			.sceneCrc = sceneCrc,
			.pipelineInfo =
			{
				.name = rShadowName,
				.flags = {PipelineFlags::kRenderTarget, PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants, PipelineFlags::kUpdateAfterBind, PipelineFlags::kMax},
				.ppShaders = {&mrShaders.at(vertexShaderCrc), &mrShaders.at(data::kShadersModelModelShadowfragCrc)},
				.pVertexBuffer = pModelBuffer,
				.vkTargetRenderPass = gpTextureManager->mRenderTargetTextures.mObjectShadowsTexture.mVkRenderPass,
				.vkExtent3D = gpTextureManager->mRenderTargetTextures.mObjectShadowsTexture.mInfo.vkExtent3D,
				.descriptorInfos =
				{
					{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
					{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
					{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = pStorageBuffers},
				},
			},
			.bIsPipelineShadow = true,
		});

		mpModelPipelineMaps[kDynamicModelPipelineModelShadow].insert_or_assign(crc, pPipelineShadow);
	}
	catch (const std::ios_base::failure& rException)
	{
		char pcHex[20] {};
		LOG(kLoading, kError, "Corrupt scene chunk for {}model pipeline \"{}\" (scene CRC {}): {}", "shadow ", pipelineName, common::ToHex(std::span(pcHex), sceneCrc), rException.what());
		throw;
	}
}

void DynamicPipelines::CreateAreaLightingPipeline(DynamicPipelineType eType, common::crc_t crc, std::string_view name, common::crc_t vertexShaderCrc, common::crc_t fragmentShaderCrc)
{
	if (mpPipelineMaps[eType].contains(crc))
	{
		return;
	}

	AddPipeline(eType, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kRenderTarget, PipelineFlags::kPushConstants, PipelineFlags::kIndirectHostVisible, PipelineFlags::kMax, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(vertexShaderCrc), &mrShaders.at(fragmentShaderCrc)},
		.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
		.vkTargetRenderPass = gpTextureManager->mRenderTargetTextures.mLightingVkRenderPass,
		.vkExtent3D = gpTextureManager->mRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = gpBufferManager->mpDynamicStorageBuffers[kBufferMain].at(crc).data()},
		},
	});
}

void DynamicPipelines::CreatePipelineVisibleLights(common::crc_t crc, std::string_view name, Buffer* pStorageBuffers)
{
	if (mpPipelineMaps[kDynamicPipelineVisibleLights].contains(crc))
	{
		return;
	}

	AddPipeline(kDynamicPipelineVisibleLights, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kIndirectHostVisible, PipelineFlags::kAddAlpha, PipelineFlags::kSampleShading, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(data::kShadersLightingVisibleLightvertCrc), &mrShaders.at(data::kShadersLightingVisibleLightfragCrc)},
		.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = pStorageBuffers},
			{.flags = DescriptorFlags::kCombinedSamplers, .iExplicitBinding = shaders::kiVisibleLightBindingElevation, .pTexture = &gpTextureManager->mRenderTargetTextures.mTerrainElevationTexture},
		},
	});
}

void DynamicPipelines::CreatePipelineBillboards(common::crc_t crc, std::string_view name)
{
	if (mpPipelineMaps[kDynamicPipelineBillboards].contains(crc))
	{
		return;
	}

	AddPipeline(kDynamicPipelineBillboards, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kIndirectHostVisible, PipelineFlags::kSampleShading, PipelineFlags::kAlphaBlend, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(data::kShadersParticlesBillboardsvertCrc), &mrShaders.at(data::kShadersParticlesBillboardsfragCrc)},
		.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = gpBufferManager->mpDynamicStorageBuffers[kBufferMain].at(crc).data()},
		},
	});
}

void DynamicPipelines::CreateDepositPipeline(DynamicPipelineType eType, common::crc_t crc, std::string_view name, common::crc_t vertexShaderCrc, common::crc_t fragmentShaderCrc, const Texture& rTargetTexture, const DescriptorInfo& rTextureDescriptor, VkBuffer* pVkOccupancyBuffer)
{
	if (mpPipelineMaps[eType].contains(crc))
	{
		return;
	}

	AddPipeline(eType, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kRenderTarget, PipelineFlags::kPushConstants, PipelineFlags::kIndirectHostVisible, PipelineFlags::kAdd, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(vertexShaderCrc), &mrShaders.at(fragmentShaderCrc)},
		.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
		.vkTargetRenderPass = rTargetTexture.mVkRenderPass,
		.vkExtent3D = rTargetTexture.mInfo.vkExtent3D,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = gpBufferManager->mpDynamicStorageBuffers[kBufferMain].at(crc).data()},
			rTextureDescriptor,
			{.flags = DescriptorFlags::kStorageBuffer, .pVkBuffers = pVkOccupancyBuffer},
		},
	});
}

void DynamicPipelines::CreatePipelineHexShields(common::crc_t crc, std::string_view name)
{
	if (mpPipelineMaps[kDynamicPipelineHexShields].contains(crc))
	{
		return;
	}

	AddPipeline(kDynamicPipelineHexShields, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants, PipelineFlags::kAlphaBlend, PipelineFlags::kDepthTest, PipelineFlags::kCullBack, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(data::kShadersObjectsHexShieldvertCrc), &mrShaders.at(data::kShadersObjectsHexShieldfragCrc)},
		.pVertexBuffer = &gpBufferManager->mModelMap.at(data::kModelsDualGeodesicIcosahedronDualGeodesicIcosahedrongltfMODELCrc),
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = gpBufferManager->mpDynamicStorageBuffers[kBufferMain].at(crc).data()},
			{.flags = DescriptorFlags::kCombinedSamplers, .textureCrc = TextureManager::kRawCubemapCrcs[gHexShieldSkyboxTexture.GetIndex()], .ePickerSlot = TexturePickerSlot::kHexShieldSkybox},
		},
	});
}

void DynamicPipelines::CreatePipelineHexShieldsLighting(common::crc_t crc, std::string_view name)
{
	if (mpPipelineMaps[kDynamicPipelineHexShieldsLighting].contains(crc))
	{
		return;
	}

	// Shares the main HexShields pipeline's storage buffer.
	AddPipeline(kDynamicPipelineHexShieldsLighting, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kRenderTarget, PipelineFlags::kPushConstants, PipelineFlags::kMax, PipelineFlags::kIndirectHostVisible, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(data::kShadersObjectsHexShieldvertCrc), &mrShaders.at(data::kShadersObjectsHexShieldLightingfragCrc)},
		.pVertexBuffer = &gpBufferManager->mModelMap.at(data::kModelsDualGeodesicIcosahedronDualGeodesicIcosahedrongltfMODELCrc),
		.vkTargetRenderPass = gpTextureManager->mRenderTargetTextures.mLightingVkRenderPass,
		.vkExtent3D = gpTextureManager->mRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = gpBufferManager->mpDynamicStorageBuffers[kBufferMain].at(crc).data()},
		},
	});
}

void DynamicPipelines::CreateFlipbookParticlePipelines(common::crc_t crc, std::string_view name, int64_t iInitialCapacity, Texture** ppTextures)
{
	Buffer* pStorageBuffers = gpBufferManager->CreateDynamicBuffer(crc, kBufferMain, name, sizeof(shaders::FlipbookParticleLayout), iInitialCapacity);

	Pipeline* pPipeline = AddPipeline(kDynamicPipelineFlipbookParticles, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants, PipelineFlags::kPremultipliedAlpha, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(data::kShadersParticlesFlipbookParticlesRendervertCrc), &mrShaders.at(data::kShadersParticlesFlipbookParticlesRenderfragCrc)},
		.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .iExplicitBinding = shaders::kiFlipbookRenderBindingParticles, .pBuffers = pStorageBuffers},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerSmoke}, .iExplicitBinding = shaders::kiFlipbookRenderBindingSmoke, .pTexture = &gpTextureManager->mRenderTargetTextures.mSmokeTextureOne},
			{.flags = DescriptorFlags::kCombinedSamplers, .iExplicitBinding = shaders::kiFlipbookRenderBindingElevation, .pTexture = &gpTextureManager->mRenderTargetTextures.mTerrainElevationTexture},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorder}, .iCount = shaders::kiExplosionFlipbookCount, .iExplicitBinding = shaders::kiFlipbookRenderBindingTextures, .ppTextures = ppTextures},
		},
	});
	// Keep descriptor registrations for lazy adoption/sampler updates while leaving chunk requests to the selected-style picker.
	pPipeline->mTextureCrcs.clear();
	pPipeline->mbTexturesRequested = true;

	Pipeline* pLightingPipeline = AddPipeline(kDynamicPipelineFlipbookParticlesLighting, crc,
	{
		.name = name,
		.flags = {PipelineFlags::kRenderTarget, PipelineFlags::kPushConstants, PipelineFlags::kMax, PipelineFlags::kIndirectHostVisible, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&mrShaders.at(data::kShadersParticlesFlipbookParticlesRendervertCrc), &mrShaders.at(data::kShadersParticlesFlipbookParticlesLightingfragCrc)},
		.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
		.vkTargetRenderPass = gpTextureManager->mRenderTargetTextures.mLightingVkRenderPass,
		.vkExtent3D = gpTextureManager->mRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .iExplicitBinding = shaders::kiFlipbookRenderBindingParticles, .pBuffers = pStorageBuffers},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorder}, .iCount = shaders::kiExplosionFlipbookCount, .iExplicitBinding = shaders::kiFlipbookRenderBindingTextures, .ppTextures = ppTextures},
		},
	});
	pLightingPipeline->mTextureCrcs.clear();
	pLightingPipeline->mbTexturesRequested = true;
}

void DynamicPipelines::UpdateAllModelPipelineDescriptors(int64_t iCommandBuffer, int64_t iBinding, Buffer* pBuffer)
{
	for (const auto& [rCrc, rpPipeline] : mpModelPipelineMaps[kDynamicModelPipelineModel])
	{
		rpPipeline->UpdateStorageBufferDescriptors(iCommandBuffer, iBinding, pBuffer);
	}
	for (const auto& [rCrc, rpPipeline] : mpModelPipelineMaps[kDynamicModelPipelineModelShadow])
	{
		rpPipeline->UpdateStorageBufferDescriptors(iCommandBuffer, iBinding, pBuffer);
	}
}

bool DynamicPipelines::HasLightingDeposits() const
{
	return std::ranges::any_of(kpeLightingDepositPipelineTypes, [this](DynamicPipelineType eType)
	{
		return std::ranges::any_of(std::views::values(mpPipelineMaps[eType]), [](const Pipeline* pPipeline)
		{
			return pPipeline->miLastInstanceCount > 0;
		});
	});
}

} // namespace engine

#endif // defined(BT_CLIENT)
