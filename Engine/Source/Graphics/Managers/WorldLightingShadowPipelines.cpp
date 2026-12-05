#if defined(BT_CLIENT)

#include "Graphics/Managers/WorldLightingShadowPipelines.h"

#include "Data/Shader.h"
#include "Data/Texture.h"
#include "Graphics/Managers/PipelineManager.h"

namespace engine
{

void WorldLightingShadowPipelines::CreateLightingPipelines()
{
	RenderTargetTextures& rTextures = gpTextureManager->mRenderTargetTextures;
	int64_t iPassCount = std::ssize(rTextures.mSpreadTextures);

	// Right-size to active passes up front so Pipeline element addresses stay stable for TextureDescriptors registrations
	// (Pipeline is non-movable, so assign a fresh vector rather than resize).
	gpPipelineManager->mSpreadPipelines = std::vector<Pipeline>(iPassCount);
	gpPipelineManager->mSpreadPipelineNames.resize(iPassCount);

	// Spread pipelines (radial directional spread, fragment shader with MRT)
	// Pass 0 reads deposit textures, passes 1+ read previous pass spread textures
	// kIndirectHostVisible gives each pass a per-framebuffer VkDrawIndexedIndirectCommand slot so the refresh
	// predicate can suppress the chain without re-recording the Main CB. The flag also defers the Pipeline::Create
	// texture request to the first WriteIndirectBuffer with instances, which is a no-op here: these pipelines bind
	// only render-target textures, never disk-loaded chunks.
	for (int64_t i = 0; i < iPassCount; ++i)
	{
		gpPipelineManager->mSpreadPipelineNames.at(i) = std::format("LightingSpread{}", i);
		gpPipelineManager->mSpreadPipelines.at(i).Create(
		{
			.name = gpPipelineManager->mSpreadPipelineNames.at(i),
			.flags = {PipelineFlags::kRenderTarget, PipelineFlags::kPushConstants, PipelineFlags::kIndirectHostVisible},
			.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersQuadsQuadsFullscreenvertCrc), &gpPipelineManager->mShaders.at(data::kShadersLightingLightingSpreadfragCrc)},
			.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
			.vkTargetRenderPass = rTextures.mSpreadVkRenderPass,
			.vkExtent3D = rTextures.mSpreadTextures.at(i)[0].mInfo.vkExtent3D,
			.iColorAttachmentCount = 6,
			.descriptorInfos =
			{
				{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
				{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = i == 0 ? &rTextures.mpLightingTextures[0] : &rTextures.mSpreadTextures.at(i - 1)[0]},
				{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = i == 0 ? &rTextures.mpLightingTextures[1] : &rTextures.mSpreadTextures.at(i - 1)[1]},
				{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = i == 0 ? &rTextures.mpLightingTextures[2] : &rTextures.mSpreadTextures.at(i - 1)[2]},
				{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &rTextures.mTerrainElevationTexture},
			},
		});
	}

	// Combine pipeline (tone map spread float16 → UNORM, all 3 colors).
	// kUpdateAfterBind enables VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT on sourcesR/G/B so only active pass slots [0, iPassCount) are written.
	Texture* ppSpreadRed[shaders::kiMaxSpreadPasses] {};
	Texture* ppSpreadGreen[shaders::kiMaxSpreadPasses] {};
	Texture* ppSpreadBlue[shaders::kiMaxSpreadPasses] {};
	for (int64_t i = 0; i < iPassCount; ++i)
	{
		ppSpreadRed[i] = &rTextures.mSpreadOnlyTextures.at(i)[0];
		ppSpreadGreen[i] = &rTextures.mSpreadOnlyTextures.at(i)[1];
		ppSpreadBlue[i] = &rTextures.mSpreadOnlyTextures.at(i)[2];
	}
	gpPipelineManager->mCombinePipeline.Create(
	{
		.name = "LightCombine",
		.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersLightingLightCombinecompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kCombinedSamplers, .iCount = iPassCount, .ppTextures = ppSpreadRed},
			{.flags = DescriptorFlags::kCombinedSamplers, .iCount = iPassCount, .ppTextures = ppSpreadGreen},
			{.flags = DescriptorFlags::kCombinedSamplers, .iCount = iPassCount, .ppTextures = ppSpreadBlue},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[0]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[1]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[2]},
		},
	});

	// The temporal shader gets its extent from imageSize() and EMA-blends reprojected history into the directional
	// storage images in place.
	gpPipelineManager->mLightingTemporalPipeline.Create(
	{
		.name = "LightingTemporal",
		.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersLightingLightingTemporalcompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &rTextures.mpLightingHistoryTextures[0]},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &rTextures.mpLightingHistoryTextures[1]},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &rTextures.mpLightingHistoryTextures[2]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[0]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[1]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[2]},
		},
	});

	gpPipelineManager->mLightingHistoryCopyPipeline.Create(
	{
		.name = "LightingHistoryCopy",
		.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersLightingLightingHistoryCopycompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[0]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[1]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpCombineTextures[2]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mAmbientCombineTexture},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpLightingHistoryTextures[0]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpLightingHistoryTextures[1]},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rTextures.mpLightingHistoryTextures[2]},
		},
	});
}

void WorldLightingShadowPipelines::CreatePipelineShadows()
{
	gpPipelineManager->mpPipelines[kPipelineShadowElevation].Create(
	{
		.name = "ShadowElevation",
		// kMax: islands' bounding rectangles may overlap (chain packs by hull); MAX-blend the per-island
		// heightmaps so the tallest terrain wins per pixel instead of last-draw-wins. RTT clears to
		// mfSeaFloorElevation (the shared ocean floor, the lowest any heightmap reaches), so single-island
		// pixels are unchanged (max(floor, v) == v).
		.flags = {PipelineFlags::kRenderTarget, PipelineFlags::kPushConstants, PipelineFlags::kIndirectHostVisible, PipelineFlags::kMax, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersQuadsQuadsAxisAlignedVisibleAreavertCrc), &gpPipelineManager->mShaders.at(data::kShadersTerrainTerrainElevationfragCrc)},
		.pVertexBuffer = &gpBufferManager->mQuadsVertexBuffer,
		.vkTargetRenderPass = gpTextureManager->mRenderTargetTextures.mShadowElevationTexture.mVkRenderPass,
		.vkExtent3D = gpTextureManager->mRenderTargetTextures.mShadowElevationTexture.mInfo.vkExtent3D,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = gpIslands->mIslandsStorageBuffers.data()},
			// The unflagged default keeps this offscreen shadow prepass linear without player-facing anisotropy.
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kBindlessArrayConsumer}, .iCount = shaders::kiMaxIslands, .ppTextures = gpTextureManager->mRenderTargetTextures.mElevationTextures.data()}, // set=1 binding 2 (elevation)
		},
	});

	struct ShadowComputePipelineDescription
	{
		Pipelines ePipeline;
		std::string_view name;
		common::crc_t shaderCrc;
		Texture* pSourceTexture = nullptr;
		Texture* pTargetTexture = nullptr;
	};
	RenderTargetTextures& rTextures = gpTextureManager->mRenderTargetTextures;
	ShadowComputePipelineDescription pShadowComputePipelineDescriptions[]
	{
		{.ePipeline = kPipelineShadow, .name = "Shadow", .shaderCrc = data::kShadersShadowShadowcompCrc, .pSourceTexture = &rTextures.mShadowElevationTexture, .pTargetTexture = &rTextures.mShadowTexture},
		{.ePipeline = kPipelineShadowBlurH, .name = "ShadowBlurH", .shaderCrc = data::kShadersShadowShadowBlurHcompCrc, .pSourceTexture = &rTextures.mShadowTexture, .pTargetTexture = &rTextures.mShadowBlurIntermediateTexture},
		{.ePipeline = kPipelineShadowBlurV, .name = "ShadowBlurV", .shaderCrc = data::kShadersShadowShadowBlurVcompCrc, .pSourceTexture = &rTextures.mShadowBlurIntermediateTexture, .pTargetTexture = &rTextures.mShadowBlurTexture},
		{.ePipeline = kPipelineObjectShadowsBlurH, .name = "ObjectShadowsBlurH", .shaderCrc = data::kShadersShadowObjectShadowsBlurHcompCrc, .pSourceTexture = &rTextures.mObjectShadowsTexture, .pTargetTexture = &rTextures.mObjectShadowsBlurIntermediateTexture},
		{.ePipeline = kPipelineObjectShadowsBlurV, .name = "ObjectShadowsBlurV", .shaderCrc = data::kShadersShadowObjectShadowsBlurVcompCrc, .pSourceTexture = &rTextures.mObjectShadowsBlurIntermediateTexture, .pTargetTexture = &rTextures.mObjectShadowsBlurTexture},
		// Temporal accumulation: gather the reprojected last-refresh shadow and blend it in place into
		// mShadowBlurTexture. ShadowHistoryCopy then refreshes the distinct history image over the final window.
		{.ePipeline = kPipelineShadowTemporal, .name = "ShadowTemporal", .shaderCrc = data::kShadersShadowShadowTemporalcompCrc, .pSourceTexture = &rTextures.mShadowHistoryTexture, .pTargetTexture = &rTextures.mShadowBlurTexture},
	};
	for (const ShadowComputePipelineDescription& rDescription : pShadowComputePipelineDescriptions)
	{
		gpPipelineManager->mpPipelines[rDescription.ePipeline].Create(
		{
			.name = rDescription.name,
			.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible},
			.ppShaders = {&gpPipelineManager->mShaders.at(rDescription.shaderCrc)},
			.descriptorInfos =
			{
				{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
				{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = rDescription.pSourceTexture},
				{.flags = DescriptorFlags::kStorageImages, .pTexture = rDescription.pTargetTexture},
			},
		});
	}

	gpPipelineManager->mpPipelines[kPipelineShadowHistoryCopy].Create(
	{
		.name = "ShadowHistoryCopy",
		.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersShadowShadowHistoryCopycompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &gpTextureManager->mRenderTargetTextures.mShadowBlurTexture},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &gpTextureManager->mRenderTargetTextures.mShadowHistoryTexture},
		},
	});
}

void WorldLightingShadowPipelines::CreateLightingBlurPipelines()
{
	// Lighting texture pre-blur pipelines (descriptors rebound per-texture at blur time, one set per framebuffer so a blur
	// recorded for one framebuffer never rewrites a set another in-flight frame binds)
	gpPipelineManager->mpPipelines[kPipelineLightingBlurH].Create(
	{
		.name = "LightingBlurH",
		.flags = {PipelineFlags::kCompute, PipelineFlags::kPushConstants, PipelineFlags::kPerCommandBuffer},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersLightingLightingBlurHcompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mWhiteTexture},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &gpTextureManager->mRenderTargetTextures.mpCombineTextures[0]},
		},
	});

	gpPipelineManager->mpPipelines[kPipelineLightingBlurV].Create(
	{
		.name = "LightingBlurV",
		.flags = {PipelineFlags::kCompute, PipelineFlags::kPushConstants, PipelineFlags::kPerCommandBuffer},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersLightingLightingBlurVcompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mWhiteTexture},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &gpTextureManager->mRenderTargetTextures.mpCombineTextures[0]},
		},
	});
}

void WorldLightingShadowPipelines::CreateLightingShadowDependentPipelines()
{
	// Resolve the water normal atlas Texture* pointers from kpWaterNormalCrcs. mTextureMap (unordered_map) is pointer-stable.
	for (int64_t i = 0; i < TextureManager::kiWaterNormalCount; ++i)
	{
		gpPipelineManager->mppWaterNormalTextures[i] = &gpTextureManager->mTextureMap.at(TextureManager::kpWaterNormalCrcs[i]);
	}
	for (int64_t i = 0; i < TextureManager::kiWaterFoamTextureCount; ++i)
	{
		gpPipelineManager->mppWaterFoamTextures[i] = &gpTextureManager->mTextureMap.at(TextureManager::kpWaterFoamCrcs[i]);
	}
	for (int64_t i = 0; i < TextureManager::kiWaterFoamBreakupTextureCount; ++i)
	{
		gpPipelineManager->mppWaterFoamBreakupTextures[i] = &gpTextureManager->mTextureMap.at(TextureManager::kpWaterFoamBreakupCrcs[i]);
	}

	gpPipelineManager->mpPipelines[kPipelineTerrain].Create(
	{
		.name = "Terrain",
		// Terrain records one vkCmdDrawIndexedIndirect per island template in CommandBufferRecordMain from Islands' per-template indirect buffers.
		.flags = {PipelineFlags::kDepthTest, PipelineFlags::kDepthWrite, PipelineFlags::kCullBack, PipelineFlags::kUpdateAfterBind},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersTerrainTerrainvertCrc), &gpPipelineManager->mShaders.at(data::kShadersTerrainTerrainfragCrc)},
		// pVertexBuffer is null: vertex buffer is per-island and bound at draw time. Vertex input
		// stride and attribute layout come from shader reflection (Terrain.vert declares vec2 f2InPosition).
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorder}, .iCount = static_cast<int64_t>(std::size(gpTextureManager->mRenderTargetTextures.mppLightingFinalTextures)), .ppTextures = gpTextureManager->mRenderTargetTextures.mppLightingFinalTextures},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorderWhite}, .pTexture = &gpTextureManager->mRenderTargetTextures.mShadowBlurTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mRenderTargetTextures.mTerrainElevationTexture},
			// Bindless per-island color / normal / AO arrays.
			// Compositing fragment shader indexes these with the per-instance `uiTextureSlot` forwarded
			// from Terrain.vert; `kSamplerClamp` matches the per-slot RegisterTextureBinding flag in
			// IslandTerrainResidency.cpp so descriptor writes line up with the sampler descriptor layout.
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp, DescriptorFlags::kBindlessArrayConsumer}, .iCount = shaders::kiMaxIslands, .ppTextures = gpTextureManager->mRenderTargetTextures.mColorTextures.data()}, // set=1 binding 6 (color)
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp, DescriptorFlags::kBindlessArrayConsumer}, .iCount = shaders::kiMaxIslands, .ppTextures = gpTextureManager->mRenderTargetTextures.mNormalsTextures.data()}, // set=1 binding 7 (normals)
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp, DescriptorFlags::kBindlessArrayConsumer}, .iCount = shaders::kiMaxIslands, .ppTextures = gpTextureManager->mRenderTargetTextures.mAmbientOcclusionTextures.data()}, // set=1 binding 8 (ambient occlusion)
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerSmoke}, .pTexture = &gpTextureManager->mRenderTargetTextures.mSmokeTextureOne},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC7Rock0jpgCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC5SandNormal0jpgCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC5SandNormal1pngCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC5SandNormal2pngCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC7SandpngCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC5RockNormal1jpgCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC5RockNormal2jpgCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesTerrainBC5RockNormal4jpgCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorder}, .pTexture = &gpTextureManager->mRenderTargetTextures.mAmbientCombineTexture},
			// AxisAlignedQuadLayout instance buffer used by Terrain.vert to transform island-local
			// mesh vertices into world space (set=1 binding=19). Mirrors kPipelineShadowElevation's
			// SSBO usage; gl_InstanceIndex is supplied per-island via firstInstance at draw time.
			{.flags = DescriptorFlags::kPerCommandBufferStorageBuffers, .pBuffers = gpIslands->mIslandsStorageBuffers.data()},
			// Bindless per-island material masks use set=1 binding=20; packed RGBA stores Rock/Sand/Snow/Flow. The masks follow the SSBO so fragment
			// bindings 9..18 and the Terrain.vert SSBO at 19 stay fixed.
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerClamp, DescriptorFlags::kBindlessArrayConsumer}, .iCount = shaders::kiMaxIslands, .ppTextures = gpTextureManager->mRenderTargetTextures.mMasksTextures.data()}, // set=1 binding 20 (masks)
			// The kVkFormatTerrainElevationSdf per-island heightmaps occupy kiTerrainBindingOwnHeightmap (set=1) after masks at 20.
			// Terrain.vert sinks vertices below the island's own zero-out threshold to the sea floor, and Terrain.frag reads
			// per-fragment own elevation for grass/soil classification, the land gate, and rock normal UV offset. Sharing the
			// prepasses' array lets per-slot RegisterTextureBinding and eviction update this binding.
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerElevation, DescriptorFlags::kBindlessArrayConsumer}, .iCount = shaders::kiMaxIslands, .iExplicitBinding = shaders::kiTerrainBindingOwnHeightmap, .ppTextures = gpTextureManager->mRenderTargetTextures.mElevationTextures.data()}, // ownHeightmapSamplers
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .iExplicitBinding = shaders::kiTerrainBindingNoise, .textureCrc = data::kTexturesWaterBC4NoisepngCrc}, // noiseTextureSampler
		},
	});

	// 3-cascade GPU FFT medium-wave compute pipelines (Spectrum -> TimeStep -> Inverse H/V -> Merge).
	static constexpr std::string_view kpWaterFftSpectrumNames[shaders::kiWaterFftCascadeCount] = {"WaterFftSpectrum0", "WaterFftSpectrum1", "WaterFftSpectrum2"};
	static constexpr std::string_view kpWaterFftTimeStepNames[shaders::kiWaterFftCascadeCount] = {"WaterFftTimeStep0", "WaterFftTimeStep1", "WaterFftTimeStep2"};
	static constexpr std::string_view kpWaterFftInverseNames[shaders::kiWaterFftCascadeCount] = {"WaterFftInverse0", "WaterFftInverse1", "WaterFftInverse2"};
	static constexpr std::string_view kpWaterFftMergeNames[shaders::kiWaterFftCascadeCount] = {"WaterFftMerge0", "WaterFftMerge1", "WaterFftMerge2"};
	RenderTargetTextures& rWaterTextures = gpTextureManager->mRenderTargetTextures;
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftSpectrumPipelines[i].Create(
		{
			.name = kpWaterFftSpectrumNames[i],
			.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants},
			.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersWaterWaterFftSpectrumcompCrc)},
			.descriptorInfos =
			{
				{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
				{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftSpectrumBindingH0, .pTexture = &rWaterTextures.mpWaterFftH0Textures[i]},
			},
		});

		gpPipelineManager->mpWaterFftTimeStepPipelines[i].Create(
		{
			.name = kpWaterFftTimeStepNames[i],
			.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants},
			.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersWaterWaterFftTimeStepcompCrc)},
			.descriptorInfos =
			{
				{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
				{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftTimeStepBindingH0, .pTexture = &rWaterTextures.mpWaterFftH0Textures[i]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftTimeStepBindingScratchA0, .pTexture = &rWaterTextures.mpWaterFftScratchATextures[i][0]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftTimeStepBindingScratchA1, .pTexture = &rWaterTextures.mpWaterFftScratchATextures[i][1]},
			},
		});

		gpPipelineManager->mpWaterFftInversePipelines[i].Create(
		{
			.name = kpWaterFftInverseNames[i],
			.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants},
			.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersWaterWaterFftInversecompCrc)},
			.descriptorInfos =
			{
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftInverseBindingScratchA0, .pTexture = &rWaterTextures.mpWaterFftScratchATextures[i][0]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftInverseBindingScratchA1, .pTexture = &rWaterTextures.mpWaterFftScratchATextures[i][1]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftInverseBindingScratchB0, .pTexture = &rWaterTextures.mpWaterFftScratchBTextures[i][0]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftInverseBindingScratchB1, .pTexture = &rWaterTextures.mpWaterFftScratchBTextures[i][1]},
			},
		});

		gpPipelineManager->mpWaterFftMergePipelines[i].Create(
		{
			.name = kpWaterFftMergeNames[i],
			.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible, PipelineFlags::kPushConstants},
			.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersWaterWaterFftMergecompCrc)},
			.descriptorInfos =
			{
				{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
				{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftMergeBindingScratchA0, .pTexture = &rWaterTextures.mpWaterFftScratchATextures[i][0]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftMergeBindingScratchA1, .pTexture = &rWaterTextures.mpWaterFftScratchATextures[i][1]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftMergeBindingDisplacement, .pTexture = &rWaterTextures.mpWaterFftDisplacementTextures[i]},
				{.flags = DescriptorFlags::kStorageImages, .iExplicitBinding = shaders::kiWaterFftMergeBindingDerivatives, .pTexture = &rWaterTextures.mpWaterFftDerivativesTextures[i]},
			},
		});
	}

	// Compute Gerstner displacement and Jacobian normal once per frame into two RGBA16F textures sampled by
	// Water.vert (kPipelineWater) via texelFetch per vertex. MainUniforms writes the indirect dispatch dimensions
	// each frame through WriteIndirectComputeBuffer to cover the active LOD region; the shader also bounds-checks
	// each thread against iWaterActiveQuad*.
	gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].Create(
	{
		.name = "WaterDisplacement",
		.flags = {PipelineFlags::kCompute, PipelineFlags::kIndirectHostVisible},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersWaterWaterDisplacementcompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &rWaterTextures.mTerrainElevationTexture},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rWaterTextures.mWaterDisplacementTexture},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &rWaterTextures.mWaterDisplacementNormalTexture},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .iCount = shaders::kiWaterFftCascadeCount, .iExplicitBinding = shaders::kiWaterBindingFftDisplacement, .ppTextures = rWaterTextures.mppWaterFftDisplacementTextures},
		},
	});

	gpPipelineManager->mpPipelines[kPipelineWaterFoam].Create(
	{
		.name = "WaterFoam",
		.flags = {PipelineFlags::kCompute},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersWaterWaterFoamcompCrc)},
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mRenderTargetTextures.mTerrainElevationTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mRenderTargetTextures.mWaterDisplacementNormalTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mRenderTargetTextures.mWaterFoamHistoryTexture},
			{.flags = DescriptorFlags::kStorageImages, .pTexture = &gpTextureManager->mRenderTargetTextures.mWaterFoamCurrentTexture},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerMirroredRepeat}, .iExplicitBinding = shaders::kiWaterFoamBindingSpawnNoise, .textureCrc = data::kTexturesSmokeBC4tex_glass_0001_MKjpgCrc},
		},
	});

	gpPipelineManager->mpPipelines[kPipelineWater].Create(
	{
		.name = "Water",
		.flags = {PipelineFlags::kAlphaBlend, PipelineFlags::kCullBack, PipelineFlags::kDepthTest, PipelineFlags::kDepthWrite, PipelineFlags::kDepthBias, PipelineFlags::kUpdateAfterBind, PipelineFlags::kIndirectHostVisible},
		.ppShaders = {&gpPipelineManager->mShaders.at(data::kShadersWaterWatervertCrc), &gpPipelineManager->mShaders.at(data::kShadersWaterWaterfragCrc)},
		.pVertexBuffer = &gpBufferManager->mWaterMeshBuffer,
		.descriptorInfos =
		{
			{.flags = DescriptorFlags::kGlobalLayoutUniformBuffers},
			{.flags = DescriptorFlags::kMainLayoutUniformBuffers},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorder}, .iCount = static_cast<int64_t>(std::size(gpTextureManager->mRenderTargetTextures.mppLightingFinalTextures)), .ppTextures = gpTextureManager->mRenderTargetTextures.mppLightingFinalTextures},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorderWhite}, .pTexture = &gpTextureManager->mRenderTargetTextures.mShadowBlurTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .pTexture = &gpTextureManager->mRenderTargetTextures.mTerrainElevationTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .textureCrc = TextureManager::kPrefilteredWaterCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .textureCrc = data::kTexturesWaterBC4NoisepngCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerMirroredRepeat}, .iCount = TextureManager::kiWaterNormalCount, .ppTextures = gpPipelineManager->mppWaterNormalTextures},
			{.flags = DescriptorFlags::kCombinedSamplers, .textureCrc = data::kTexturesWaterDepthLutpngCrc},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerSmoke}, .pTexture = &gpTextureManager->mRenderTargetTextures.mSmokeTextureOne},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerBorder}, .pTexture = &gpTextureManager->mRenderTargetTextures.mAmbientCombineTexture},
			// Compute-pre-computed Gerstner displacement + normal sampled in Water.vert via texelFetch.
			// Explicit bindings keep the shader-side numbers at 13/14 — binding 12 is intentionally
			// unused.
			{.flags = DescriptorFlags::kCombinedSamplers, .iExplicitBinding = shaders::kiWaterBindingDisplacement, .pTexture = &gpTextureManager->mRenderTargetTextures.mWaterDisplacementTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .iExplicitBinding = shaders::kiWaterBindingDisplacementNormal, .pTexture = &gpTextureManager->mRenderTargetTextures.mWaterDisplacementNormalTexture},
			{.flags = DescriptorFlags::kCombinedSamplers, .iExplicitBinding = shaders::kiWaterBindingFoam, .pTexture = &gpTextureManager->mRenderTargetTextures.mWaterFoamHistoryTexture},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerMirroredRepeat}, .iCount = TextureManager::kiWaterFoamTextureCount, .iExplicitBinding = shaders::kiWaterBindingFoamColor, .ppTextures = gpPipelineManager->mppWaterFoamTextures},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerMirroredRepeat}, .iCount = TextureManager::kiWaterFoamBreakupTextureCount, .iExplicitBinding = shaders::kiWaterBindingFoamBreakup, .ppTextures = gpPipelineManager->mppWaterFoamBreakupTextures},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .iCount = shaders::kiWaterFftCascadeCount, .iExplicitBinding = shaders::kiWaterBindingFftDisplacement, .ppTextures = rWaterTextures.mppWaterFftDisplacementTextures},
			{.flags = {DescriptorFlags::kCombinedSamplers, DescriptorFlags::kSamplerRepeat}, .iCount = shaders::kiWaterFftCascadeCount, .iExplicitBinding = shaders::kiWaterBindingFftDerivatives, .ppTextures = rWaterTextures.mppWaterFftDerivativesTextures},
		},
	});
}

} // namespace engine

#endif // defined(BT_CLIENT)
