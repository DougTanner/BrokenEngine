#if defined(BT_CLIENT)

#include "Ui/SmokeWrappersBase.h"
#include "Ui/WindWrappersBase.h"
#include "Render.h"

namespace engine
{

void RenderWindGlobal(int64_t iCommandBuffer)
{
	// Step from the Graphics frame delta, which the skipped-render resume resets so a minimize does not land as one step.
	static float sfWindTime = 0.0f;
	float fDeltaTime = gbGameplayPaused ? 0.0f : common::NanosecondsToFloatSeconds<float>(gpGraphics->mRenderFrameDeltaNanoseconds);
	sfWindTime += fDeltaTime * gWindTimeScale.mfCurrent;

	shaders::GlobalLayout& rGlobalLayout = *reinterpret_cast<shaders::GlobalLayout*>(&gpBufferManager->mGlobalLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);

	rGlobalLayout.fWindAdvectionScaleHigh = gWindAdvectionScaleHigh.mfCurrent;
	rGlobalLayout.fWindAdvectionScaleLow = gWindAdvectionScaleLow.mfCurrent;
	rGlobalLayout.fWindSwirlScaleHigh = gWindSwirlScaleHigh.mfCurrent;
	rGlobalLayout.fWindSwirlScaleLow = gWindSwirlScaleLow.mfCurrent;
	rGlobalLayout.fWindSwirlAmountHigh = gWindSwirlAmountHigh.mfCurrent;
	rGlobalLayout.fWindSwirlAmountLow = gWindSwirlAmountLow.mfCurrent;
	rGlobalLayout.fWindSwirlSpeedHigh = gWindSwirlSpeedHigh.mfCurrent;
	rGlobalLayout.fWindSwirlSpeedLow = gWindSwirlSpeedLow.mfCurrent;
	rGlobalLayout.fWindVorticityConfinementHigh = gWindVorticityConfinementHigh.mfCurrent;
	rGlobalLayout.fWindVorticityConfinementLow = gWindVorticityConfinementLow.mfCurrent;
	rGlobalLayout.fWindDecayHigh = gWindDecayHigh.mfCurrent;
	rGlobalLayout.fWindDecayLow = gWindDecayLow.mfCurrent;
	rGlobalLayout.fWindMomentumHigh = gWindMomentumHigh.mfCurrent;
	rGlobalLayout.fWindMomentumLow = gWindMomentumLow.mfCurrent;
	rGlobalLayout.fWindThresholdLow = gWindThresholdLow.mfCurrent;
	rGlobalLayout.fWindThresholdRangeInverse = 1.0f / std::max(gWindThresholdHigh.mfCurrent - gWindThresholdLow.mfCurrent, 0.001f);
	rGlobalLayout.fWindToSmokeStrength = gWindToSmokeStrength.mfCurrent;
	// Wind shader params are tuned against a kfWindReferenceFramesPerSecond step; normalize the per-frame delta to that reference rate.
	static constexpr float kfWindReferenceFramesPerSecond = 60.0f;
	float fTimeScale = fDeltaTime * kfWindReferenceFramesPerSecond * gWindTimeScale.mfCurrent;
	rGlobalLayout.fWindTimeScale = fTimeScale;
	rGlobalLayout.fWindConstantDecay = 1.0e-3f * fTimeScale;
	rGlobalLayout.fWindTime = sfWindTime;
	rGlobalLayout.fWindSmokeRetention = gWindSmokeRetention.mfCurrent;
	rGlobalLayout.fWindToSmokePower = gWindToSmokePower.mfCurrent;
	rGlobalLayout.fWindDiffusionHigh = gWindDiffusionHigh.mfCurrent;
	rGlobalLayout.fWindDiffusionLow = gWindDiffusionLow.mfCurrent;

	rGlobalLayout.fWindSmokeAdvection = gWindSmokeAdvection.mfCurrent;

	int64_t iWindWidth = gpTextureManager->mRenderTargetTextures.mWindTextureOne.mInfo.vkExtent3D.width;
	int64_t iWindHeight = gpTextureManager->mRenderTargetTextures.mWindTextureOne.mInfo.vkExtent3D.height;
	int64_t iWindTilesX = TileCount(iWindWidth);
	int64_t iWindTilesY = TileCount(iWindHeight);
	rGlobalLayout.uiWindTilesX = static_cast<uint32_t>(iWindTilesX);
	rGlobalLayout.uiWindTilesY = static_cast<uint32_t>(iWindTilesY);
	rGlobalLayout.f2WindTilesInverse.x = 1.0f / static_cast<float>(iWindTilesX);
	rGlobalLayout.f2WindTilesInverse.y = 1.0f / static_cast<float>(iWindTilesY);

	giWindTextureIndex = 1 - giWindTextureIndex;

	rGlobalLayout.fWindTextureIndex = static_cast<float>(giWindTextureIndex);

	// Only the dilate for the texture being written runs, so the other texture's occupancy keeps marking its stored wind
	// until that texture is written.
	int64_t iDilateGroups = (iWindTilesX * iWindTilesY + shaders::kiOccupancyDilateGroupSize - 1) / shaders::kiOccupancyDilateGroupSize;
	gpPipelineManager->mpPipelines[kPipelineWindOccupancyDilateA].WriteIndirectComputeBuffer(iCommandBuffer, iDilateGroups, 1, giWindTextureIndex == 0 ? 1 : 0);
	gpPipelineManager->mpPipelines[kPipelineWindOccupancyDilateB].WriteIndirectComputeBuffer(iCommandBuffer, iDilateGroups, 1, giWindTextureIndex == 1 ? 1 : 0);
}

} // namespace engine

#endif // defined(BT_CLIENT)
