#pragma once

#if defined(BT_CLIENT)

#include "DynamicPipelines.h"

namespace engine
{

enum Pipelines
{
	kPipelineLog,

	kPipelineObjectShadowsBlurH,
	kPipelineObjectShadowsBlurV,
	kPipelineShadow,
	kPipelineShadowBlurH,
	kPipelineShadowBlurV,
	kPipelineShadowTemporal,
	kPipelineShadowHistoryCopy,
	kPipelineShadowElevation,

	kPipelineTerrainElevation,
	kPipelineTerrain,

	kPipelineWater,
	kPipelineWaterDisplacement,
	kPipelineWaterFoamA,
	kPipelineWaterFoamB,

	kPipelineSmokeClearA,
	kPipelineSmokeClearB,
	kPipelineSmokeOccupancyDilate,
	kPipelineSmokeOccupancyDilateRemap,
	kPipelineSmokeSpreadComputeB,
	kPipelineSmokeSpreadComputeA,

	kPipelineWindOccupancyDilateA,
	kPipelineWindOccupancyDilateB,
	kPipelineWindSpreadComputeA,
	kPipelineWindSpreadComputeB,

	kPipelineLongParticlesSpawn,
	kPipelineLongParticlesUpdate,
	kPipelineLongParticlesRender,
	kPipelineSquareParticlesSpawn,
	kPipelineSquareParticlesUpdate,
	kPipelineSquareParticlesRender,

	kPipelineLightingBlurH,
	kPipelineLightingBlurV,

	kPipelineDebugTexture,

	kPipelineUiDepthPrepass,

	kPipelineDebugBox,
	kPipelineDebugSphere,
	kPipelineDebugCircle,
	kPipelineDebugLine,

	kPipelineHdrResolve,

	kPipelineCount,
};

class PipelineManager : public common::Singleton<PipelineManager>
{
public:

	PipelineManager();

	std::unordered_map<common::crc_t, Shader> mShaders;

	void CreateTerrainDataPipelines();
	void CreateSmokeWindPipelines();
	void CreateParticlePipelines();
	void CreateBloomPipelines();
	void CreateDebugRenderPipelines();

	Pipeline mpPipelines[kPipelineCount];

	Texture* mppExplosionFlipbookTextures[shaders::kiExplosionFlipbookCount] {};

	// Spread pipelines [pass]: radial directional spread, fragment shader with MRT
	std::vector<Pipeline> mSpreadPipelines;
	// Owns the spread pipeline name strings (PipelineInfo::name is a string_view that must outlive the Create call;
	// mirrors mShadowPipelineNames in DynamicPipelines)
	std::vector<std::string> mSpreadPipelineNames;

	// Combine pipeline (tone map accumulate → UNORM, all 3 colors in one dispatch)
	Pipeline mCombinePipeline;

	// Temporal-accumulation pass after combine: reprojects + EMA-blends the 3 directional combine outputs in place against history
	Pipeline mLightingTemporalPipeline;

	// Publishes temporal-blended directional combine outputs into distinct persistent history images.
	Pipeline mLightingHistoryCopyPipeline;

	// Per-cascade GPU compute FFT ocean solver pipelines (Spectrum -> TimeStep -> Inverse H/V -> Merge).
	Pipeline mpWaterFftSpectrumPipelines[shaders::kiWaterFftCascadeCount];
	Pipeline mpWaterFftTimeStepPipelines[shaders::kiWaterFftCascadeCount];
	Pipeline mpWaterFftInversePipelines[shaders::kiWaterFftCascadeCount];
	Pipeline mpWaterFftMergePipelines[shaders::kiWaterFftCascadeCount];

	// Multi-mip HDR bloom compute pipelines: downsample [0..N-1] and bottom-up in-place tent upsample [0..N-2].
	std::vector<Pipeline> mBloomDownsamplePipelines;
	std::vector<Pipeline> mBloomUpsamplePipelines;

	DynamicPipelines mDynamicPipelines = DynamicPipelines(mShaders);
};

inline PipelineManager* gpPipelineManager = nullptr;

} // namespace engine

#endif // defined(BT_CLIENT)
