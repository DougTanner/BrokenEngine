#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"
#include "WaterUniformsInternal.h"

namespace engine
{

constexpr float kfWaterFoamLadderRatio = 1.25f;
constexpr float kfWaterFoamLadderAnchor = 1.12f * game::kfFramingMaximum;
constexpr float kfWaterFoamLadderShrinkHysteresis = 1.08f;

static float WaterFoamLadderFraming(int64_t iRung)
{
	return kfWaterFoamLadderAnchor * std::pow(kfWaterFoamLadderRatio, static_cast<float>(iRung));
}

// Tightest integer rung k such that WaterFoamLadderFraming(k) >= fTargetFraming.
static int64_t TightestWaterFoamLadderRung(float fTargetFraming)
{
	int64_t iRung = static_cast<int64_t>(std::ceil(std::log(fTargetFraming / kfWaterFoamLadderAnchor) / std::log(kfWaterFoamLadderRatio)));
	while (WaterFoamLadderFraming(iRung) < fTargetFraming)
	{
		++iRung;
	}
	while (WaterFoamLadderFraming(iRung - 1) >= fTargetFraming)
	{
		--iRung;
	}
	return iRung;
}

bool WaterFoamActive()
{
	return gWaterFoamSystemEnabled.Get<bool>() && gWaterLevel.Get<int64_t>() > static_cast<int64_t>(GraphicsQualityLevel::kLow);
}

void PopulateWaterFoam(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime)
{
	static TemporalAreaLatch sTemporalAreaLatch {};
	static RetainedAreaBasis sRetainedAreaBasis {};
	static XMFLOAT4A sf4PreviousVisibleArea {};
	static int64_t siWaterFoamLadderRung = 0;
	static bool sbHistoryMayContainBeachFoam = false;
	static std::chrono::duration<double> sPreviousElapsedTime(0.0);
	static std::chrono::steady_clock::time_point sPreviousUpdate {};

	VkExtent3D vkFoamExtent = gpTextureManager->mRenderTargetTextures.mWaterFoamTextureOne.mInfo.vkExtent3D;
	int64_t iFoamWidth = static_cast<int64_t>(vkFoamExtent.width);
	int64_t iFoamHeight = static_cast<int64_t>(vkFoamExtent.height);
	float fFoamWidth = static_cast<float>(iFoamWidth);
	float fFoamHeight = static_cast<float>(iFoamHeight);

	// Track camera-cell shifts and compute the snapped footprint before the disabled return so published UVs stay
	// finite across disabled frames and distant cell jumps.
	XMFLOAT2 f2Shift = sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate);
	ShiftArea(sTemporalAreaLatch.f4CurrentArea, f2Shift);
	ShiftArea(sTemporalAreaLatch.f4PreviousArea, f2Shift);
	ShiftArea(sf4PreviousVisibleArea, f2Shift);

	bool bActive = WaterFoamActive();
	bool bBeachEnabled = !gWaterDisableBeachWaves.Get<bool>();
	bool bBeachDisabledEdge = !bBeachEnabled && sbHistoryMayContainBeachFoam;
	bool bClockReset = sTemporalAreaLatch.bInitialized && (sPreviousElapsedTime - elapsedTime) > kWaterFoamRewindThreshold;
	bool bReset = !bActive || !sTemporalAreaLatch.bInitialized || gbWaterFoamReset || bClockReset || bBeachDisabledEdge;

	// Latch covered framing onto a static geometric ladder with shrink hysteresis so small zoom or look-at height
	// changes keep exact 1:1 texel alignment instead of rescaling and bilinear-blurring retained foam every frame.
	XMVECTOR vecFootprintCenter = XMVectorAdd(engine::gpCamera->mVecPosition, XMVectorSet(0.0f, engine::gpCamera->mfTexelCenterOffsetNorth, 0.0f, 0.0f));
	float fCoveredFraming = engine::gpCamera->RenderFraming() * engine::gpCamera->mfTexelCoverageRatio;
	if (bReset || fCoveredFraming > WaterFoamLadderFraming(siWaterFoamLadderRung))
	{
		siWaterFoamLadderRung = TightestWaterFoamLadderRung(fCoveredFraming);
	}
	else if (fCoveredFraming * kfWaterFoamLadderShrinkHysteresis <= WaterFoamLadderFraming(siWaterFoamLadderRung - 1))
	{
		siWaterFoamLadderRung = TightestWaterFoamLadderRung(fCoveredFraming * kfWaterFoamLadderShrinkHysteresis);
	}
	float fLatchedFraming = WaterFoamLadderFraming(siWaterFoamLadderRung);
	WorldSizedTexelArea area = ComputeWorldSizedTexelArea(gExtraArea.mfCurrent, fLatchedFraming, fFoamWidth, fFoamHeight, gpSwapchainManager->mfAspectRatio, vecFootprintCenter);

	rGlobalLayout.water.f2WaterFoamTextureSizeInverse.x = 1.0f / fFoamWidth;
	rGlobalLayout.water.f2WaterFoamTextureSizeInverse.y = 1.0f / fFoamHeight;

	if (!bActive)
	{
		rGlobalLayout.water.iWaterFoamEnabled = 0;
		rGlobalLayout.water.iWaterFoamTextureIndex = 0;
		rGlobalLayout.water.f4WaterFoamArea = area.f4Area;
		PopulateAreaToUv(rGlobalLayout.water.waterFoamAreaToUv, area.f4Area);
		PopulateAreaToUv(rGlobalLayout.water.waterFoamPreviousAreaToUv, area.f4Area);
		rGlobalLayout.water.f4WaterFoamPreviousVisibleArea = {0.0f, 0.0f, 0.0f, 0.0f};
		rGlobalLayout.water.fWaterFoamBackfillDeltaTime = 0.0f;
		rGlobalLayout.water.fWaterFoamBackfillLowPhaseStep = 0.0f;
		rGlobalLayout.water.f4WaterFoamBackfillBeachWavePhaseStep = {0.0f, 0.0f, 0.0f, 0.0f};
		rGlobalLayout.water.fWaterFoamBackfillBeachSetPhaseStep = 0.0f;
		rGlobalLayout.water.iWaterFoamBackfillStepCount = 0;
		gPresentationContinuity.waterFoam = {.f4CurrentArea = area.f4Area, .f4PreviousArea = area.f4Area};
		sTemporalAreaLatch.bInitialized = false;
		sf4PreviousVisibleArea = {};
		sbHistoryMayContainBeachFoam = false;
		gpPipelineManager->mpPipelines[kPipelineWaterFoamA].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpPipelines[kPipelineWaterFoamB].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		return;
	}

	std::chrono::steady_clock::time_point updateTime = std::chrono::steady_clock::now();
	// Wave elapsedTime follows simulation time; foam lifetime uses wall time across render gaps and holds while gameplay is paused.
	float fWallDeltaTime = !bReset ? std::chrono::duration<float>(updateTime - sPreviousUpdate).count() : 0.0f;
	float fDeltaTime = !gbGameplayPaused ? fWallDeltaTime : 0.0f;

	// TemporalAreaLatch::Update clears its reset parameter; pass a scratch copy so bReset stays intact below.
	bool bLatchReset = bReset;
	sTemporalAreaLatch.Update(area.f4Area, bLatchReset, 1.0f);
	gbWaterFoamReset = false;

	giWaterFoamTextureIndex = 1 - giWaterFoamTextureIndex;
	int64_t iGroupsX = TileCount(iFoamWidth);
	int64_t iGroupsY = TileCount(iFoamHeight);
	gpPipelineManager->mpPipelines[kPipelineWaterFoamA].WriteIndirectComputeBuffer(iCommandBuffer, iGroupsX, iGroupsY, giWaterFoamTextureIndex == 0 ? 1 : 0);
	gpPipelineManager->mpPipelines[kPipelineWaterFoamB].WriteIndirectComputeBuffer(iCommandBuffer, iGroupsX, iGroupsY, giWaterFoamTextureIndex == 1 ? 1 : 0);

	rGlobalLayout.water.f4WaterFoamArea = sTemporalAreaLatch.f4CurrentArea;
	PopulateAreaToUv(rGlobalLayout.water.waterFoamAreaToUv, sTemporalAreaLatch.f4CurrentArea);
	PopulateAreaToUv(rGlobalLayout.water.waterFoamPreviousAreaToUv, sTemporalAreaLatch.f4PreviousArea);
	rGlobalLayout.water.f4WaterFoamPreviousVisibleArea = bReset ? shaders::vec4 {} : shaders::vec4(sf4PreviousVisibleArea);
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	sf4PreviousVisibleArea = {rf4VisibleArea.x, rf4VisibleArea.y, rf4VisibleArea.z, rf4VisibleArea.w};
	rGlobalLayout.water.iWaterFoamTextureIndex = static_cast<int>(giWaterFoamTextureIndex);
	gPresentationContinuity.waterFoam = {.f4CurrentArea = sTemporalAreaLatch.f4CurrentArea, .f4PreviousArea = sTemporalAreaLatch.f4PreviousArea};

	float fJStart = gWaterFoamJStart.mfCurrent;
	float fJFull = std::min(gWaterFoamJFull.mfCurrent, fJStart - 0.001f);
	float fHalfLife = gWaterFoamHalfLife.mfCurrent;
	float fEmissionRate = gWaterFoamEmissionRate.mfCurrent;
	float fLowTimeScale = gWaterLowTimeScale.mfCurrent;
	int32_t iBackfillStepCount = 0;
	float fBackfillDeltaTime = 0.0f;
	if (fEmissionRate > 0.0f)
	{
		float fBackfillHorizon = 5.0f * fHalfLife;
		float fTargetStep = std::min(0.5f * fHalfLife, 0.50f * (0.15f / std::max(fLowTimeScale, 0.05f)));
		iBackfillStepCount = std::min(static_cast<int32_t>(std::ceil(fBackfillHorizon / fTargetStep)), 24);
		fBackfillDeltaTime = fBackfillHorizon / static_cast<float>(iBackfillStepCount);
	}
	rGlobalLayout.water.fWaterFoamEmissionRate = fEmissionRate;
	rGlobalLayout.water.fWaterFoamJStart = fJStart;
	rGlobalLayout.water.fWaterFoamJInverseRange = 1.0f / (fJStart - fJFull);
	rGlobalLayout.water.fWaterFoamDecayRate = std::log(2.0f) / fHalfLife;
	rGlobalLayout.water.fWaterFoamModelDepthInverse = 1.0f / gWaterFoamModelDepth.mfCurrent;
	rGlobalLayout.water.fWaterFoamDeltaTime = fDeltaTime;
	rGlobalLayout.water.fWaterFoamBackfillDeltaTime = fBackfillDeltaTime;
	rGlobalLayout.water.fWaterFoamBackfillLowPhaseStep = fLowTimeScale * fBackfillDeltaTime;
	double fBeachWavePhaseStep = static_cast<double>(gWaterBeachWaveSpeed.mfCurrent) * static_cast<double>(fBackfillDeltaTime);
	rGlobalLayout.water.f4WaterFoamBackfillBeachWavePhaseStep =
	{
		static_cast<float>(kpfBeachWaveRateRatios[0] * fBeachWavePhaseStep),
		static_cast<float>(kpfBeachWaveRateRatios[1] * fBeachWavePhaseStep),
		static_cast<float>(kpfBeachWaveRateRatios[2] * fBeachWavePhaseStep),
		static_cast<float>(kpfBeachWaveRateRatios[3] * fBeachWavePhaseStep),
	};
	rGlobalLayout.water.fWaterFoamBackfillBeachSetPhaseStep = gWaterBeachSetSpeed.mfCurrent * fBackfillDeltaTime;
	rGlobalLayout.water.iWaterFoamBackfillStepCount = iBackfillStepCount;
	rGlobalLayout.water.iWaterFoamReset = bReset ? 1 : 0;
	rGlobalLayout.water.iWaterFoamEnabled = 1;

	sPreviousElapsedTime = bReset ? elapsedTime : std::max(sPreviousElapsedTime, elapsedTime);
	sPreviousUpdate = updateTime;
	bool bMayEmitBeachFoam = bBeachEnabled && gWaterBeachSurfFoamEmission.mfCurrent > 0.0f && iBackfillStepCount > 0;
	if (bReset)
	{
		sbHistoryMayContainBeachFoam = bMayEmitBeachFoam;
	}
	else if (bMayEmitBeachFoam)
	{
		sbHistoryMayContainBeachFoam = true;
	}
}

} // namespace engine

#endif // defined(BT_CLIENT)
