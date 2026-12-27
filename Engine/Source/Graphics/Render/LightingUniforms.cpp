#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HeightLerpWrapperQuartet.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/PbrWrappersBase.h"
#include "Ui/ShadowWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"

#include "Graphics/Camera.h"

namespace engine
{

// The spread and combine settings describe the glow of a chain of this many passes. RenderLightingGlobal converts them to
// the active pass count, so a glow keeps about the same brightness and reach at gSpreadPassCount values near this one. Reach
// drifts at counts far from it, and the lowest counts lose nearly all reach and are too bright at the center.
constexpr int64_t kiSpreadReferencePassCount = 24;

// Scales the share of a spread pass's weight that its directional lobes carry: the weights average 1 / pi for the directional
// part and 1 for the uniform part.
static float ScaleDirectionalShare(float fDirectionality, float fScale)
{
	float fDirectionalWeight = fDirectionality / XM_PI;
	float fDirectionalShare = std::min(fScale * fDirectionalWeight / (1.0f - fDirectionality + fDirectionalWeight), 1.0f);
	return XM_PI * fDirectionalShare / (1.0f + (XM_PI - 1.0f) * fDirectionalShare);
}

static void PopulateLightingParameters(shaders::GlobalLayout& rGlobalLayout, bool bLightingEnabled)
{
	// Lighting mirrors the shadow area's raw-frustum-safe framing reference. RenderTargetTextures sizes deposit/spread/combine through
	// ExtraAreaDetailTextureSize with gExtraArea; textureWidth / gExtraArea pixels span the framing's reference-angle frustum at
	// mfLightingTexelFraming. The reference expands immediately outward, contracts at the existing rate inward, and never falls below
	// live framing times the coverage ratio. Actual clamped extents preserve device-independent coverage. For a settled footprint the grid
	// stays fixed; snap f4LightingArea, centered on the tilted footprint, to integer deposit texels because deposit rasterizes lights.
	// Spread/combine/temporal resample that world rectangle at their own resolutions.
	float fLightingTextureWidth = static_cast<float>(gpTextureManager->mRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D.width);
	float fLightingTextureHeight = static_cast<float>(gpTextureManager->mRenderTargetTextures.mpLightingTextures[0].mInfo.vkExtent3D.height);
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;

	XMVECTOR vecFootprintCenter = XMVectorAdd(engine::gpCamera->mVecPosition, XMVectorSet(0.0f, engine::gpCamera->mfTexelCenterOffsetNorth, 0.0f, 0.0f));
	WorldSizedTexelArea area = ComputeWorldSizedTexelArea(gExtraArea.mfCurrent, engine::gpCamera->mfLightingTexelFraming, fLightingTextureWidth, fLightingTextureHeight, gpSwapchainManager->mfAspectRatio, vecFootprintCenter);

	// Temporal accumulation publishes the current and previous world areas from the lighting refresh epoch, so its
	// temporal pass reprojects only from its previous refresh; a skip retains both.
	static TemporalAreaLatch sTemporalAreaLatch {};
	// Every rectangle retained across frames here is in the camera cell's frame; follow a camera cell change before
	// the refresh test compares them with this frame's areas.
	static RetainedAreaBasis sRetainedAreaBasis {};
	XMFLOAT2 f2Shift = sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate);
	ShiftArea(sTemporalAreaLatch.f4CurrentArea, f2Shift);
	ShiftArea(sTemporalAreaLatch.f4PreviousArea, f2Shift);

	if (bLightingEnabled)
	{
		// Scheduled refresh frames are the cadence's multiples, which the terrain shadow phase avoids when the cadences
		// share a factor.
		int64_t iLightingUpdateCadence = gLightingUpdateCadence.Get<int64_t>();
		bool bScheduledFrame = gpGraphics->miFrameCounter % iLightingUpdateCadence == 0;
		bool bRefresh = gbLightingTemporalReset || bScheduledFrame
		             || IsVisibleCenterOutsideArea(rf4VisibleArea, sTemporalAreaLatch.f4CurrentArea);
		gbLightingRefreshFrame = bRefresh;

		if (bRefresh)
		{
			rGlobalLayout.fLightingTemporalBlend = sTemporalAreaLatch.Update(area.f4Area, gbLightingTemporalReset, gLightingTemporalBlend.mfCurrent);
		}
		else
		{
			rGlobalLayout.fLightingTemporalBlend = sTemporalAreaLatch.fBlend;
		}
		rGlobalLayout.f4LightingArea = sTemporalAreaLatch.f4CurrentArea;
		PopulateAreaToUv(rGlobalLayout.lightingAreaToUv, sTemporalAreaLatch.f4CurrentArea);
		PopulateAreaToUv(rGlobalLayout.lightingAreaPreviousToUv, sTemporalAreaLatch.f4PreviousArea);
		gPresentationContinuity.lighting.f4CurrentArea = sTemporalAreaLatch.f4CurrentArea;
		gPresentationContinuity.lighting.f4PreviousArea = sTemporalAreaLatch.f4PreviousArea;
	}
	else
	{
		// Leave gbLightingTemporalReset unconsumed so re-enable refreshes from current data; publish area.f4Area
		// directly so UVs stay finite across cold boot and distant camera-cell jumps.
		gbLightingRefreshFrame = false;
		rGlobalLayout.f4LightingArea = area.f4Area;
		rGlobalLayout.fLightingTemporalBlend = 1.0f;
		PopulateAreaToUv(rGlobalLayout.lightingAreaToUv, area.f4Area);
		PopulateAreaToUv(rGlobalLayout.lightingAreaPreviousToUv, area.f4Area);
		gPresentationContinuity.lighting.f4CurrentArea = area.f4Area;
		gPresentationContinuity.lighting.f4PreviousArea = area.f4Area;
	}

	rGlobalLayout.f2LightingDepositSizeInverse.x = 1.0f / fLightingTextureWidth;
	rGlobalLayout.f2LightingDepositSizeInverse.y = 1.0f / fLightingTextureHeight;
}

void RenderLightingGlobal(int64_t iCommandBuffer)
{
	shaders::GlobalLayout& rGlobalLayout = *reinterpret_cast<shaders::GlobalLayout*>(&gpBufferManager->mGlobalLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);

	bool bLightingEnabled = gLightingEnabled.Get<bool>();

	rGlobalLayout.fLightingObjectsAdd = gLightingObjectsAdd.mfCurrent;

	float fCombineMaxBrightness = gCombineMaxBrightness.mfCurrent;
	float fCombineContrast = gCombineContrast.mfCurrent;
	float fCombineLinearStart = fCombineMaxBrightness * gCombineLinearStart.mfCurrent;
	float fCombineLinearLength = gCombineLinearLength.mfCurrent;
	float fCombineBlackTightness = fCombineLinearStart * gCombineBlackTightness.mfCurrent;
	rGlobalLayout.fCombineMaxBrightness = fCombineMaxBrightness;
	rGlobalLayout.fCombineContrast = fCombineContrast;
	rGlobalLayout.fCombineLinearStart = fCombineLinearStart;
	rGlobalLayout.fCombineBlackTightness = fCombineBlackTightness;
	rGlobalLayout.fCombineHuePreserve = gCombineHuePreserve.mfCurrent;

	// LightCombine.comp consumes the CPU-computed Uchimura segment constants S0/S1/CP.
	// The bounds documented at gCombineLinearStart keep P - S1 at or above its stated minimum across the slider domain.
	float fCombineLinearOutputSpan = (fCombineMaxBrightness - fCombineLinearStart) * fCombineLinearLength;
	float fCombineShoulderStart = fCombineLinearStart + fCombineLinearOutputSpan;
	rGlobalLayout.fCombineShoulderInputStart = fCombineLinearStart + fCombineLinearOutputSpan / fCombineContrast;
	rGlobalLayout.fCombineShoulderOutputStart = fCombineShoulderStart;
	rGlobalLayout.fCombineShoulderExponentCoefficient = -fCombineContrast / (fCombineMaxBrightness - fCombineShoulderStart);

	int64_t iActivePassCount = std::ssize(gpTextureManager->mRenderTargetTextures.mSpreadTextures);
	float fPassCount = static_cast<float>(iActivePassCount);
	static constexpr float kfReferencePassCount = static_cast<float>(kiSpreadReferencePassCount);
	rGlobalLayout.fCombinePassTotalScale = gSpreadBrightness.mfCurrent / kfReferencePassCount;

	// Blur widths add up as squares, so the per-pass distance scales by the square root of the pass ratio. The directional lobes
	// also push light outward by distance times share, which adds up linearly, so the share scales by the same square root.
	float fPassRatio = kfReferencePassCount / fPassCount;
	float fPassStepScale = std::sqrt(fPassRatio);
	float fSpreadDirectionalityStart = ScaleDirectionalShare(gSpreadDirectionality.mfCurrent, fPassStepScale);
	float fSpreadDirectionalityEnd = ScaleDirectionalShare(gSpreadDirectionalityEnd.mfCurrent, fPassStepScale);
	float fSpreadDirectionCountStart = gSpreadDirectionCount.mfCurrent;
	float fSpreadDirectionCountEnd = gSpreadDirectionCountEnd.mfCurrent;
	float fSpreadRingCountStart = gSpreadRingCount.mfCurrent;
	float fSpreadRingCountEnd = gSpreadRingCountEnd.mfCurrent;
	float fSpreadDistanceFalloffStart = gSpreadDistanceFalloff.mfCurrent;
	float fSpreadDistanceFalloffEnd = gSpreadDistanceFalloffEnd.mfCurrent;

	// Split each reference pass's curve weight between the two active passes nearest its place in the chain, so the sum of the
	// weights stays the same.
	float pfCurveWeights[shaders::kiMaxSpreadPasses] {};
	static constexpr float kfReferenceLastPass = static_cast<float>(kiSpreadReferencePassCount - 1);
	float fLastPass = static_cast<float>(iActivePassCount - 1);
	for (int64_t i = 0; i < kiSpreadReferencePassCount; ++i)
	{
		float fReferencePass = static_cast<float>(i);
		float fCurveWeight = gCombineCurve.Evaluate(fReferencePass / kfReferenceLastPass);
		float fActivePass = fReferencePass * fLastPass / kfReferenceLastPass;
		int64_t iActivePass = static_cast<int64_t>(fActivePass);
		float fNextPassShare = fActivePass - static_cast<float>(iActivePass);
		pfCurveWeights[iActivePass] += fCurveWeight * (1.0f - fNextPassShare);
		pfCurveWeights[std::min(iActivePass + 1, iActivePassCount - 1)] += fCurveWeight * fNextPassShare;
	}

	float fPassFractionDenominator = static_cast<float>(std::max(iActivePassCount - 1, 1i64));
	for (int64_t i = 0; i < iActivePassCount; ++i)
	{
		float fPassFraction = static_cast<float>(i) / fPassFractionDenominator;
		rGlobalLayout.pfCombineCurvePoints[i] = pfCurveWeights[i];

		float fDirectionality = std::lerp(fSpreadDirectionalityStart, fSpreadDirectionalityEnd, fPassFraction);
		float fDistanceFalloff = std::lerp(fSpreadDistanceFalloffStart, fSpreadDistanceFalloffEnd, fPassFraction);
		uint32_t uiRingCount = static_cast<uint32_t>(std::lerp(fSpreadRingCountStart, fSpreadRingCountEnd, fPassFraction));
		uint32_t uiDirectionCountBase = static_cast<uint32_t>(std::lerp(fSpreadDirectionCountStart, fSpreadDirectionCountEnd, fPassFraction));
		float fRingCount = static_cast<float>(uiRingCount);

		float fWeightSum = 0.0f;
		for (uint32_t j = 0; j < uiRingCount; ++j)
		{
			uint32_t uiDirectionCount = uiDirectionCountBase + j;
			float fDirectionCount = static_cast<float>(uiDirectionCount);
			float fRingFalloff = 1.0f - fDistanceFalloff * (static_cast<float>(j + 1) / fRingCount);

			// Expected per-ring sum of per-lobe directional weights: kRingConstants.zw normalizes each cardinal lobe to N / pi for kuiMinRingDirectionCount through kuiMaxRingDirectionCount.
			float fDirectionSum = fDirectionCount / XM_PI;
			fWeightSum += std::lerp(fDirectionCount, fDirectionSum, fDirectionality) * fRingFalloff;
		}

		shaders::SpreadPassNormalizationLayout& rPassNormalization = rGlobalLayout.pSpreadPassNormalizations[i];
		float fWeightSumInverse = 1.0f / fWeightSum;
		rPassNormalization.f2WeightSumInverse.x = fWeightSumInverse;
		rPassNormalization.f2WeightSumInverse.y = fWeightSumInverse;
		rPassNormalization.uiRingCount = uiRingCount;
		rPassNormalization.uiDirectionCountBase = uiDirectionCountBase;
	}
	rGlobalLayout.fLightingAddTerrain = gLightingAddTerrain.mfCurrent;

	rGlobalLayout.fSpreadDirectionalityStart = fSpreadDirectionalityStart;
	rGlobalLayout.fSpreadDistanceStart = fPassStepScale * gSpreadDistance.mfCurrent;
	rGlobalLayout.fSpreadDistanceFalloffStart = fSpreadDistanceFalloffStart;
	rGlobalLayout.fSpreadPassCount = fPassCount;

	// Spread End (interpolation targets for last spread pass)
	rGlobalLayout.fSpreadDirectionalityEnd = fSpreadDirectionalityEnd;
	rGlobalLayout.fSpreadDistanceEnd = fPassStepScale * gSpreadDistanceEnd.mfCurrent;
	rGlobalLayout.fSpreadDistanceFalloffEnd = fSpreadDistanceFalloffEnd;

	// Every pass applies the height fade again, so the fade compounds to the reference chain's total.
	rGlobalLayout.fSpreadHeightMultiplier = 1.0f - std::pow(1.0f - gSpreadHeightMultiplier.mfCurrent, fPassRatio);
	rGlobalLayout.fSpreadHeightEndHeightInverse = 1.0f / std::max(gSpreadHeightEndHeight.mfCurrent, 0.001f);
	rGlobalLayout.fSpreadHeightPower = gSpreadHeightPower.mfCurrent;

	PopulateLightingParameters(rGlobalLayout, bLightingEnabled);
}

void RenderLightingMain(int64_t iCommandBuffer)
{
	shaders::MainLayout& rMainLayout = *reinterpret_cast<shaders::MainLayout*>(&gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);

	// Normal weights use a fixed fade band from the default framing to engine::CameraBase::kfWaveFadeEndFraming, with no
	// author controls on the band. LerpAtHeight resolves the weights before upload.
	float fCameraFraming = engine::gpCamera->RenderFraming();
	float fWaterNormalWeightOne = 0.0f;
	float fWaterNormalWeightTwo = 0.0f;
	float fWaterNormalWeightThree = 0.0f;
	if (!gWaterDisableNormalTextures.Get<bool>())
	{
		fWaterNormalWeightOne = engine::LerpAtHeight(fCameraFraming, game::kfCameraFramingDefault, engine::CameraBase::kfWaveFadeEndFraming, gLightingSampledNormalsWeightOneMinimum.mfCurrent, gLightingSampledNormalsWeightOneMaximum.mfCurrent);
		fWaterNormalWeightTwo = engine::LerpAtHeight(fCameraFraming, game::kfCameraFramingDefault, engine::CameraBase::kfWaveFadeEndFraming, gLightingSampledNormalsWeightTwoMinimum.mfCurrent, gLightingSampledNormalsWeightTwoMaximum.mfCurrent);
		fWaterNormalWeightThree = engine::LerpAtHeight(fCameraFraming, game::kfCameraFramingDefault, engine::CameraBase::kfWaveFadeEndFraming, gLightingSampledNormalsWeightThreeMinimum.mfCurrent, gLightingSampledNormalsWeightThreeMaximum.mfCurrent);
	}
	float fMediumAmplitudeFade = WaterMediumAmplitudeFade(fCameraFraming);
	bool bMediumWavesActive = fMediumAmplitudeFade > 0.0f;
	bool bNoNormalTextures = fWaterNormalWeightOne <= 0.0f && fWaterNormalWeightTwo <= 0.0f && fWaterNormalWeightThree <= 0.0f;
	float fWaterMediumNormalBlend = bMediumWavesActive ? (bNoNormalTextures ? 1.0f : gWaterMediumNormalBlend.mfCurrent * fMediumAmplitudeFade) : 0.0f;
	bool bNoWaterNormals = bNoNormalTextures && !bMediumWavesActive;
	rMainLayout.fWaterMediumNormalBlend = fWaterMediumNormalBlend;
	rMainLayout.fWaterNormalWeightOne = fWaterNormalWeightOne;
	rMainLayout.fWaterNormalWeightTwo = fWaterNormalWeightTwo;
	rMainLayout.fWaterNormalWeightThree = fWaterNormalWeightThree;
	// Water.frag height darkening keeps the bottom and uploads only the range reciprocal; the two tunables are independent and their ranges overlap, so
	// floor the range magnitude at kfEpsilon to keep the reciprocal finite, keeping the sign so a top below the bottom still reads as an inverted range.
	float fWaterHeightDarkenTop = gWaterHeightDarkenTop.mfCurrent;
	float fWaterHeightDarkenBottom = gWaterHeightDarkenBottom.mfCurrent;
	rMainLayout.fWaterHeightDarkenBottom = fWaterHeightDarkenBottom;
	float fWaterHeightDarkenRange = fWaterHeightDarkenTop - fWaterHeightDarkenBottom;
	float fRangeMagnitude = std::max(std::abs(fWaterHeightDarkenRange), shaders::kfEpsilon);
	fWaterHeightDarkenRange = fWaterHeightDarkenRange < 0.0f ? -fRangeMagnitude : fRangeMagnitude;
	rMainLayout.fWaterHeightDarkenRangeInverse = 1.0f / fWaterHeightDarkenRange;
	rMainLayout.fWaterHeightDarkenTarget = gWaterHeightDarkenTarget.mfCurrent;
	rMainLayout.fWaterHeightDarkenLighting = gWaterHeightDarkenLighting.mfCurrent;

	// GlobalUniforms.cpp (PopulateSunMoonDirection) folds the water skybox sun bias into globalLayout.f4WaterBiasedSunNormal.
	rMainLayout.fLightingWaterSkyboxNormalBlendWave = bNoWaterNormals ? 1.0f : gLightingWaterSkyboxNormalBlendWave.mfCurrent;
	rMainLayout.fLightingWaterSkyboxIntensity = gLightingWaterSkyboxIntensity.mfCurrent;
	rMainLayout.fLightingWaterSkyboxAdd = gLightingWaterSkyboxAdd.mfCurrent;
	float fSunAngle = static_cast<game::Camera&>(*engine::gpCamera).SunAngle();
	float fNoonPercent = NoonPercent(fSunAngle);
	float fMoonAmount = MoonAmount(fSunAngle);
	float fSkyboxPowerOne = gLightingWaterSkyboxOnePower.mfCurrent;
	float fSkyboxPowerTwo = gLightingWaterSkyboxTwoPower.mfCurrent;
	float fSkyboxPowerThree = gLightingWaterSkyboxThreePower.mfCurrent;
	rMainLayout.fLightingWaterSkyboxOnePower = fSkyboxPowerOne;
	float fSampleRadius = gWaterSkyboxOneSampleRadius.mfCurrent;
	int32_t iSampleCount = fSampleRadius > 0.0f ? gWaterSkyboxOneSampleCount.Get<int32_t>() : 1;
	rMainLayout.iLightingWaterSkyboxOneSampleCount = iSampleCount;
	int64_t iRingCount = iSampleCount - 1i64;
	for (int64_t i = 0; i < iRingCount; ++i)
	{
		float fAngle = (XM_2PI / static_cast<float>(iRingCount)) * static_cast<float>(i);
		rMainLayout.pf2LightingWaterSkyboxOneSampleOffsets[i].x = fSampleRadius * std::sin(fAngle);
		rMainLayout.pf2LightingWaterSkyboxOneSampleOffsets[i].y = -fSampleRadius * std::cos(fAngle);
	}
	rMainLayout.fLightingWaterSkyboxOneSampleCountInverse = 1.0f / static_cast<float>(iSampleCount);
	rMainLayout.fLightingWaterSkyboxOneSampleBlend = gWaterSkyboxOneSampleBlend.mfCurrent;
	rMainLayout.fLightingWaterSkyboxTwo = std::lerp(std::lerp(gLightingWaterSkyboxTwoSunrise.mfCurrent, gLightingWaterSkyboxTwo.mfCurrent, fNoonPercent), gLightingWaterSkyboxTwoNight.mfCurrent, fMoonAmount);
	rMainLayout.fLightingWaterSkyboxTwoPower = fSkyboxPowerTwo;
	rMainLayout.fLightingWaterSkyboxThree = std::lerp(std::lerp(gLightingWaterSkyboxThreeSunrise.mfCurrent, gLightingWaterSkyboxThree.mfCurrent, fNoonPercent), gLightingWaterSkyboxThreeNight.mfCurrent, fMoonAmount);
	rMainLayout.fLightingWaterSkyboxThreePower = fSkyboxPowerThree;
	rMainLayout.fLightingWaterSkyboxOneBeachReduction = gLightingWaterSkyboxOneBeachReduction.mfCurrent;
	rMainLayout.fLightingWaterSkyboxTwoBeachReduction = gLightingWaterSkyboxTwoBeachReduction.mfCurrent;
	rMainLayout.fLightingWaterSkyboxThreeBeachReduction = gLightingWaterSkyboxThreeBeachReduction.mfCurrent;
	rMainLayout.fLightingWaterSkyboxLevelOfDetail = gLightingWaterSkyboxLevelOfDetail.mfCurrent;

	bool bCombineDirectionalEnabled = gCombineDirectionalEnabled.Get<bool>();

	rMainLayout.fLightingWaterReflectedDistortion = gLightingWaterReflectedDistortion.mfCurrent;
	rMainLayout.fLightingWaterReflectedFalloffStart = gLightingWaterReflectedFalloffStart.mfCurrent;
	rMainLayout.fLightingWaterReflectedFalloffPower = gLightingWaterReflectedFalloffPower.mfCurrent;
	rMainLayout.fLightingWaterReflectedFresnel = gLightingWaterReflectedFresnel.mfCurrent;

	rMainLayout.fLightingWaterNormalSoften = gLightingWaterNormalSoften.mfCurrent;
	rMainLayout.fLightingWaterNormalBlendWave = bNoWaterNormals ? 1.0f : gLightingWaterNormalBlendWave.mfCurrent;
	rMainLayout.fLightingWaterAdd = gLightingWaterAdd.mfCurrent;
	rMainLayout.fLightingWaterOne = gLightingWaterOne.mfCurrent;
	rMainLayout.fLightingWaterOnePower = gLightingWaterOnePower.mfCurrent;
	rMainLayout.fLightingWaterTwo = gLightingWaterTwo.mfCurrent;
	rMainLayout.fLightingWaterTwoPower = gLightingWaterTwoPower.mfCurrent;
	rMainLayout.fLightingWaterThree = gLightingWaterThree.mfCurrent;
	rMainLayout.fLightingWaterThreePower = gLightingWaterThreePower.mfCurrent;
	rMainLayout.fLightingWaterPowerMode = gLightingWaterPowerMode.mfCurrent;

	rMainLayout.fLightingDirectionalIntensity = bCombineDirectionalEnabled ? gLightingDirectionalIntensity.mfCurrent : 0.0f;
	rMainLayout.fLightingDirectionalPower = gLightingDirectionalPower.mfCurrent;
	rMainLayout.fLightingDirectionalPowerMode = gLightingDirectionalPowerMode.mfCurrent;
	rMainLayout.fLightingWaterEastWestNorthSouthPower = gLightingWaterEastWestNorthSouthPower.mfCurrent;
	rMainLayout.fLightingWaterEastWestNorthSouthPowerMode = gLightingWaterEastWestNorthSouthPowerMode.mfCurrent;
	rMainLayout.fLightingTerrainBelowBaseMultiplier = gLightingTerrainBelowBaseMultiplier.mfCurrent;
	rMainLayout.fLightingTerrainBelowBasePower = gLightingTerrainBelowBasePower.mfCurrent;

	rMainLayout.fPbrExposure = gPbrExposure.mfCurrent;
	rMainLayout.fPbrGammaInverse = 1.0f / gPbrGamma.mfCurrent;
	rMainLayout.fColorGradingSaturation = gColorGradingSaturation.mfCurrent;
	rMainLayout.fColorGradingContrast = gColorGradingContrast.mfCurrent;
	rMainLayout.fColorGradingTemperature = gColorGradingTemperature.mfCurrent;

	rMainLayout.fBloomStrength = (gpCommandBufferManager->mFlags & CommandBufferManagerFlags::kBloomRecorded) ? gBloomStrength.mfCurrent : 0.0f;
	float fBloomThreshold = gBloomThreshold.mfCurrent;
	float fBloomKnee = fBloomThreshold * gBloomSoftKnee.mfCurrent;
	rMainLayout.fBloomThreshold = fBloomThreshold;
	rMainLayout.fBloomThresholdMinusKnee = fBloomThreshold - fBloomKnee;
	rMainLayout.fBloomKneeDouble = 2.0f * fBloomKnee;
	rMainLayout.fBloomKneeScaleInverse = 1.0f / (4.0f * fBloomKnee + shaders::kfEpsilon);
	rMainLayout.fBloomMaxLuminance = gBloomMaxLuminance.mfCurrent;

	const std::vector<Texture>& rBloomTextures = gpTextureManager->mRenderTargetTextures.mBloomTextures;
	int64_t iBloomMipCount = std::ssize(rBloomTextures);
	ASSERT(iBloomMipCount >= 1 && iBloomMipCount <= shaders::kiMaxBloomMipCount);

	// Stage bloom arrays on the stack before copying once into write-combined rMainLayout.
	float pfBloomMipWeights[shaders::kiMaxBloomMipCount] {};
	float fBloomRatio = 0.15f + 1.15f * gBloomScatter.mfCurrent;
	float fBloomWeight = 1.0f;
	float fBloomWeightSum = 0.0f;
	for (int64_t i = 0; i < iBloomMipCount; ++i)
	{
		pfBloomMipWeights[i] = fBloomWeight;
		fBloomWeightSum += fBloomWeight;
		fBloomWeight *= fBloomRatio;
	}
	float fBloomWeightSumInverse = 1.0f / fBloomWeightSum;
	for (int64_t i = 0; i < iBloomMipCount; ++i)
	{
		pfBloomMipWeights[i] *= fBloomWeightSumInverse;
	}

	shaders::vec2 pf2BloomSizeInverse[shaders::kiMaxBloomMipCount + 1] {};
	VkExtent3D vkHdrExtent = gpSwapchainManager->mHdrTexture.mInfo.vkExtent3D;
	pf2BloomSizeInverse[0].x = 1.0f / static_cast<float>(vkHdrExtent.width);
	pf2BloomSizeInverse[0].y = 1.0f / static_cast<float>(vkHdrExtent.height);
	for (int64_t i = 0; i < iBloomMipCount; ++i)
	{
		VkExtent3D vkMipExtent = rBloomTextures.at(i).mInfo.vkExtent3D;
		pf2BloomSizeInverse[i + 1].x = 1.0f / static_cast<float>(vkMipExtent.width);
		pf2BloomSizeInverse[i + 1].y = 1.0f / static_cast<float>(vkMipExtent.height);
	}

	shaders::vec2 pf2BloomUpsampleCoarseStep[shaders::kiMaxBloomMipCount] {};
	float fBloomFilterRadius = gBloomFilterRadius.mfCurrent;
	for (int64_t i = 0; i < iBloomMipCount - 1; ++i)
	{
		pf2BloomUpsampleCoarseStep[i].x = fBloomFilterRadius * pf2BloomSizeInverse[i + 2].x;
		pf2BloomUpsampleCoarseStep[i].y = fBloomFilterRadius * pf2BloomSizeInverse[i + 2].y;
	}

	std::copy(std::begin(pfBloomMipWeights), std::end(pfBloomMipWeights), std::begin(rMainLayout.pfBloomMipWeights));
	std::copy(std::begin(pf2BloomSizeInverse), std::end(pf2BloomSizeInverse), std::begin(rMainLayout.pf2BloomSizeInverse));
	std::copy(std::begin(pf2BloomUpsampleCoarseStep), std::end(pf2BloomUpsampleCoarseStep), std::begin(rMainLayout.pf2BloomUpsampleCoarseStep));

	rMainLayout.fPbrMipmapCount = static_cast<float>(gpTextureManager->mTextureMap.at(TextureManager::kPrefilteredCubemapCrcs[gPbrIblPrefilteredTexture.GetIndex()]).mInfo.iMipLevels);
	rMainLayout.fPbrSmoke = gPbrSmoke.mfCurrent;

	rMainLayout.fPbrBrdfDiffuse = gPbrBrdfDiffuse.mfCurrent;
	rMainLayout.fPbrBrdfDiffusePower = gPbrBrdfDiffusePower.mfCurrent;
	rMainLayout.fPbrBrdfSpecular = gPbrBrdfSpecular.mfCurrent;
	rMainLayout.fPbrBrdfSpecularPower = gPbrBrdfSpecularPower.mfCurrent;
	rMainLayout.fPbrIblDiffusePower = gPbrIblDiffusePower.mfCurrent;
	rMainLayout.fPbrIblSpecularPower = gPbrIblSpecularPower.mfCurrent;
	rMainLayout.fPbrLightingPower = gPbrLightingPower.mfCurrent;
	rMainLayout.fPbrLightingSpecular = bCombineDirectionalEnabled ? gPbrLightingSpecular.mfCurrent : 0.0f;
	rMainLayout.fPbrLightingSpecularPower = gPbrLightingSpecularPower.mfCurrent;
	rMainLayout.fPbrEmissive = gPbrEmissive.mfCurrent;
	rMainLayout.fPbrIblShadowBlend = gPbrIblShadowBlend.mfCurrent;
	rMainLayout.fPbrShadowFloor = gPbrShadowFloor.mfCurrent;
	rMainLayout.fPbrCubemapLodPower = gPbrCubemapLodPower.mfCurrent;
	rMainLayout.fPbrCubemapLodOffset = gPbrCubemapLodOffset.mfCurrent;

	rMainLayout.fSmokeShadowIntensity = gSmokeShadowIntensity.mfCurrent;
}

void RenderLightingSpreadIndirect(int64_t iCommandBuffer)
{
	int64_t iInstanceCount = (gbLightingRefreshFrame && gpPipelineManager->mDynamicPipelines.HasLightingDeposits()) ? 1 : 0;

	// Update all active spread pipelines because CreateHostVisibleIndirectBuffer zeroes slots during pipeline recreation,
	// so recorded passes need their instance counts restored.
	// Write only iCommandBuffer's framebuffer slot; the other slots may still be in use by the GPU.
	for (Pipeline& rPipeline : gpPipelineManager->mSpreadPipelines)
	{
		rPipeline.WriteIndirectBuffer(iCommandBuffer, iInstanceCount);
	}

	// The combine-sized chain covers the whole texture; the refresh predicate suppresses the chain by zeroing its
	// Z group count without re-recording the Main CB.
	VkExtent3D vkCombineExtent = gpTextureManager->mRenderTargetTextures.mpCombineTextures[0].mInfo.vkExtent3D;
	int64_t iCombineGroupsX = TileCount(vkCombineExtent.width);
	int64_t iCombineGroupsY = TileCount(vkCombineExtent.height);
	int64_t iCombineGroupsZ = gbLightingRefreshFrame ? 1 : 0;
	gpPipelineManager->mCombinePipeline.WriteIndirectComputeBuffer(iCommandBuffer, iCombineGroupsX, iCombineGroupsY, iCombineGroupsZ);
	gpPipelineManager->mLightingTemporalPipeline.WriteIndirectComputeBuffer(iCommandBuffer, iCombineGroupsX, iCombineGroupsY, iCombineGroupsZ);
	gpPipelineManager->mLightingHistoryCopyPipeline.WriteIndirectComputeBuffer(iCommandBuffer, iCombineGroupsX, iCombineGroupsY, iCombineGroupsZ);
}

} // namespace engine

#endif // defined(BT_CLIENT)
