#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HeightLerpWrapperQuartet.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"

namespace engine
{

static void PopulateWaterSunsetFade(shaders::GlobalLayout& rGlobalLayout, float fSunAngle)
{
	float fSunsetFade = 1.0f;
	if (fSunAngle >= XM_PIDIV16 && fSunAngle < XM_PIDIV2)
	{
		fSunsetFade = 1.0f - (fSunAngle - XM_PIDIV16) / (XM_PIDIV2 - XM_PIDIV16);
	}
	else if (fSunAngle >= XM_PIDIV2 && fSunAngle < XM_PI - XM_PIDIV16)
	{
		fSunsetFade = (fSunAngle - XM_PIDIV2) / (XM_PI - XM_PIDIV16 - XM_PIDIV2);
	}
	rGlobalLayout.fWaterDepthLookupTableSunsetFade = gWaterDepthLookupTableSunsetFadeIntensity.mfCurrent * std::pow(fSunsetFade, gWaterDepthLookupTableSunsetFadePower.mfCurrent);
}

bool WaterFoamActive()
{
	return gWaterFoamSystemEnabled.Get<bool>() && gWaterLevel.Get<int64_t>() > static_cast<int64_t>(GraphicsQualityLevel::kLow);
}

bool WaterFftActive()
{
	return gWaterLevel.Get<int64_t>() == static_cast<int64_t>(GraphicsQualityLevel::kHigh) && !gWaterDisableMediumWaves.Get<bool>();
}

float WaterMediumAmplitudeFade(float fCameraFraming)
{
	if (!WaterFftActive())
	{
		return 0.0f;
	}

	if (gWaterMediumWindSpeed.mfCurrent <= 0.0f)
	{
		return 0.0f;
	}
	float fMediumFadeStart = gWaterMediumAmplitudeFadeStart.mfCurrent;
	float fMediumFadeEnd = gWaterMediumAmplitudeFadeEnd.mfCurrent;
	return std::clamp((fMediumFadeEnd - fCameraFraming) / std::max(fMediumFadeEnd - fMediumFadeStart, 1.0e-3f), 0.0f, 1.0f);
}

static double sfWaterFftTime = 0.0;

void AdvanceWaterFftTime(std::chrono::duration<float> elapsedTime)
{
	static std::chrono::duration<float> sPreviousElapsedTime(0.0f);
	std::chrono::duration<float> deltaTime = std::max(std::chrono::duration<float>(0.0f), elapsedTime - sPreviousElapsedTime);
	sPreviousElapsedTime = elapsedTime;
	if (gbGraphicsPinned)
	{
		sfWaterFftTime = 0.0;
	}
	else
	{
		sfWaterFftTime += static_cast<double>(deltaTime.count()) * static_cast<double>(gWaterMediumTimeScale.mfCurrent);
	}
}

// Reduced-time accumulators require exactly one call per frame.
static void PopulateWaterReducedUv(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<float> elapsedTime)
{
	XMFLOAT4A f4CameraPosition {};
	XMStoreFloat4A(&f4CameraPosition, engine::gpCamera->mVecPosition);
	rGlobalLayout.fWaterOriginX = f4CameraPosition.x;
	rGlobalLayout.fWaterOriginY = f4CameraPosition.y;
	gPresentationContinuity.cameraBasisCoordinate = engine::gpCamera->mBasisCoordinate;
	gPresentationContinuity.f2WaterOrigin = {f4CameraPosition.x, f4CameraPosition.y};

	double fSizeBaseOne = static_cast<double>(gLightingSampledNormalsOneSize.mfCurrent);
	double fSizeBaseTwo = static_cast<double>(gLightingSampledNormalsTwoSize.mfCurrent);
	double fSizeBaseThree = static_cast<double>(gLightingSampledNormalsThreeSize.mfCurrent);
	// Camera-height-driven speed lerp — single-sourced fade endpoint shared with LightingUniforms.cpp.
	float fCameraHeightZoomFactor = engine::LerpAtHeight(engine::gpCamera->RenderFraming(), engine::CameraBase::kfCameraFramingDefault, engine::CameraBase::kfWaveFadeEndFraming, 0.0f, 1.0f);
	double fSpeedOne = static_cast<double>(std::lerp(gLightingSampledNormalsSpeedOneMinimum.mfCurrent, gLightingSampledNormalsSpeedOneMaximum.mfCurrent, fCameraHeightZoomFactor));
	double fSpeedTwo = static_cast<double>(std::lerp(gLightingSampledNormalsSpeedTwoMinimum.mfCurrent, gLightingSampledNormalsSpeedTwoMaximum.mfCurrent, fCameraHeightZoomFactor));
	double fSpeedThree = static_cast<double>(std::lerp(gLightingSampledNormalsSpeedThreeMinimum.mfCurrent, gLightingSampledNormalsSpeedThreeMaximum.mfCurrent, fCameraHeightZoomFactor));
	float fRotationOne = gWaterNormalRotationOne.mfCurrent;
	float fRotationTwo = gWaterNormalRotationTwo.mfCurrent;
	float fRotationThree = gWaterNormalRotationThree.mfCurrent;
	// A zero scroll-direction angle moves along world (1,1), independently of pattern rotation.
	float fSpeedDirectionOne = gWaterNormalSpeedDirectionOne.mfCurrent;
	float fSpeedDirectionTwo = gWaterNormalSpeedDirectionTwo.mfCurrent;
	float fSpeedDirectionThree = gWaterNormalSpeedDirectionThree.mfCurrent;
	// Integrate size * speed * dt in double precision to keep phase continuous as size or speed changes.
	// CPU R(phi-theta) and shader R(theta) give world scroll R(phi)(1,1), with magnitude sqrt(2).
	// Wrap each time component modulo 10.0 so the shader's speed multipliers give integral shifts absorbed by fract().
	static double sfReducedTimeOneX = 0.0;
	static double sfReducedTimeOneY = 0.0;
	static double sfReducedTimeTwoX = 0.0;
	static double sfReducedTimeTwoY = 0.0;
	static double sfReducedTimeThreeX = 0.0;
	static double sfReducedTimeThreeY = 0.0;
	static std::chrono::duration<float> sPreviousElapsedTime(0.0f);
	std::chrono::duration<float> deltaTime = std::max(std::chrono::duration<float>(0.0f), elapsedTime - sPreviousElapsedTime);
	sPreviousElapsedTime = elapsedTime;
	double fPreciseDeltaTime = static_cast<double>(deltaTime.count());
	double fDeltaOne = fSizeBaseOne * fSpeedOne * fPreciseDeltaTime;
	double fCosineOne = static_cast<double>(std::cos(fRotationOne));
	double fSineOne = static_cast<double>(std::sin(fRotationOne));
	double fScrollGammaOne = static_cast<double>(fSpeedDirectionOne) - static_cast<double>(fRotationOne);
	double fScrollCosineOne = std::cos(fScrollGammaOne);
	double fScrollSineOne = std::sin(fScrollGammaOne);
	sfReducedTimeOneX = std::fmod(sfReducedTimeOneX + fDeltaOne * (fScrollCosineOne - fScrollSineOne), 10.0);
	sfReducedTimeOneY = std::fmod(sfReducedTimeOneY + fDeltaOne * (fScrollCosineOne + fScrollSineOne), 10.0);
	double fDeltaTwo = fSizeBaseTwo * fSpeedTwo * fPreciseDeltaTime;
	double fCosineTwo = static_cast<double>(std::cos(fRotationTwo));
	double fSineTwo = static_cast<double>(std::sin(fRotationTwo));
	double fScrollGammaTwo = static_cast<double>(fSpeedDirectionTwo) - static_cast<double>(fRotationTwo);
	double fScrollCosineTwo = std::cos(fScrollGammaTwo);
	double fScrollSineTwo = std::sin(fScrollGammaTwo);
	sfReducedTimeTwoX = std::fmod(sfReducedTimeTwoX + fDeltaTwo * (fScrollCosineTwo - fScrollSineTwo), 10.0);
	sfReducedTimeTwoY = std::fmod(sfReducedTimeTwoY + fDeltaTwo * (fScrollCosineTwo + fScrollSineTwo), 10.0);
	double fDeltaThree = fSizeBaseThree * fSpeedThree * fPreciseDeltaTime;
	double fCosineThree = static_cast<double>(std::cos(fRotationThree));
	double fSineThree = static_cast<double>(std::sin(fRotationThree));
	double fScrollGammaThree = static_cast<double>(fSpeedDirectionThree) - static_cast<double>(fRotationThree);
	double fScrollCosineThree = std::cos(fScrollGammaThree);
	double fScrollSineThree = std::sin(fScrollGammaThree);
	sfReducedTimeThreeX = std::fmod(sfReducedTimeThreeX + fDeltaThree * (fScrollCosineThree - fScrollSineThree), 10.0);
	sfReducedTimeThreeY = std::fmod(sfReducedTimeThreeY + fDeltaThree * (fScrollCosineThree + fScrollSineThree), 10.0);
	if (gbGraphicsPinned)
	{
		sfReducedTimeOneX = 0.0;
		sfReducedTimeOneY = 0.0;
		sfReducedTimeTwoX = 0.0;
		sfReducedTimeTwoY = 0.0;
		sfReducedTimeThreeX = 0.0;
		sfReducedTimeThreeY = 0.0;
	}
	AdvanceWaterFftTime(elapsedTime);
	rGlobalLayout.f4WaterNormalRotationOne = {static_cast<float>(fCosineOne), -static_cast<float>(fSineOne), static_cast<float>(fSineOne), static_cast<float>(fCosineOne)};
	rGlobalLayout.f4WaterNormalRotationTwo = {static_cast<float>(fCosineTwo), -static_cast<float>(fSineTwo), static_cast<float>(fSineTwo), static_cast<float>(fCosineTwo)};
	rGlobalLayout.f4WaterNormalRotationThree = {static_cast<float>(fCosineThree), -static_cast<float>(fSineThree), static_cast<float>(fSineThree), static_cast<float>(fCosineThree)};
	// Phase must follow the camera across a cell change, so the reductions below run on the absolute camera position,
	// reconstructed as a double from the camera cell and the camera's local position. This is client-only CPU work:
	// fWaterOriginX/Y above stays in the rebased frame the shaders add it back to.
	auto [fCellX, fCellY] = CellCenterOffsetDouble(kOriginCoordinate, engine::gpCamera->mBasisCoordinate);
	double fCameraX = fCellX + static_cast<double>(f4CameraPosition.x);
	double fCameraY = fCellY + static_cast<double>(f4CameraPosition.y);

	// Rotate cameraXY by R(-theta) before fmod on the CPU: rotation is already encoded when shader fract() absorbs the integral sizeMult*10
	// wrap. Rotating an already-reduced origin gives nonintegral wrap shifts except at multiples of pi/2, causing normal-pattern jumps at each
	// wrap.
	auto RotatedCamera = [&](double fCosine, double fSine, double& rfOutputX, double& rfOutputY)
	{
		rfOutputX = fCosine * fCameraX + fSine * fCameraY;
		rfOutputY = -fSine * fCameraX + fCosine * fCameraY;
	};
	double fRotatedCameraXOne = 0.0;
	double fRotatedCameraYOne = 0.0;
	double fRotatedCameraXTwo = 0.0;
	double fRotatedCameraYTwo = 0.0;
	double fRotatedCameraXThree = 0.0;
	double fRotatedCameraYThree = 0.0;
	RotatedCamera(fCosineOne, fSineOne, fRotatedCameraXOne, fRotatedCameraYOne);
	RotatedCamera(fCosineTwo, fSineTwo, fRotatedCameraXTwo, fRotatedCameraYTwo);
	RotatedCamera(fCosineThree, fSineThree, fRotatedCameraXThree, fRotatedCameraYThree);

	// Reduce normal-map origins modulo 10.0: the shader's noninteger octave multipliers turn these wraps
	// into integer UV shifts absorbed by fract(); modulo 1.0 produces visible UV jumps.
	rGlobalLayout.fWaterReducedNormalOriginX = static_cast<float>(std::fmod(fSizeBaseOne * fRotatedCameraXOne, 10.0));
	rGlobalLayout.fWaterReducedNormalOriginY = static_cast<float>(std::fmod(fSizeBaseOne * fRotatedCameraYOne, 10.0));
	rGlobalLayout.fWaterReducedNormalTimeX = static_cast<float>(sfReducedTimeOneX);
	rGlobalLayout.fWaterReducedNormalTimeY = static_cast<float>(sfReducedTimeOneY);
	rGlobalLayout.fWaterReducedNormalOriginTwoX = static_cast<float>(std::fmod(fSizeBaseTwo * fRotatedCameraXTwo, 10.0));
	rGlobalLayout.fWaterReducedNormalOriginTwoY = static_cast<float>(std::fmod(fSizeBaseTwo * fRotatedCameraYTwo, 10.0));
	rGlobalLayout.fWaterReducedNormalTimeTwoX = static_cast<float>(sfReducedTimeTwoX);
	rGlobalLayout.fWaterReducedNormalTimeTwoY = static_cast<float>(sfReducedTimeTwoY);
	rGlobalLayout.fWaterReducedNormalOriginThreeX = static_cast<float>(std::fmod(fSizeBaseThree * fRotatedCameraXThree, 10.0));
	rGlobalLayout.fWaterReducedNormalOriginThreeY = static_cast<float>(std::fmod(fSizeBaseThree * fRotatedCameraYThree, 10.0));
	rGlobalLayout.fWaterReducedNormalTimeThreeX = static_cast<float>(sfReducedTimeThreeX);
	rGlobalLayout.fWaterReducedNormalTimeThreeY = static_cast<float>(sfReducedTimeThreeY);

	// Modulo 10.0 requires noise and normal-map octave multipliers in tenths for seamless fract() wraps.
	double fNoiseFrequency = static_cast<double>(gWaterColorNoiseFrequency.mfCurrent);
	XMFLOAT2 f2ReducedNoiseOrigin {static_cast<float>(std::fmod(fNoiseFrequency * fCameraX, 10.0)), static_cast<float>(std::fmod(fNoiseFrequency * fCameraY, 10.0))};
	rGlobalLayout.fWaterReducedNoiseOriginX = f2ReducedNoiseOrigin.x;
	rGlobalLayout.fWaterReducedNoiseOriginY = f2ReducedNoiseOrigin.y;
	gPresentationContinuity.f2ReducedNoiseOrigin = f2ReducedNoiseOrigin;
	gPresentationContinuity.fNoiseFrequency = static_cast<float>(fNoiseFrequency);

	// One patch lattice per blended texture read, at that read's own frequency; each read's seed is its position in this
	// order. Only each normal band's octave One read is blended.
	bool bBreakRepetition = gBreakRepetition.Get<bool>();
	rGlobalLayout.fWaterNormalPatchBlendOne = bBreakRepetition && gWaterNormalPatchBlendOneEnabled.Get<bool>() ? gWaterNormalPatchBlendOne.mfCurrent : 0.0f;
	rGlobalLayout.fWaterNormalPatchBlendTwo = bBreakRepetition && gWaterNormalPatchBlendTwoEnabled.Get<bool>() ? gWaterNormalPatchBlendTwo.mfCurrent : 0.0f;
	rGlobalLayout.fWaterNormalPatchBlendThree = bBreakRepetition && gWaterNormalPatchBlendThreeEnabled.Get<bool>() ? gWaterNormalPatchBlendThree.mfCurrent : 0.0f;
	rGlobalLayout.fWaterColorNoisePatchBlend = bBreakRepetition && gWaterColorNoisePatchBlendEnabled.Get<bool>() ? gWaterColorNoisePatchBlend.mfCurrent : 0.0f;
	rGlobalLayout.iWaterNormalExtraSamplePatchBlend = bBreakRepetition && gWaterNormalExtraSamplePatchBlendEnabled.Get<bool>() ? 1 : 0;
	static constexpr float kpfNormalSizeMultipliers[] = {shaders::kfWaterNormalOneOctaveOneSizeMultiplier, shaders::kfWaterNormalTwoOctaveOneSizeMultiplier, shaders::kfWaterNormalThreeOctaveOneSizeMultiplier};
	static_assert(std::size(kpfNormalSizeMultipliers) == std::extent_v<decltype(shaders::GlobalLayout::pWaterNormalPatchLattices)>);
	double pfSizeBases[] = {fSizeBaseOne, fSizeBaseTwo, fSizeBaseThree};
	uint32_t uiSeed = 0;
	for (int64_t i = 0; i < std::ssize(kpfNormalSizeMultipliers); ++i)
	{
		gPresentationContinuity.pWaterNormalLattices[i] = PopulatePatchLattice(rGlobalLayout.pWaterNormalPatchLattices[i], static_cast<double>(kpfNormalSizeMultipliers[i]) * pfSizeBases[i], uiSeed++);
	}
	gPresentationContinuity.pWaterColorNoiseLattices[0] = PopulatePatchLattice(rGlobalLayout.pWaterColorNoisePatchLattices[0], static_cast<double>(gWaterColorNoiseMultiplierOne.mfCurrent) * fNoiseFrequency, uiSeed++);
	gPresentationContinuity.pWaterColorNoiseLattices[1] = PopulatePatchLattice(rGlobalLayout.pWaterColorNoisePatchLattices[1], static_cast<double>(gWaterColorNoiseMultiplierTwo.mfCurrent) * fNoiseFrequency, uiSeed++);
	if (WaterFoamActive())
	{
		auto ReduceFoamOrigin = [&](float fTileSize, shaders::vec2& rf2ReducedOrigin)
		{
			double fInverseTileSize = 1.0 / static_cast<double>(fTileSize);
			rf2ReducedOrigin.x = static_cast<float>(std::fmod(fInverseTileSize * fCameraX, 2.0));
			rf2ReducedOrigin.y = static_cast<float>(std::fmod(fInverseTileSize * fCameraY, 2.0));
			return static_cast<float>(fInverseTileSize);
		};
		float fTextureInverseTileSize = ReduceFoamOrigin(gWaterFoamTextureTileSize.mfCurrent, rGlobalLayout.f2WaterFoamReducedTextureOrigin);
		rGlobalLayout.fWaterFoamTextureInverseTileSize = fTextureInverseTileSize;
		rGlobalLayout.fWaterFoamTextureStrength = gWaterFoamEnabled.Get<bool>() && !gbGraphicsPinned ? gWaterFoamTextureStrength.mfCurrent : 0.0f;
		rGlobalLayout.fWaterFoamEdgeSoftness = gWaterFoamEdgeSoftness.mfCurrent;
		rGlobalLayout.fWaterFoamErosionCurve = gWaterFoamErosionCurve.mfCurrent;
		rGlobalLayout.fWaterFoamDistanceSoften = gWaterFoamDistanceSoften.mfCurrent;
		float fBreakupInverseTileSize = ReduceFoamOrigin(gWaterFoamBreakupTileSize.mfCurrent, rGlobalLayout.f2WaterFoamBreakupReducedTextureOrigin);
		rGlobalLayout.fWaterFoamBreakupInverseTileSize = fBreakupInverseTileSize;
		rGlobalLayout.fWaterFoamBreakupAmount = gWaterFoamBreakupAmount.mfCurrent;
		rGlobalLayout.uiWaterFoamTextureIndex = static_cast<uint32_t>(gWaterFoamTextureIndex.GetIndex());
		rGlobalLayout.uiWaterFoamBreakupTextureIndex = static_cast<uint32_t>(gWaterFoamBreakupTextureIndex.GetIndex());
		float fSpawnNoiseInverseTileSize = ReduceFoamOrigin(gWaterFoamSpawnNoiseTileSize.mfCurrent, rGlobalLayout.f2WaterFoamSpawnNoiseReducedOrigin);
		rGlobalLayout.fWaterFoamSpawnNoiseInverseTileSize = fSpawnNoiseInverseTileSize;

		rGlobalLayout.fWaterFoamTexturePatchBlend = bBreakRepetition && gWaterFoamTexturePatchBlendEnabled.Get<bool>() ? gWaterFoamTexturePatchBlend.mfCurrent : 0.0f;
		rGlobalLayout.fWaterFoamBreakupPatchBlend = bBreakRepetition && gWaterFoamBreakupPatchBlendEnabled.Get<bool>() ? gWaterFoamBreakupPatchBlend.mfCurrent : 0.0f;
		rGlobalLayout.fWaterFoamSpawnNoisePatchBlend = bBreakRepetition && gWaterFoamSpawnNoisePatchBlendEnabled.Get<bool>() ? gWaterFoamSpawnNoisePatchBlend.mfCurrent : 0.0f;
		gPresentationContinuity.waterFoamTextureLattice = PopulatePatchLattice(rGlobalLayout.waterFoamTexturePatchLattice, static_cast<double>(fTextureInverseTileSize), uiSeed++);
		gPresentationContinuity.waterFoamBreakupLattice = PopulatePatchLattice(rGlobalLayout.waterFoamBreakupPatchLattice, static_cast<double>(fBreakupInverseTileSize), uiSeed++);
		gPresentationContinuity.waterFoamSpawnNoiseLattice = PopulatePatchLattice(rGlobalLayout.waterFoamSpawnNoisePatchLattice, static_cast<double>(fSpawnNoiseInverseTileSize), uiSeed++);
	}
	++gPresentationContinuity.iPublishedFrames;
}

// End is the hard cutoff when Start >= End so foam generation never stays active at or above End.
static float ComputeWaterFoamEmissionRate(float fCameraFraming)
{
	float fStart = gWaterFoamGenerationFadeStart.mfCurrent;
	float fEnd = gWaterFoamGenerationFadeEnd.mfCurrent;
	float fScale = 0.0f;
	if (fCameraFraming < fEnd)
	{
		fScale = fStart < fEnd ? engine::LerpAtHeight(fCameraFraming, fStart, fEnd, 1.0f, 0.0f) : 1.0f;
	}
	return gWaterFoamEmissionRate.mfCurrent * fScale;
}

// Fixed margin above the reference framing area so foam coverage stays independent of gExtraArea while
// keeping the default tilted view at CameraBase::kfFramingMinimum inside bucket 0 with room for
// visible-area padding and snap displacement.
constexpr float kfWaterFoamExtraArea = 1.85f;
constexpr float kfWaterFoamBucketHysteresis = 0.05f;
// Pausing, negative clock correction, or pinning graphics can drop mTickRemainderNanoseconds
// (up to kiMaximumAccumulatorTicks) without rewinding the simulation clock.
constexpr std::chrono::duration<float> kWaterFoamRewindThreshold(static_cast<float>(TimeStep::kiMaximumAccumulatorTicks + 1) * kfDeltaTime);

static void PopulateWaterFoam(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<float> elapsedTime)
{
	static bool sbInitialized = false;
	static RetainedAreaBasis sRetainedBasis {};
	static XMFLOAT4 sf4PreviousArea {};
	static int64_t siFramingBucket = 0;
	static std::chrono::duration<float> sPreviousElapsedTime(0.0f);
	static std::chrono::steady_clock::time_point sPreviousUpdate {};

	if (!WaterFoamActive())
	{
		rGlobalLayout.iWaterFoamEnabled = 0;
		sbInitialized = false;
		return;
	}

	std::chrono::steady_clock::time_point updateTime = std::chrono::steady_clock::now();
	XMFLOAT2 f2Offset = sRetainedBasis.Advance(engine::gpCamera->mBasisCoordinate);
	bool bClockReset = sbInitialized && (sPreviousElapsedTime - elapsedTime) > kWaterFoamRewindThreshold;
	bool bReset = !sbInitialized || gbWaterFoamReset || bClockReset;

	float fRenderFraming = engine::gpCamera->RenderFraming();
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	float fAspectRatio = gpSwapchainManager->mfAspectRatio;
	float fReferenceHeight = 2.0f * std::tan(0.5f * XMConvertToRadians(CameraBase::kfFramingFieldOfView));
	float fReferenceWidth = fReferenceHeight * fAspectRatio;
	VkExtent3D vkFoamExtent = gpTextureManager->mRenderTargetTextures.mWaterFoamHistoryTexture.mInfo.vkExtent3D;
	float fFoamWidth = static_cast<float>(vkFoamExtent.width);
	float fFoamHeight = static_cast<float>(vkFoamExtent.height);
	// Reserve two texels on each axis so floor-snapping in ComputeWorldSizedTexelArea keeps all four
	// edges of rf4VisibleArea inside f4Area.
	float fRequiredSpanFraming = std::max((rf4VisibleArea.z - rf4VisibleArea.x) / (fReferenceWidth * (1.0f - 2.0f / fFoamWidth)), (rf4VisibleArea.y - rf4VisibleArea.w) / (fReferenceHeight * (1.0f - 2.0f / fFoamHeight)));
	float fRequiredFraming = fRequiredSpanFraming / kfWaterFoamExtraArea;
	int64_t iTargetBucket = static_cast<int64_t>(std::ceil(std::log2(std::max(fRequiredFraming, CameraBase::kfFramingMinimum) / CameraBase::kfFramingMinimum)));

	if (bReset || iTargetBucket > siFramingBucket)
	{
		siFramingBucket = iTargetBucket;
	}
	else if (iTargetBucket < siFramingBucket)
	{
		float fLowerBoundary = CameraBase::kfFramingMinimum * std::ldexp(1.0f, static_cast<int>(siFramingBucket - 1));
		if (fRequiredFraming < fLowerBoundary * (1.0f - kfWaterFoamBucketHysteresis) || fRenderFraming <= CameraBase::kfFramingMinimum)
		{
			siFramingBucket = iTargetBucket;
		}
	}

	float fBucketFraming = CameraBase::kfFramingMinimum * std::ldexp(1.0f, static_cast<int>(siFramingBucket));
	XMVECTOR vecVisibleCenter = XMVectorSet(0.5f * (rf4VisibleArea.x + rf4VisibleArea.z), 0.5f * (rf4VisibleArea.y + rf4VisibleArea.w), 0.0f, 1.0f);
	XMFLOAT4 f4Area = ComputeWorldSizedTexelArea(kfWaterFoamExtraArea, fBucketFraming, fFoamWidth, fFoamHeight, fAspectRatio, vecVisibleCenter).f4Area;
	XMFLOAT4 f4PreviousArea = sf4PreviousArea;
	if (bReset)
	{
		f4PreviousArea = f4Area;
	}
	else
	{
		ShiftArea(f4PreviousArea, f2Offset);
	}
	float fAreaWidth = f4Area.z - f4Area.x;
	float fAreaHeight = f4Area.y - f4Area.w;
	float fPreviousAreaWidth = f4PreviousArea.z - f4PreviousArea.x;
	float fPreviousAreaHeight = f4PreviousArea.y - f4PreviousArea.w;
	int32_t iHistoryFilterMode = 0;
	int32_t iHistoryMip = 0;
	XMFLOAT2 f2HistoryHalfExtent {0.0f, 0.0f};
	float fFootprintRatio = fAreaWidth / fPreviousAreaWidth;
	if (!bReset && fFootprintRatio > 1.5f)
	{
		int32_t iMipLevels = static_cast<int32_t>(gpTextureManager->mRenderTargetTextures.mWaterFoamHistoryTexture.mInfo.iMipLevels);
		int32_t iScaleExponent = static_cast<int32_t>(std::lround(std::log2(fFootprintRatio)));
		int32_t iTargetMip = std::clamp(iScaleExponent - 1, 0, iMipLevels - 1);
		float fMipStep = std::ldexp(1.0f, iTargetMip);
		float fAlignedOffsetX = (f4Area.x - f4PreviousArea.x) * (fFoamWidth / fPreviousAreaWidth) / fMipStep;
		float fAlignedOffsetY = (f4PreviousArea.y - f4Area.y) * (fFoamHeight / fPreviousAreaHeight) / fMipStep;
		bool bAligned = iTargetMip == iScaleExponent - 1 && std::abs(fAlignedOffsetX - std::round(fAlignedOffsetX)) < 1.0e-3f && std::abs(fAlignedOffsetY - std::round(fAlignedOffsetY)) < 1.0e-3f;
		if (bAligned)
		{
			iHistoryFilterMode = 1;
			iHistoryMip = iTargetMip;
			float fMipWidth = static_cast<float>(std::max(1ui32, vkFoamExtent.width >> iHistoryMip));
			float fMipHeight = static_cast<float>(std::max(1ui32, vkFoamExtent.height >> iHistoryMip));
			f2HistoryHalfExtent = {0.5f / fMipWidth, 0.5f / fMipHeight};
		}
		else
		{
			iHistoryFilterMode = 2;
			iHistoryMip = std::clamp(iTargetMip - 2, 0, iMipLevels - 1);
			float fMipWidth = static_cast<float>(std::max(1ui32, vkFoamExtent.width >> iHistoryMip));
			float fMipHeight = static_cast<float>(std::max(1ui32, vkFoamExtent.height >> iHistoryMip));
			f2HistoryHalfExtent = {0.5f * (fAreaWidth / fPreviousAreaWidth) * (fMipWidth / fFoamWidth), 0.5f * (fAreaHeight / fPreviousAreaHeight) * (fMipHeight / fFoamHeight)};
		}
	}
	// Wave elapsedTime follows simulation time; foam lifetime uses wall time across render gaps and holds while gameplay is paused.
	float fDeltaTime = !bReset && !gbGameplayPaused ? std::chrono::duration<float>(updateTime - sPreviousUpdate).count() : 0.0f;
	float fJStart = gWaterFoamJStart.mfCurrent;
	float fJFull = std::min(gWaterFoamJFull.mfCurrent, fJStart - 0.001f);
	rGlobalLayout.f4WaterFoamArea = f4Area;
	rGlobalLayout.f4WaterFoamPreviousArea = f4PreviousArea;
	rGlobalLayout.f2WaterFoamAreaSize.x = fAreaWidth;
	rGlobalLayout.f2WaterFoamAreaSize.y = fAreaHeight;
	rGlobalLayout.f2WaterFoamAreaInverseSize.x = 1.0f / fAreaWidth;
	rGlobalLayout.f2WaterFoamAreaInverseSize.y = 1.0f / fAreaHeight;
	rGlobalLayout.f2WaterFoamPreviousAreaInverseSize.x = 1.0f / fPreviousAreaWidth;
	rGlobalLayout.f2WaterFoamPreviousAreaInverseSize.y = 1.0f / fPreviousAreaHeight;
	rGlobalLayout.f2WaterFoamHistoryHalfExtent.x = f2HistoryHalfExtent.x;
	rGlobalLayout.f2WaterFoamHistoryHalfExtent.y = f2HistoryHalfExtent.y;
	rGlobalLayout.iWaterFoamHistoryFilterMode = iHistoryFilterMode;
	rGlobalLayout.iWaterFoamHistoryMip = iHistoryMip;
	rGlobalLayout.fWaterFoamEmissionRate = ComputeWaterFoamEmissionRate(fRenderFraming);
	rGlobalLayout.fWaterFoamJStart = fJStart;
	rGlobalLayout.fWaterFoamJInverseRange = 1.0f / (fJStart - fJFull);
	rGlobalLayout.fWaterFoamSpawnNoiseAmount = gWaterFoamSpawnNoiseAmount.mfCurrent;
	rGlobalLayout.fWaterFoamDecayRate = std::log(2.0f) / gWaterFoamHalfLife.mfCurrent;
	rGlobalLayout.fWaterFoamDeltaTime = fDeltaTime;
	rGlobalLayout.iWaterFoamReset = bReset ? 1 : 0;
	rGlobalLayout.iWaterFoamEnabled = 1;
	sf4PreviousArea = f4Area;
	sPreviousElapsedTime = bReset ? elapsedTime : std::max(sPreviousElapsedTime, elapsedTime);
	sPreviousUpdate = updateTime;
	sbInitialized = true;
	gbWaterFoamReset = false;
}

// Each wave's k*A is Slope / sqrt(count), so Choppiness 1 sets the band's RMS of the summed Q*k*A terms to 0.4, below
// the fold limit of 1. Amplitude publishes Slope only as the shader's band gate.
constexpr float kfSteepnessPerChoppiness = std::numbers::sqrt2_v<float> / 2.5f;

static float ComputeGerstnerBandSteepness(float fSlope, float fChoppiness)
{
	return fSlope > 0.0f ? fChoppiness * kfSteepnessPerChoppiness / fSlope : 0.0f;
}

void PopulateWaterParameters(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent, std::chrono::duration<float> elapsedTime)
{
	rGlobalLayout.fWaterTerrainHeight = gWaterTerrainHeight.mfCurrent;
	rGlobalLayout.fWaterTerrainFadeInverse = 1.0f / gWaterTerrainFade.mfCurrent;

	rGlobalLayout.fWaterDepthLookupTableFeather = gWaterDepthLookupTableFeather.mfCurrent;
	rGlobalLayout.fWaterDepthColorFeather = gWaterDepthColorFeather.mfCurrent;
	rGlobalLayout.fWaterDepthColorFloor = gWaterDepthColorFloor.mfCurrent;
	rGlobalLayout.fWaterUnderseaCompressionInverse = 1.0f / gWaterUnderseaCompression.mfCurrent; // TerrainElevation.frag undersea depth-curve exponent
	rGlobalLayout.fWaterDepthReflectionFeatherInverse = 1.0f / (fDayPercent * gWaterDepthReflectionFeather.mfCurrent); // unguarded: night dayPercent=0 -> +inf absorbed by the shader clamp
	rGlobalLayout.fWaterColorNoiseFrequency = gWaterColorNoiseFrequency.mfCurrent;

	PopulateWaterSunsetFade(rGlobalLayout, fSunAngle);

	rGlobalLayout.fWaterFresnel = std::pow(fDayPercent, 0.5f) * gWaterFresnel.mfCurrent;
	rGlobalLayout.fWaterColorBottom = gWaterColorBottom.mfCurrent;
	rGlobalLayout.fWaterColorHeightInverse = 1.0f / gWaterColorHeight.mfCurrent;
	rGlobalLayout.fWaterColorNoiseAmount = gWaterColorNoiseAmount.mfCurrent;
	rGlobalLayout.fWaterColorNoiseWeightOne = gWaterColorNoiseWeightOne.mfCurrent;
	rGlobalLayout.fWaterColorNoiseWeightTwo = gWaterColorNoiseWeightTwo.mfCurrent;
	rGlobalLayout.fWaterColorNoiseMultiplierOne = gWaterColorNoiseMultiplierOne.mfCurrent;
	rGlobalLayout.fWaterColorNoiseMultiplierTwo = gWaterColorNoiseMultiplierTwo.mfCurrent;

	rGlobalLayout.fWaterDirectional = std::pow(1.0f - fDayPercent, 2.0f);

	float fBreakStart = gWaterBreakStartDepth.mfCurrent;
	float fBreakEnd = gWaterBreakEndDepth.mfCurrent;
	float fEffectiveBreakStart = std::min(fBreakStart, fBreakEnd);
	float fBreakRange = fBreakEnd - fEffectiveBreakStart;
	float fMediumShoreWidth = gWaterMediumShoreSoftness.mfCurrent;
	rGlobalLayout.fWaterBreakEndDepthInverse = 1.0f / fBreakEnd;
	rGlobalLayout.fWaterBreakBlendStart = fEffectiveBreakStart;
	rGlobalLayout.fWaterBreakBlendInverseRange = fBreakRange > 0.0f ? 1.0f / fBreakRange : 0.0f;
	rGlobalLayout.fWaterBreakBlendCurve = gWaterBreakBlendCurve.mfCurrent;
	rGlobalLayout.fWaterMediumShoreFadeInverseWidth = fMediumShoreWidth > 0.0f ? 1.0f / fMediumShoreWidth : 0.0f;
	float fLowSlope = gWaterLowSlope.mfCurrent;
	rGlobalLayout.fWaterLowSteepness = ComputeGerstnerBandSteepness(fLowSlope, gWaterLowChoppiness.mfCurrent);
	rGlobalLayout.fWaterWaveNormalBlend = gWaterWaveNormalBlend.mfCurrent;
	rGlobalLayout.fWaterLowAmplitude = fLowSlope;

	PopulateWaterFoam(rGlobalLayout, elapsedTime);
	PopulateWaterReducedUv(rGlobalLayout, elapsedTime);
}

// Gerstner wave phase-reduction modulus (shared by both bands).
constexpr double kfWaveTwoPi = 2.0 * 3.14159265358979323846;

// Staging avoids slow reads from write-combined uniform memory. Band tunable changes rebuild direction,
// wavenumber, CPU-only angular rate, raw amplitude in pf4WavesOne[i].z, and phase offset. Each populated
// band updates reduced phase, Nyquist-filtered amplitude in pf4WavesTwo[i].y, and the foam compression
// coefficient (steepness * wavenumber * raw amplitude) in pf4WavesOne[i].w per frame. WaterDisplacement.comp
// reads pf4WavesOne[i].w for foam compression, and PopulateWaterFoam fades fWaterFoamEmissionRate with camera
// height. Both arrays match shader capacity, and each copies to MainLayout in one memcpy that relies on
// matching XMFLOAT4 and shaders::vec4 element layouts.
struct GerstnerWaveBandStaging
{
	XMFLOAT4 pf4WavesOne[256];
	XMFLOAT4 pf4WavesTwo[256];
	float pfPhaseOffset[256] {};
};

// Consumed band tunables snapshot; inequality vs last frame triggers an invariant rebuild. iCount
// defaults to -1 (never a resolved count) so the first real frame always rebuilds. Choppiness and
// Wave Time Scale are deliberately absent: Choppiness publishes in Global and the time scale is read
// per frame, as is the framing amplitude-fade scale.
struct WaveBandTunables
{
	int64_t iCount = -1;
	float fDirectionDegrees = 0.0f;
	float fSpreadDegrees = 0.0f;
	float fWavelengthShortest = 0.0f;
	float fWavelengthLongest = 0.0f;
	float fSlope = 0.0f;

	bool operator==(const WaveBandTunables&) const = default;
};

static GerstnerWaveBandStaging sLowWaveStaging {};
static WaveBandTunables sLowWaveTunables {};

// Spectrum-affecting FFT tunables snapshot; inequality triggers WaterFftSpectrum.comp H0 regeneration.
struct WaterFftSpectrumTunables
{
	float fWindSpeed = -1.0f;
	float fWindDirectionDegrees = 0.0f;
	float fFetch = 0.0f;
	float fWaterDepth = 0.0f;
	float fSwell = 0.0f;
	float fDirectionalSpread = 0.0f;
	float fShortWaveDamping = 0.0f;
	float fCascadeZeroSize = 0.0f;
	float fCascadeOneSize = 0.0f;
	float fCascadeTwoSize = 0.0f;

	bool operator==(const WaterFftSpectrumTunables&) const = default;
};
static WaterFftSpectrumTunables sWaterFftSpectrumTunables {};

static void WriteZeroWaterFftDispatches(int64_t iCommandBuffer)
{
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftTimeStepPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftInversePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		gpPipelineManager->mpWaterFftMergePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
	}
}

// Cached wave terms require fixed per-wave float expression order and RandomEngine consumption: two draws per wave, both
// always taken.
static void PopulateGerstnerBand(const WaveBandTunables& rTunables, WaveBandTunables& rCachedTunables, GerstnerWaveBandStaging& rStaging, shaders::vec4* pf4LayoutWavesOne, shaders::vec4* pf4LayoutWavesTwo, int32_t& riLayoutCount, float& rfLayoutAmplitudeScale, uint32_t uiSeed, double fWaveTime, double fWaveCameraX, double fWaveCameraY, float fAmplitudeScale, float fSteepness, bool bKeepUnfadedForFoam, float fQuadSize)
{
	if (fAmplitudeScale <= 0.0f && !bKeepUnfadedForFoam)
	{
		riLayoutCount = 0;
		rfLayoutAmplitudeScale = 0.0f;
		return;
	}

	int64_t iCount = rTunables.iCount;
	if (rTunables != rCachedTunables)
	{
		rCachedTunables = rTunables;

		// Wavelengths are geometric between Shortest and Longest, and dividing amplitude by sqrt(count) keeps the band's
		// RMS slope independent of the count.
		float fWavelengthShortest = rTunables.fWavelengthShortest;
		float fWavelengthLongest = rTunables.fWavelengthLongest;
		float fWavelengthRatio = fWavelengthLongest / fWavelengthShortest;
		float fAmplitudeNumerator = rTunables.fSlope / std::sqrt(static_cast<float>(iCount));
		common::RandomEngine randomEngine(uiSeed);
		for (int64_t i = 0; i < iCount; ++i)
		{
			float fDirectionRandom = common::Random(randomEngine);
			float fPhaseRandom = common::Random(randomEngine);

			float fWavelength = fWavelengthShortest * std::pow(fWavelengthRatio, static_cast<float>(i) / static_cast<float>(iCount - 1));
			float fWavenumber = XM_2PI / fWavelength;
			rStaging.pf4WavesTwo[i].x = fWavenumber;

			// Counter-clockwise from +x.
			float fAngle = XMConvertToRadians(rTunables.fDirectionDegrees + rTunables.fSpreadDegrees * (2.0f * fDirectionRandom - 1.0f));
			rStaging.pf4WavesOne[i].x = std::cos(fAngle);
			rStaging.pf4WavesOne[i].y = std::sin(fAngle);
			rStaging.pf4WavesOne[i].z = fAmplitudeNumerator / fWavenumber;

			rStaging.pf4WavesTwo[i].z = std::sqrt(9.81f * fWavenumber);
			rStaging.pfPhaseOffset[i] = XM_2PI * fPhaseRandom;
		}
	}

	// The shader phase is k*dot(D, x) + w, so subtracting the time term makes waves travel along +D.
	double fTimeScale = static_cast<double>(gWaterLowTimeScale.mfCurrent);
	float fAliasWeightSum = 0.0f;
	for (int64_t i = 0; i < iCount; ++i)
	{
		// A wave shorter than two grid quads aliases on the vertex grid and flickers as the quad size re-latches.
		float fQuads = XM_2PI / (rStaging.pf4WavesTwo[i].x * fQuadSize);
		float fAlias = std::clamp((fQuads - 2.0f) * 0.5f, 0.0f, 1.0f);
		float fAliasWeight = fAlias * fAlias * (3.0f - 2.0f * fAlias);
		fAliasWeightSum += fAliasWeight;
		rStaging.pf4WavesTwo[i].y = rStaging.pf4WavesOne[i].z * fAliasWeight;
		rStaging.pf4WavesOne[i].w = fSteepness * rStaging.pf4WavesTwo[i].x * rStaging.pf4WavesOne[i].z;
		double fDirectionX = static_cast<double>(rStaging.pf4WavesOne[i].x);
		double fDirectionY = static_cast<double>(rStaging.pf4WavesOne[i].y);
		double fWavenumber = static_cast<double>(rStaging.pf4WavesTwo[i].x);
		double fRate = static_cast<double>(rStaging.pf4WavesTwo[i].z);
		double fPhaseOffset = static_cast<double>(rStaging.pfPhaseOffset[i]);
		rStaging.pf4WavesTwo[i].w = static_cast<float>(std::fmod((fDirectionX * fWaveCameraX + fDirectionY * fWaveCameraY) * fWavenumber + fPhaseOffset - fRate * fTimeScale * fWaveTime, kfWaveTwoPi));
	}

	if (fAliasWeightSum <= 0.0f && !bKeepUnfadedForFoam)
	{
		riLayoutCount = 0;
		rfLayoutAmplitudeScale = 0.0f;
		return;
	}

	std::memcpy(pf4LayoutWavesOne, rStaging.pf4WavesOne, static_cast<size_t>(iCount) * sizeof(pf4LayoutWavesOne[0]));
	std::memcpy(pf4LayoutWavesTwo, rStaging.pf4WavesTwo, static_cast<size_t>(iCount) * sizeof(pf4LayoutWavesTwo[0]));
	riLayoutCount = static_cast<int32_t>(iCount);
	rfLayoutAmplitudeScale = fAliasWeightSum > 0.0f && rTunables.fSlope > 0.0f ? fAmplitudeScale : 0.0f;
}

static void PopulateWaterFft(int64_t iCommandBuffer, shaders::MainLayout& rMainLayout, double fWaveCameraX, double fWaveCameraY, float fMediumAmplitudeScale, float fQuadSize)
{
	if (fMediumAmplitudeScale <= 0.0f)
	{
		WriteZeroWaterFftDispatches(iCommandBuffer);
		rMainLayout.fWaterMediumAmplitudeScale = 0.0f;
		return;
	}
	float fWindSpeed = gWaterMediumWindSpeed.mfCurrent;

	static constexpr float kfGravity = 9.81f;
	// Split adjacent cascades at 4 cycles per finer patch, clamped so every cascade retains usable bins without overlap or aliasing.
	static constexpr double kfSplitCyclesPerPatch = 4.0;

	float fCascadeZeroSize = gWaterMediumCascadeZeroSize.mfCurrent;
	float fCascadeOneSize = gWaterMediumCascadeOneSize.mfCurrent;
	float fCascadeTwoSize = gWaterMediumCascadeTwoSize.mfCurrent;
	float pfCascadeSizes[shaders::kiWaterFftCascadeCount] = {fCascadeZeroSize, fCascadeOneSize, fCascadeTwoSize};
	float pfCascadeWeights[shaders::kiWaterFftCascadeCount] = {gWaterMediumCascadeZeroWeight.mfCurrent, gWaterMediumCascadeOneWeight.mfCurrent, gWaterMediumCascadeTwoWeight.mfCurrent};
	double pfCascadeLength[shaders::kiWaterFftCascadeCount] {};
	double pfCascadeInverseLength[shaders::kiWaterFftCascadeCount] {};
	float pfCascadeDeltaK[shaders::kiWaterFftCascadeCount] {};
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		pfCascadeLength[i] = static_cast<double>(pfCascadeSizes[i]);
		pfCascadeInverseLength[i] = 1.0 / pfCascadeLength[i];
		pfCascadeDeltaK[i] = static_cast<float>(kfWaveTwoPi * pfCascadeInverseLength[i]);
	}

	// Derive integer squared-bin cutoffs from unrounded cycles-per-meter splits so adjacent cascades partition physical
	// modes without binary32 boundary overlap.
	double fHalfSize = 0.5 * static_cast<double>(shaders::kiWaterFftSize);
	double fNyquistCycles0 = fHalfSize * pfCascadeInverseLength[0];
	double fNyquistCycles1 = fHalfSize * pfCascadeInverseLength[1];
	double fNyquistCycles2 = fHalfSize * pfCascadeInverseLength[2];
	// The explicit DC guard in WaterFftSpectrum.comp owns the lower cutoff of the coarsest cascade.
	double fCyclesMin2 = 0.0;
	double fSplit12Cycles = std::clamp(kfSplitCyclesPerPatch * pfCascadeInverseLength[1], pfCascadeInverseLength[2], fNyquistCycles2);
	double fSplit01MaxCycles = std::min(fNyquistCycles0, fNyquistCycles1);
	double fSplit01MinCycles = std::min(fSplit12Cycles + 2.0 * pfCascadeInverseLength[1], fSplit01MaxCycles);
	double fSplit01Cycles = std::clamp(kfSplitCyclesPerPatch * pfCascadeInverseLength[0], fSplit01MinCycles, fSplit01MaxCycles);
	double pfCascadeCyclesMin[shaders::kiWaterFftCascadeCount] = {fSplit01Cycles, fSplit12Cycles, fCyclesMin2};
	double pfCascadeCyclesMax[shaders::kiWaterFftCascadeCount] = {fNyquistCycles0, fSplit01Cycles, fSplit12Cycles};
	auto CyclesToBinSquaredCutoff = [](double fCycles, double fLength) -> int32_t
	{
		if (fCycles <= 0.0)
		{
			return 0;
		}
		double fBins = fCycles * fLength;
		return static_cast<int32_t>(std::ceil(fBins * fBins - 1.0e-9));
	};
	float fAmplitudeScale = gWaterMediumAmplitudeScale.mfCurrent;

	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		double fInverseLength = pfCascadeInverseLength[i];
		rMainLayout.pf2WaterFftCascadeOriginUv[i].x = static_cast<float>(std::fmod(fWaveCameraX * fInverseLength, 1.0));
		rMainLayout.pf2WaterFftCascadeOriginUv[i].y = static_cast<float>(std::fmod(fWaveCameraY * fInverseLength, 1.0));
		rMainLayout.pfWaterFftCascadeInverseLength[i] = static_cast<float>(fInverseLength);
		rMainLayout.pfWaterFftCascadeDeltaK[i] = pfCascadeDeltaK[i];
		rMainLayout.piWaterFftCascadeBinSquaredMin[i] = CyclesToBinSquaredCutoff(pfCascadeCyclesMin[i], pfCascadeLength[i]);
		rMainLayout.piWaterFftCascadeBinSquaredMax[i] = CyclesToBinSquaredCutoff(pfCascadeCyclesMax[i], pfCascadeLength[i]);
		rMainLayout.pfWaterFftCascadeWeight[i] = fAmplitudeScale * pfCascadeWeights[i];
		float fTexelSize = pfCascadeSizes[i] / static_cast<float>(shaders::kiWaterFftSize);
		rMainLayout.pfWaterFftDisplacementLod[i] = std::clamp(std::log2(std::max(fQuadSize / fTexelSize, 1.0f)), 0.0f, static_cast<float>(shaders::kiWaterFftMipLevels - 1));
	}

	float fWindDirectionDegrees = gWaterMediumWindDirectionDegrees.mfCurrent;
	float fFetch = gWaterMediumFetch.mfCurrent;
	float fWaterDepth = gWaterMediumWaterDepth.mfCurrent;
	float fSwell = gWaterMediumSwell.mfCurrent;
	float fDirectionalSpread = std::clamp(gWaterMediumDirectionalSpread.mfCurrent, 0.0f, 1.0f);
	float fShortWaveDamping = gWaterMediumShortWaveDamping.mfCurrent;

	float fWindRadians = XMConvertToRadians(fWindDirectionDegrees);
	float fWindCosine = std::cos(fWindRadians);
	float fWindSine = std::sin(fWindRadians);
	float fAlpha = 0.076f * std::pow((fWindSpeed * fWindSpeed) / (fFetch * kfGravity), 0.22f);
	float fPeakOmega = 22.0f * std::cbrt((kfGravity * kfGravity) / (fWindSpeed * fFetch));

	rMainLayout.f2WaterFftWindDirection.x = fWindCosine;
	rMainLayout.f2WaterFftWindDirection.y = fWindSine;
	rMainLayout.fWaterFftDepth = fWaterDepth;
	rMainLayout.fWaterFftDepthOverGravitySquareRoot = std::sqrt(fWaterDepth / kfGravity);
	rMainLayout.fWaterFftSwellScale = 16.0f * fSwell * fSwell;
	rMainLayout.fWaterFftDirectionalSpread = fDirectionalSpread;
	rMainLayout.fWaterFftShortWaveDampingSquared = fShortWaveDamping * fShortWaveDamping;
	rMainLayout.fWaterFftAlphaGravitySquared = fAlpha * kfGravity * kfGravity;
	rMainLayout.fWaterFftPeakOmega = fPeakOmega;
	rMainLayout.fWaterFftHasselmannTailSlope = -2.33f - 1.45f * (fWindSpeed * fPeakOmega / kfGravity - 1.17f);
	rMainLayout.fWaterFftTime = static_cast<float>(sfWaterFftTime);
	rMainLayout.fWaterFftChoppiness = gWaterMediumChoppiness.mfCurrent;
	rMainLayout.fWaterFftAsymmetrySkew = gWaterMediumAsymmetrySkew.mfCurrent;
	rMainLayout.fWaterMediumAmplitudeScale = fMediumAmplitudeScale;

	WaterFftSpectrumTunables spectrumTunables
	{
		.fWindSpeed = fWindSpeed,
		.fWindDirectionDegrees = fWindDirectionDegrees,
		.fFetch = fFetch,
		.fWaterDepth = fWaterDepth,
		.fSwell = fSwell,
		.fDirectionalSpread = fDirectionalSpread,
		.fShortWaveDamping = fShortWaveDamping,
		.fCascadeZeroSize = fCascadeZeroSize,
		.fCascadeOneSize = fCascadeOneSize,
		.fCascadeTwoSize = fCascadeTwoSize,
	};
	bool bSpectrumDirty = gbWaterFftSpectrumDirty || spectrumTunables != sWaterFftSpectrumTunables;
	if (bSpectrumDirty)
	{
		sWaterFftSpectrumTunables = spectrumTunables;
		gbWaterFftSpectrumDirty = false;
	}

	static constexpr int64_t kiFftTileGroups = shaders::kiWaterFftSize / shaders::kiComputeTileSize;
	for (int64_t i = 0; i < shaders::kiWaterFftCascadeCount; ++i)
	{
		if (bSpectrumDirty)
		{
			gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, kiFftTileGroups, kiFftTileGroups, 1);
		}
		else
		{
			gpPipelineManager->mpWaterFftSpectrumPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
		}
		gpPipelineManager->mpWaterFftTimeStepPipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, kiFftTileGroups, kiFftTileGroups, 1);
		gpPipelineManager->mpWaterFftInversePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, 1, shaders::kiWaterFftSize, 2);
		gpPipelineManager->mpWaterFftMergePipelines[i].WriteIndirectComputeBuffer(iCommandBuffer, kiFftTileGroups, kiFftTileGroups, 1);
	}
}

// Wave phase reduction uses the same elapsed time as RenderFrameGlobal. PopulateGerstnerBand publishes a zero
// count when framing fully fades the low band (or every visual wave aliases out) and foam generation is inactive
// or faded out, so WaterDisplacement.comp skips that band's Gerstner loop.
static void PopulateWaves(int64_t iCommandBuffer, shaders::MainLayout& rMainLayout, float fCurrentTime, GraphicsQualityLevel eWaterLevel)
{
	if (eWaterLevel == GraphicsQualityLevel::kLow)
	{
		rMainLayout.iWaterLowCount = 0;
		rMainLayout.fWaterLowAmplitudeScale = 0.0f;
		rMainLayout.fWaterMediumAmplitudeScale = 0.0f;
		WriteZeroWaterFftDispatches(iCommandBuffer);
		return;
	}

	double fWaveTime = static_cast<double>(fCurrentTime);
	XMFLOAT4A f4WaveCameraPosition {};
	XMStoreFloat4A(&f4WaveCameraPosition, engine::gpCamera->mVecPosition);
	// WaterDisplacement.comp adds dot(direction, worldPosition - waterOrigin) to this term, so the term must carry the
	// absolute camera position for the wave phase to be continuous: reconstruct it as a double from the camera cell
	// and the camera's local position, exactly as the reduced water origins do. CPU only — the uploaded phase is
	// already reduced modulo 2*pi.
	auto [fWaveCellX, fWaveCellY] = CellCenterOffsetDouble(kOriginCoordinate, engine::gpCamera->mBasisCoordinate);
	double fWaveCameraX = fWaveCellX + static_cast<double>(f4WaveCameraPosition.x);
	double fWaveCameraY = fWaveCellY + static_cast<double>(f4WaveCameraPosition.y);

	// Camera framing scales geometric wave amplitudes using each stack's Start and End settings.
	float fCameraFraming = engine::gpCamera->RenderFraming();
	float fQuadSize = std::max(engine::gpCamera->mf2VisibleAreaQuadSize.x, engine::gpCamera->mf2VisibleAreaQuadSize.y);
	float fLowFadeStart = gWaterLowAmplitudeFadeStart.mfCurrent;
	float fLowFadeEnd = gWaterLowAmplitudeFadeEnd.mfCurrent;
	float fLowAmplitudeScale = std::clamp((fLowFadeEnd - fCameraFraming) / std::max(fLowFadeEnd - fLowFadeStart, 1.0e-3f), 0.0f, 1.0f);
	float fMediumAmplitudeScale = WaterMediumAmplitudeFade(fCameraFraming);

	bool bKeepUnfadedForFoam = WaterFoamActive() && ComputeWaterFoamEmissionRate(fCameraFraming) > 0.0f;

	if (gWaterDisableLowWaves.Get<bool>())
	{
		rMainLayout.iWaterLowCount = 0;
		rMainLayout.fWaterLowAmplitudeScale = 0.0f;
	}
	else
	{
		WaveBandTunables lowTunables {.iCount = gWaterLowCount.Get<int64_t>(), .fDirectionDegrees = gWaterLowDirectionDegrees.mfCurrent, .fSpreadDegrees = gWaterLowSpreadDegrees.mfCurrent, .fWavelengthShortest = gWaterLowWavelengthShortest.mfCurrent, .fWavelengthLongest = gWaterLowWavelengthLongest.mfCurrent, .fSlope = gWaterLowSlope.mfCurrent};
		float fLowSteepness = ComputeGerstnerBandSteepness(lowTunables.fSlope, gWaterLowChoppiness.mfCurrent);
		PopulateGerstnerBand(lowTunables, sLowWaveTunables, sLowWaveStaging, rMainLayout.pf4LowWavesOne, rMainLayout.pf4LowWavesTwo, rMainLayout.iWaterLowCount, rMainLayout.fWaterLowAmplitudeScale, 0, fWaveTime, fWaveCameraX, fWaveCameraY, fLowAmplitudeScale, fLowSteepness, bKeepUnfadedForFoam, fQuadSize);
	}

	PopulateWaterFft(iCommandBuffer, rMainLayout, fWaveCameraX, fWaveCameraY, fMediumAmplitudeScale, fQuadSize);
}

void ClearWaterMain(int64_t iCommandBuffer)
{
	shaders::MainLayout& rMainLayout = *reinterpret_cast<shaders::MainLayout*>(&gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	gpPipelineManager->mpPipelines[kPipelineWater].WriteIndirectBuffer(iCommandBuffer, 0);
	gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
	WriteZeroWaterFftDispatches(iCommandBuffer);
	rMainLayout.iWaterLowCount = 0;
	rMainLayout.iWaterActiveQuadX = 0;
	rMainLayout.iWaterActiveQuadY = 0;
	rMainLayout.fWaterLowAmplitudeScale = 0.0f;
	rMainLayout.fWaterMediumAmplitudeScale = 0.0f;
}

void RenderWaterMain(int64_t iCommandBuffer, std::chrono::duration<float> currentTime)
{
	shaders::MainLayout& rMainLayout = *reinterpret_cast<shaders::MainLayout*>(&gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);
	GraphicsQualityLevel eWaterLevel = static_cast<GraphicsQualityLevel>(std::clamp(gWaterLevel.Get<int64_t>(), 0i64, static_cast<int64_t>(GraphicsQualityLevel::kCount) - 1));

	// Per-frame visible-area LOD draw params for water. The water pipeline binds a single concat
	// mesh buffer holding all LODs; per-frame we tell vkCmdDrawIndexedIndirect which LOD's index
	// range and vertex base to draw. engine::CameraBase computes miVisibleAreaLevelOfDetail from framing with 4×
	// hysteresis bands; mesh density and snap-grid are in lockstep. Terrain draws via one
	// vkCmdDrawIndexedIndirect per island template in CommandBufferRecordMain.cpp.
	int64_t iLevelOfDetail = engine::gpCamera->miVisibleAreaLevelOfDetail;
	const BufferManager::VisibleAreaMeshLod& rWaterLevelOfDetail = gpBufferManager->mpWaterMeshLods[iLevelOfDetail];
	gpPipelineManager->mpPipelines[kPipelineWater].WriteIndirectBuffer(iCommandBuffer, 1, rWaterLevelOfDetail.iIndexCount, rWaterLevelOfDetail.iIndexOffset, rWaterLevelOfDetail.iVertexOffset);

	// Active LOD's vertex-grid dims (iQuadCount* == iMeshX/Y - 1). Read by:
	//   1) WaterDisplacement.comp — bounds-checks each thread, only writes the top-left rectangle.
	//   2) Water.vert — scales f2InTexcoord to the matching texel index via texelFetch.
	//   3) WaterFoam.comp — clamps native compression samples to the active grid.
	// All consumers read the same values, including frames with no renderable camera cell.
	rMainLayout.iWaterActiveQuadX = static_cast<int32_t>(rWaterLevelOfDetail.iQuadCountX);
	rMainLayout.iWaterActiveQuadY = static_cast<int32_t>(rWaterLevelOfDetail.iQuadCountY);

	// Low writes a zero dispatch because Water.vert also bypasses the displacement textures. Medium and High use
	// one workgroup per kiComputeTileSize block over the active LOD sub-region, written per framebuffer to match
	// RecordComputeIndirect's slot indexing.
	if (eWaterLevel == GraphicsQualityLevel::kLow)
	{
		gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].WriteIndirectComputeBuffer(iCommandBuffer, 0, 0, 0);
	}
	else
	{
		gpPipelineManager->mpPipelines[kPipelineWaterDisplacement].WriteIndirectComputeBuffer(iCommandBuffer, TileCount(rWaterLevelOfDetail.iQuadCountX + 1), TileCount(rWaterLevelOfDetail.iQuadCountY + 1), 1);
	}

	PopulateWaves(iCommandBuffer, rMainLayout, currentTime.count(), eWaterLevel);
}

} // namespace engine

#endif // defined(BT_CLIENT)
