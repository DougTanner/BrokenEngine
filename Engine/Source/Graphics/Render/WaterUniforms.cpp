#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HeightLerpWrapperQuartet.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"
#include "WaterUniformsInternal.h"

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
	rGlobalLayout.water.fWaterDepthLookupTableSunsetFade = gWaterDepthLookupTableSunsetFadeIntensity.mfCurrent * std::pow(fSunsetFade, gWaterDepthLookupTableSunsetFadePower.mfCurrent);
}

static bool sbBeachClockInitialized = false;
static bool sbBeachClockAdvancedThisFrame = false;
static std::chrono::duration<double> sBeachHighWaterElapsedTime(0.0);
static bool sbNormalScrollClockInitialized = false;
static std::chrono::duration<double> sNormalScrollHighWaterElapsedTime(0.0);
// Beach component temporal rates relative to gWaterBeachWaveSpeed, near the square root of each wavenumber ratio
// (deep-water dispersion), so longer components travel faster.
constexpr double kpfBeachWaveRateRatios[] = {1.0, 0.911, 0.819, 0.735};
static_assert(std::size(kpfBeachWaveRateRatios) == std::extent_v<decltype(BeachContinuityReport::pfWavePhases)>);
static double spfBeachWavePhases[std::size(kpfBeachWaveRateRatios)] {};
static double sfBeachSetPhase = 0.0;
static double sfBeachLastDeltaSeconds = 0.0;
static bool sbBeachRewound = false;

// Advances beach wave/set phases on the shared high-water clock before world-render skips so rewinds during
// minimized or world-hidden frames still reset beach phases and rebase the normal-scroll clock.
void AdvanceWaterBeachTime(std::chrono::duration<double> elapsedTime)
{
	bool bFirstCall = !sbBeachClockInitialized;
	HighWaterClockStep clockStep = AdvanceHighWaterClock(sbBeachClockInitialized, sBeachHighWaterElapsedTime, elapsedTime);
	sfBeachLastDeltaSeconds = clockStep.fDeltaSeconds;
	sbBeachRewound = clockStep.bRewound;
	sbBeachClockAdvancedThisFrame = true;
	if (clockStep.bRewound)
	{
		sbNormalScrollClockInitialized = true;
		sNormalScrollHighWaterElapsedTime = elapsedTime;
	}

	if (bFirstCall || clockStep.bRewound || gbGraphicsPinned)
	{
		for (double& rfWavePhase : spfBeachWavePhases)
		{
			rfWavePhase = 0.0;
		}
		sfBeachSetPhase = 0.0;
	}
	else
	{
		double fWaveSpeed = static_cast<double>(gWaterBeachWaveSpeed.mfCurrent);
		for (int64_t i = 0; i < std::ssize(spfBeachWavePhases); ++i)
		{
			spfBeachWavePhases[i] = std::fmod(spfBeachWavePhases[i] + kpfBeachWaveRateRatios[i] * fWaveSpeed * clockStep.fDeltaSeconds, kfWaveTwoPi);
		}
		sfBeachSetPhase = std::fmod(sfBeachSetPhase + static_cast<double>(gWaterBeachSetSpeed.mfCurrent) * clockStep.fDeltaSeconds, kfWaveTwoPi);
	}
}

struct WaterNormalOctave
{
	float fSizeMultiplier = 0.0f;
	float fSpeedMultiplier = 0.0f;
	XMFLOAT2 f2Offset {};
};

// In WaterLayout::pfWaterNormalScales order. Speed multipliers stay in tenths, so a modulo-10 wrap of the band's scroll
// is a whole UV shift.
constexpr WaterNormalOctave kpWaterNormalOctaves[] =
{
	{.fSizeMultiplier = 0.2f, .fSpeedMultiplier = 1.1f, .f2Offset = {0.1f, 0.2f}},
	{.fSizeMultiplier = 1.1f, .fSpeedMultiplier = 1.2f, .f2Offset = {0.2f, 0.3f}},
	{.fSizeMultiplier = 2.5f, .fSpeedMultiplier = 1.3f, .f2Offset = {0.3f, 0.4f}},
	{.fSizeMultiplier = 0.3f, .fSpeedMultiplier = 1.4f, .f2Offset = {0.4f, 0.5f}},
	{.fSizeMultiplier = 1.2f, .fSpeedMultiplier = 1.5f, .f2Offset = {0.6f, 0.7f}},
	{.fSizeMultiplier = 3.0f, .fSpeedMultiplier = 1.6f, .f2Offset = {0.8f, 0.9f}},
	{.fSizeMultiplier = 0.4f, .fSpeedMultiplier = 1.7f, .f2Offset = {1.0f, 1.1f}},
	{.fSizeMultiplier = 1.3f, .fSpeedMultiplier = 1.8f, .f2Offset = {1.2f, 1.3f}},
	{.fSizeMultiplier = 3.5f, .fSpeedMultiplier = 1.9f, .f2Offset = {1.4f, 1.5f}},
};
static_assert(std::size(kpWaterNormalOctaves) == std::extent_v<decltype(shaders::WaterLayout::pfWaterNormalScales)>);
static_assert(std::size(kpWaterNormalOctaves) == std::extent_v<decltype(shaders::WaterLayout::pf2WaterNormalPhases)>);
constexpr int64_t kiWaterNormalBands = std::extent_v<decltype(shaders::WaterLayout::pWaterNormalPatchLattices)>;
constexpr int64_t kiWaterNormalOctavesPerBand = std::ssize(kpWaterNormalOctaves) / kiWaterNormalBands;

// Reduced-time accumulators require exactly one call per frame.
static void PopulateWaterReducedUv(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime)
{
	XMFLOAT4A f4CameraPosition {};
	XMStoreFloat4A(&f4CameraPosition, engine::gpCamera->mVecPosition);
	rGlobalLayout.water.fWaterOriginX = f4CameraPosition.x;
	rGlobalLayout.water.fWaterOriginY = f4CameraPosition.y;
	gPresentationContinuity.cameraBasisCoordinate = engine::gpCamera->mBasisCoordinate;
	gPresentationContinuity.f2WaterOrigin = {f4CameraPosition.x, f4CameraPosition.y};

	float fSizeBaseOne = gLightingSampledNormalsOneSize.mfCurrent;
	float fSizeBaseTwo = gLightingSampledNormalsTwoSize.mfCurrent;
	float fSizeBaseThree = gLightingSampledNormalsThreeSize.mfCurrent;
	// Camera-height-driven speed lerp — single-sourced fade endpoint shared with LightingUniforms.cpp.
	float fCameraHeightZoomFactor = engine::LerpAtHeight(engine::gpCamera->RenderFraming(), game::kfCameraFramingDefault, engine::CameraBase::kfWaveFadeEndFraming, 0.0f, 1.0f);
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
	// Each time component wraps modulo 10.0, the period the kpWaterNormalOctaves speed multipliers depend on.
	static double sfReducedTimeOneX = 0.0;
	static double sfReducedTimeOneY = 0.0;
	static double sfReducedTimeTwoX = 0.0;
	static double sfReducedTimeTwoY = 0.0;
	static double sfReducedTimeThreeX = 0.0;
	static double sfReducedTimeThreeY = 0.0;
	HighWaterClockStep clockStep = AdvanceHighWaterClock(sbNormalScrollClockInitialized, sNormalScrollHighWaterElapsedTime, elapsedTime);
	double fPreciseDeltaTime = clockStep.fDeltaSeconds;
	auto IntegrateScroll = [&](double fSizeBase, double fSpeed, float fRotation, float fSpeedDirection, double& rfReducedTimeX, double& rfReducedTimeY)
	{
		if (gbGraphicsPinned)
		{
			rfReducedTimeX = 0.0;
			rfReducedTimeY = 0.0;
			return;
		}

		double fDelta = fSizeBase * fSpeed * fPreciseDeltaTime;
		double fScrollGamma = static_cast<double>(fSpeedDirection) - static_cast<double>(fRotation);
		double fScrollCosine = std::cos(fScrollGamma);
		double fScrollSine = std::sin(fScrollGamma);
		rfReducedTimeX = std::fmod(rfReducedTimeX + fDelta * (fScrollCosine - fScrollSine), 10.0);
		rfReducedTimeY = std::fmod(rfReducedTimeY + fDelta * (fScrollCosine + fScrollSine), 10.0);
	};
	IntegrateScroll(fSizeBaseOne, fSpeedOne, fRotationOne, fSpeedDirectionOne, sfReducedTimeOneX, sfReducedTimeOneY);
	IntegrateScroll(fSizeBaseTwo, fSpeedTwo, fRotationTwo, fSpeedDirectionTwo, sfReducedTimeTwoX, sfReducedTimeTwoY);
	IntegrateScroll(fSizeBaseThree, fSpeedThree, fRotationThree, fSpeedDirectionThree, sfReducedTimeThreeX, sfReducedTimeThreeY);
	double fCosineOne = static_cast<double>(std::cos(fRotationOne));
	double fSineOne = static_cast<double>(std::sin(fRotationOne));
	double fCosineTwo = static_cast<double>(std::cos(fRotationTwo));
	double fSineTwo = static_cast<double>(std::sin(fRotationTwo));
	double fCosineThree = static_cast<double>(std::cos(fRotationThree));
	double fSineThree = static_cast<double>(std::sin(fRotationThree));

	if (!sbBeachClockAdvancedThisFrame)
	{
		AdvanceWaterBeachTime(elapsedTime);
	}
	sbBeachClockAdvancedThisFrame = false;
	AdvanceWaterFftTime(elapsedTime);
	rGlobalLayout.water.f4WaterBeachWavePhases = {static_cast<float>(spfBeachWavePhases[0]), static_cast<float>(spfBeachWavePhases[1]), static_cast<float>(spfBeachWavePhases[2]), static_cast<float>(spfBeachWavePhases[3])};
	rGlobalLayout.water.fWaterBeachSetPhase = static_cast<float>(sfBeachSetPhase);
	rGlobalLayout.water.f4WaterNormalRotationOne = {static_cast<float>(fCosineOne), -static_cast<float>(fSineOne), static_cast<float>(fSineOne), static_cast<float>(fCosineOne)};
	rGlobalLayout.water.f4WaterNormalRotationTwo = {static_cast<float>(fCosineTwo), -static_cast<float>(fSineTwo), static_cast<float>(fSineTwo), static_cast<float>(fCosineTwo)};
	rGlobalLayout.water.f4WaterNormalRotationThree = {static_cast<float>(fCosineThree), -static_cast<float>(fSineThree), static_cast<float>(fSineThree), static_cast<float>(fCosineThree)};
	// Phase must follow the camera across a cell change, so the reductions below run on the absolute camera position,
	// reconstructed as a double from the camera cell and the camera's local position. This is client-only CPU work:
	// fWaterOriginX/Y above stays in the rebased frame the shaders add it back to.
	auto [fCellX, fCellY] = CellCenterOffsetDouble(kOriginCoordinate, engine::gpCamera->mBasisCoordinate);
	double fCameraX = fCellX + static_cast<double>(f4CameraPosition.x);
	double fCameraY = fCellY + static_cast<double>(f4CameraPosition.y);

	// Rotate cameraXY by R(-theta) before reduction: each octave then reduces by 1 in texture UV, and shader fract() absorbs that whole shift.
	// Rotating an already-reduced origin gives nonintegral wrap shifts except at multiples of pi/2, causing normal-pattern jumps at each wrap.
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

	// Each normal octave reduces its origin with its own scale.
	double pfSizeBases[kiWaterNormalBands] = {fSizeBaseOne, fSizeBaseTwo, fSizeBaseThree};
	double pfRotatedCameras[kiWaterNormalBands][2] = {{fRotatedCameraXOne, fRotatedCameraYOne}, {fRotatedCameraXTwo, fRotatedCameraYTwo}, {fRotatedCameraXThree, fRotatedCameraYThree}};
	double pfReducedTimes[kiWaterNormalBands][2] = {{sfReducedTimeOneX, sfReducedTimeOneY}, {sfReducedTimeTwoX, sfReducedTimeTwoY}, {sfReducedTimeThreeX, sfReducedTimeThreeY}};
	for (int64_t i = 0; i < std::ssize(kpWaterNormalOctaves); ++i)
	{
		const WaterNormalOctave& rOctave = kpWaterNormalOctaves[i];
		int64_t iBand = i / kiWaterNormalOctavesPerBand;
		float fPublishedScale = static_cast<float>(static_cast<double>(rOctave.fSizeMultiplier) * pfSizeBases[iBand]);
		auto ReducePhase = [&](double fRotatedCamera, float fOffset, double fReducedTime)
		{
			double fOrigin = static_cast<double>(ReduceWaterOrigin(fPublishedScale, fRotatedCamera, 1.0));
			return static_cast<float>(std::fmod(fOrigin + static_cast<double>(fOffset) + static_cast<double>(rOctave.fSpeedMultiplier) * fReducedTime, 1.0));
		};
		XMFLOAT2 f2Phase {ReducePhase(pfRotatedCameras[iBand][0], rOctave.f2Offset.x, pfReducedTimes[iBand][0]), ReducePhase(pfRotatedCameras[iBand][1], rOctave.f2Offset.y, pfReducedTimes[iBand][1])};
		rGlobalLayout.water.pfWaterNormalScales[i] = fPublishedScale;
		rGlobalLayout.water.pf2WaterNormalPhases[i].x = f2Phase.x;
		rGlobalLayout.water.pf2WaterNormalPhases[i].y = f2Phase.y;
		gPresentationContinuity.pfNormalScales[i] = fPublishedScale;
		gPresentationContinuity.pf2NormalPhases[i] = f2Phase;
	}

	// Each color noise octave's own frequency reduces its origin, so a wrap is a whole UV shift for any slider value.
	double fNoiseFrequencyOne = static_cast<double>(gWaterColorNoiseMultiplierOne.mfCurrent) * gWaterColorNoiseFrequency.mfCurrent;
	double fNoiseFrequencyTwo = static_cast<double>(gWaterColorNoiseMultiplierTwo.mfCurrent) * gWaterColorNoiseFrequency.mfCurrent;
	auto PublishNoiseOctave = [&](int64_t iOctave, double fFrequency, float& rfFrequency, shaders::vec2& rf2ReducedOrigin)
	{
		float fPublishedFrequency = static_cast<float>(fFrequency);
		XMFLOAT2 f2ReducedOrigin {ReduceWaterOrigin(fPublishedFrequency, fCameraX, 1.0), ReduceWaterOrigin(fPublishedFrequency, fCameraY, 1.0)};
		rfFrequency = fPublishedFrequency;
		rf2ReducedOrigin.x = f2ReducedOrigin.x;
		rf2ReducedOrigin.y = f2ReducedOrigin.y;
		gPresentationContinuity.pf2ReducedNoiseOrigins[iOctave] = f2ReducedOrigin;
		gPresentationContinuity.pfNoiseFrequencies[iOctave] = fPublishedFrequency;
	};
	PublishNoiseOctave(0, fNoiseFrequencyOne, rGlobalLayout.water.fWaterColorNoiseFrequencyOne, rGlobalLayout.water.f2WaterColorNoiseReducedOriginOne);
	PublishNoiseOctave(1, fNoiseFrequencyTwo, rGlobalLayout.water.fWaterColorNoiseFrequencyTwo, rGlobalLayout.water.f2WaterColorNoiseReducedOriginTwo);

	// Reduce each axial cell basis term independently modulo kiWaterBeachNoiseWrapPeriod in double precision and
	// split into integer base + fractional offset so distant camera-cell crossings stay continuous without float32 ULP jumps.
	double fBeachNoiseFrequency = static_cast<double>(gWaterBeachNoiseFrequency.mfCurrent);
	double fBeachWrapPeriod = static_cast<double>(shaders::kiWaterBeachNoiseWrapPeriod);
	auto WrapBeachLattice = [&](double fValue)
	{
		double fWrapped = std::fmod(fValue, fBeachWrapPeriod);
		return fWrapped < 0.0 ? fWrapped + fBeachWrapPeriod : fWrapped;
	};
	int64_t iCameraQ = static_cast<int64_t>(engine::gpCamera->mBasisCoordinate.iQ);
	int64_t iCameraR = static_cast<int64_t>(engine::gpCamera->mBasisCoordinate.iR);
	double fBeachOriginX = WrapBeachLattice(WrapBeachLattice(static_cast<double>(iCameraQ) * static_cast<double>(kCellDirections.f2BasisQ.x) * fBeachNoiseFrequency) + WrapBeachLattice(static_cast<double>(iCameraR) * static_cast<double>(kCellDirections.f2BasisR.x) * fBeachNoiseFrequency));
	double fBeachOriginY = WrapBeachLattice(WrapBeachLattice(static_cast<double>(iCameraQ) * static_cast<double>(kCellDirections.f2BasisQ.y) * fBeachNoiseFrequency) + WrapBeachLattice(static_cast<double>(iCameraR) * static_cast<double>(kCellDirections.f2BasisR.y) * fBeachNoiseFrequency));
	auto SplitBeachOrigin = [&](double fOrigin, int32_t& riBase, float& rfFraction)
	{
		double fFloor = std::floor(fOrigin);
		riBase = static_cast<int32_t>(fFloor) & (shaders::kiWaterBeachNoiseWrapPeriod - 1);
		rfFraction = static_cast<float>(fOrigin - fFloor);
		if (rfFraction >= 1.0f)
		{
			rfFraction = 0.0f;
			riBase = (riBase + 1) & (shaders::kiWaterBeachNoiseWrapPeriod - 1);
		}
	};
	int32_t piBeachNoiseOriginBase[2] {};
	XMFLOAT2 f2BeachNoiseOriginFraction {};
	SplitBeachOrigin(fBeachOriginX, piBeachNoiseOriginBase[0], f2BeachNoiseOriginFraction.x);
	SplitBeachOrigin(fBeachOriginY, piBeachNoiseOriginBase[1], f2BeachNoiseOriginFraction.y);
	rGlobalLayout.water.piWaterBeachNoiseOriginBase[0] = piBeachNoiseOriginBase[0];
	rGlobalLayout.water.piWaterBeachNoiseOriginBase[1] = piBeachNoiseOriginBase[1];
	rGlobalLayout.water.f2WaterBeachNoiseOriginFraction.x = f2BeachNoiseOriginFraction.x;
	rGlobalLayout.water.f2WaterBeachNoiseOriginFraction.y = f2BeachNoiseOriginFraction.y;
	rGlobalLayout.water.fWaterBeachNoiseFrequency = gWaterBeachNoiseFrequency.mfCurrent;
	gPresentationContinuity.beach =
	{
		.fSetPhase = sfBeachSetPhase,
		.fHighWaterSeconds = sBeachHighWaterElapsedTime.count(),
		.fLastDeltaSeconds = sfBeachLastDeltaSeconds,
		.bRewound = sbBeachRewound,
		.fSetRate = static_cast<double>(gWaterBeachSetSpeed.mfCurrent),
		.piNoiseOriginBase = {piBeachNoiseOriginBase[0], piBeachNoiseOriginBase[1]},
		.f2NoiseOriginFraction = f2BeachNoiseOriginFraction,
		.f2ReducedNoiseOrigin = {static_cast<float>(fBeachOriginX), static_cast<float>(fBeachOriginY)},
		.fNoiseFrequency = gWaterBeachNoiseFrequency.mfCurrent,
		.iNoiseWrapPeriod = shaders::kiWaterBeachNoiseWrapPeriod,
	};
	for (int64_t i = 0; i < std::ssize(spfBeachWavePhases); ++i)
	{
		gPresentationContinuity.beach.pfWavePhases[i] = spfBeachWavePhases[i];
		gPresentationContinuity.beach.pfWaveRates[i] = kpfBeachWaveRateRatios[i] * static_cast<double>(gWaterBeachWaveSpeed.mfCurrent);
	}

	// One patch lattice per blended texture read, at that read's own frequency; each read's seed is its position in this
	// order. Only each normal band's octave One read is blended.
	bool bBreakRepetition = gBreakRepetition.Get<bool>();
	rGlobalLayout.water.fWaterNormalPatchBlendOne = bBreakRepetition && gWaterNormalPatchBlendOneEnabled.Get<bool>() ? gWaterNormalPatchBlendOne.mfCurrent : 0.0f;
	rGlobalLayout.water.fWaterNormalPatchBlendTwo = bBreakRepetition && gWaterNormalPatchBlendTwoEnabled.Get<bool>() ? gWaterNormalPatchBlendTwo.mfCurrent : 0.0f;
	rGlobalLayout.water.fWaterNormalPatchBlendThree = bBreakRepetition && gWaterNormalPatchBlendThreeEnabled.Get<bool>() ? gWaterNormalPatchBlendThree.mfCurrent : 0.0f;
	rGlobalLayout.water.fWaterColorNoisePatchBlend = bBreakRepetition && gWaterColorNoisePatchBlendEnabled.Get<bool>() ? gWaterColorNoisePatchBlend.mfCurrent : 0.0f;
	rGlobalLayout.water.iWaterNormalExtraSamplePatchBlend = bBreakRepetition && gWaterNormalExtraSamplePatchBlendEnabled.Get<bool>() ? 1 : 0;
	uint32_t uiSeed = 0;
	for (int64_t i = 0; i < kiWaterNormalBands; ++i)
	{
		gPresentationContinuity.pWaterNormalLattices[i] = PopulatePatchLattice(rGlobalLayout.water.pWaterNormalPatchLattices[i], static_cast<double>(kpWaterNormalOctaves[i * kiWaterNormalOctavesPerBand].fSizeMultiplier) * pfSizeBases[i], uiSeed++);
	}
	gPresentationContinuity.pWaterColorNoiseLattices[0] = PopulatePatchLattice(rGlobalLayout.water.pWaterColorNoisePatchLattices[0], fNoiseFrequencyOne, uiSeed++);
	gPresentationContinuity.pWaterColorNoiseLattices[1] = PopulatePatchLattice(rGlobalLayout.water.pWaterColorNoisePatchLattices[1], fNoiseFrequencyTwo, uiSeed++);
	bool bFoamVisible = gWaterFoamEnabled.Get<bool>() && !gbGraphicsPinned;
	rGlobalLayout.water.fWaterFoamTextureStrength = bFoamVisible ? gWaterFoamTextureStrength.mfCurrent : 0.0f;
	if (WaterFoamActive())
	{
		auto ReduceFoamOrigin = [&](float fTileSize, shaders::vec2& rf2ReducedOrigin)
		{
			float fInverseTileSize = static_cast<float>(1.0 / static_cast<double>(fTileSize));
			rf2ReducedOrigin.x = ReduceWaterOrigin(fInverseTileSize, fCameraX, 2.0);
			rf2ReducedOrigin.y = ReduceWaterOrigin(fInverseTileSize, fCameraY, 2.0);
			return fInverseTileSize;
		};

		float fTextureInverseTileSize = ReduceFoamOrigin(gWaterFoamTextureTileSize.mfCurrent, rGlobalLayout.water.f2WaterFoamReducedTextureOrigin);
		rGlobalLayout.water.fWaterFoamTextureInverseTileSize = fTextureInverseTileSize;
		rGlobalLayout.water.fWaterFoamEdgeSoftness = gWaterFoamEdgeSoftness.mfCurrent;
		rGlobalLayout.water.fWaterFoamErosionCurve = gWaterFoamErosionCurve.mfCurrent;
		rGlobalLayout.water.fWaterFoamDistanceSoften = gWaterFoamDistanceSoften.mfCurrent;
		float fBreakupInverseTileSize = ReduceFoamOrigin(gWaterFoamBreakupTileSize.mfCurrent, rGlobalLayout.water.f2WaterFoamBreakupReducedTextureOrigin);
		rGlobalLayout.water.fWaterFoamBreakupInverseTileSize = fBreakupInverseTileSize;
		rGlobalLayout.water.fWaterFoamBreakupAmount = gWaterFoamBreakupAmount.mfCurrent;

		bool bTexturePatchBlendEnabled = bBreakRepetition && gWaterFoamTexturePatchBlendEnabled.Get<bool>();
		bool bBreakupPatchBlendEnabled = bBreakRepetition && gWaterFoamBreakupPatchBlendEnabled.Get<bool>();
		rGlobalLayout.water.fWaterFoamTexturePatchBlend = bTexturePatchBlendEnabled ? gWaterFoamTexturePatchBlend.mfCurrent : 0.0f;
		rGlobalLayout.water.fWaterFoamBreakupPatchBlend = bBreakupPatchBlendEnabled ? gWaterFoamBreakupPatchBlend.mfCurrent : 0.0f;
		gPresentationContinuity.waterFoamTextureLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamTexturePatchLattice, static_cast<double>(fTextureInverseTileSize), uiSeed++);
		gPresentationContinuity.waterFoamBreakupLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamBreakupPatchLattice, static_cast<double>(fBreakupInverseTileSize), uiSeed++);
	}
	++gPresentationContinuity.iPublishedFrames;
}

// Each wave's k*A is Slope / sqrt(count), so Choppiness 1 sets the band's RMS of the summed Q*k*A terms to 0.4, below
// the fold limit of 1. Amplitude publishes Slope only as the shader's band gate.
constexpr float kfSteepnessPerChoppiness = std::numbers::sqrt2_v<float> / 2.5f;
constexpr float kfBeachOffshoreFadeMinimumWidthMeters = 1.0f;
// Smoothstep 2D value noise has gradient magnitude <= 1.5 * sqrt(2) * fNoiseFreq.
constexpr float kfBeachNoiseMaxGradientFactor = 1.5f * std::numbers::sqrt2_v<float>;
constexpr float kfBeachBorderSlideSteepnessCap = 0.65f;

BeachShoalingBounds ComputeBeachShoalingBounds()
{
	float fWavelengthOffshore = gWaterBeachWavelengthOffshore.mfCurrent;
	float fWavelengthNearshore = std::min(gWaterBeachWavelengthNearshore.mfCurrent, fWavelengthOffshore);
	float fWavenumberOffshore = XM_2PI / fWavelengthOffshore;
	float fWavenumberNearshore = XM_2PI / fWavelengthNearshore;
	float fWavenumberDelta = fWavenumberNearshore - fWavenumberOffshore;
	float fShoalDecay = gWaterBeachShoalDecay.mfCurrent;
	// Over the active shader domain 0 <= s < kfShoreSdfMaxMeters, k(s) attains its infimum at s = kfShoreSdfMaxMeters.
	float fMinWavenumber = fWavenumberOffshore + fWavenumberDelta * std::exp(-common::kfShoreSdfMaxMeters / fShoalDecay);
	float fMaxNoiseGradient = kfBeachNoiseMaxGradientFactor * gWaterBeachNoiseFrequency.mfCurrent;
	float fJitterAmplitude = gWaterBeachPhaseJitter.mfCurrent;
	float fJitterMaxWavenumber = fJitterAmplitude * fMaxNoiseGradient;
	// The longest component (the smallest wavenumber ratio) gates beach activity, so shorter components alias out first.
	float fMaxEffectiveWavelength = XM_2PI / (shaders::kfWaterBeachWavenumberRatioFour * fMinWavenumber + fJitterMaxWavenumber);
	return
	{
		.fWavenumberOffshore = fWavenumberOffshore,
		.fWavenumberDelta = fWavenumberDelta,
		.fShoalDecay = fShoalDecay,
		.fJitterAmplitude = fJitterAmplitude,
		.fJitterMaxWavenumber = fJitterMaxWavenumber,
		.fMaxEffectiveWavelength = fMaxEffectiveWavelength,
	};
}

float ComputeGerstnerBandSteepness(float fSlope, float fChoppiness)
{
	return fSlope > 0.0f ? fChoppiness * kfSteepnessPerChoppiness / fSlope : 0.0f;
}

void PopulateWaterParameters(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent, std::chrono::duration<double> elapsedTime)
{
	rGlobalLayout.water.fWaterTerrainHeightInverse = 1.0f / gWaterTerrainHeight.mfCurrent;
	rGlobalLayout.water.fWaterTerrainFadeInverse = 1.0f / gWaterTerrainFade.mfCurrent;

	rGlobalLayout.water.fWaterDepthLookupTableFeather = gWaterDepthLookupTableFeather.mfCurrent;
	rGlobalLayout.water.fWaterDepthColorFeather = gWaterDepthColorFeather.mfCurrent;
	rGlobalLayout.water.fWaterDepthColorFloor = gWaterDepthColorFloor.mfCurrent;
	rGlobalLayout.water.fWaterUnderseaCompressionInverse = 1.0f / gWaterUnderseaCompression.mfCurrent; // TerrainElevation.frag undersea depth-curve exponent
	rGlobalLayout.water.fWaterDepthReflectionFeatherInverse = 1.0f / std::max(fDayPercent * gWaterDepthReflectionFeather.mfCurrent, shaders::kfEpsilon); // Floor at kfEpsilon so fDayPercent == 0 stays finite and shoreline 0 elevation cannot produce NaN

	PopulateWaterSunsetFade(rGlobalLayout, fSunAngle);

	rGlobalLayout.water.fWaterFresnel = std::pow(fDayPercent, 0.5f) * gWaterFresnel.mfCurrent;
	rGlobalLayout.water.fWaterColorBottom = gWaterColorBottom.mfCurrent;
	rGlobalLayout.water.fWaterColorHeightInverse = 1.0f / gWaterColorHeight.mfCurrent;
	rGlobalLayout.water.fWaterColorNoiseWeightOne = gWaterColorNoiseWeightOne.mfCurrent * gWaterColorNoiseAmount.mfCurrent;
	rGlobalLayout.water.fWaterColorNoiseWeightTwo = gWaterColorNoiseWeightTwo.mfCurrent * gWaterColorNoiseAmount.mfCurrent;

	rGlobalLayout.water.fWaterDirectional = std::pow(1.0f - fDayPercent, 2.0f);

	float fBreakStart = gWaterBreakStartDepth.mfCurrent;
	float fBreakEnd = gWaterBreakEndDepth.mfCurrent;
	float fEffectiveBreakStart = std::min(fBreakStart, fBreakEnd);
	float fBreakRange = fBreakEnd - fEffectiveBreakStart;
	float fBreakBlendInverseRange = fBreakRange > 0.0f ? 1.0f / fBreakRange : 0.0f;
	float fMediumShoreWidth = gWaterMediumShoreSoftness.mfCurrent;
	rGlobalLayout.water.fWaterBreakEndDepthInverse = 1.0f / fBreakEnd;
	rGlobalLayout.water.fWaterBreakBlendStart = fEffectiveBreakStart;
	rGlobalLayout.water.fWaterBreakBlendInverseRange = fBreakBlendInverseRange;
	rGlobalLayout.water.fWaterBreakBlendCurve = gWaterBreakBlendCurve.mfCurrent;
	rGlobalLayout.water.fWaterMediumShoreFadeInverseWidth = fMediumShoreWidth > 0.0f ? 1.0f / fMediumShoreWidth : 0.0f;
	float fLowSlope = gWaterLowSlope.mfCurrent;
	rGlobalLayout.water.fWaterLowSteepness = ComputeGerstnerBandSteepness(fLowSlope, gWaterLowChoppiness.mfCurrent);
	rGlobalLayout.water.fWaterWaveNormalBlend = gWaterWaveNormalBlend.mfCurrent;
	rGlobalLayout.water.fWaterLowAmplitude = fLowSlope;

	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	VkExtent3D vkElevationExtent = gpTextureManager->mRenderTargetTextures.mTerrainElevationTexture.mInfo.vkExtent3D;
	float fVisibleWidth = rf4VisibleArea.z - rf4VisibleArea.x;
	float fVisibleHeight = rf4VisibleArea.y - rf4VisibleArea.w;
	float fElevationTexelX = fVisibleWidth / static_cast<float>(vkElevationExtent.width);
	float fElevationTexelY = fVisibleHeight / static_cast<float>(vkElevationExtent.height);
	BeachShoalingBounds beachBounds = ComputeBeachShoalingBounds();
	rGlobalLayout.water.iWaterBeachEnabled = gWaterDisableBeachWaves.Get<bool>() ? 0 : 1;
	rGlobalLayout.water.fWaterBeachShoreSdfMax = common::kfShoreSdfMaxMeters;
	rGlobalLayout.water.fWaterBeachShoreSdfMaxInverse = 1.0f / common::kfShoreSdfMaxMeters;
	rGlobalLayout.water.fWaterBeachCropFadeStart = common::kfShoreDistanceEdgeTaperMeters;
	rGlobalLayout.water.f2TerrainElevationHalfInverseTexelMeters.x = 0.5f / fElevationTexelX;
	rGlobalLayout.water.f2TerrainElevationHalfInverseTexelMeters.y = 0.5f / fElevationTexelY;
	rGlobalLayout.water.f2TerrainElevationInverseTexelMetersSquared.x = 1.0f / (fElevationTexelX * fElevationTexelX);
	rGlobalLayout.water.f2TerrainElevationInverseTexelMetersSquared.y = 1.0f / (fElevationTexelY * fElevationTexelY);
	rGlobalLayout.water.fWaterBeachJitterAmplitude = beachBounds.fJitterAmplitude;
	rGlobalLayout.water.fWaterBeachJitterMaxWavenumber = beachBounds.fJitterMaxWavenumber;
	rGlobalLayout.water.fWaterBeachWaveAmplitude = gWaterBeachWaveAmplitude.mfCurrent;
	float fOffshoreEnd = gWaterBeachOffshoreFadeEnd.mfCurrent;
	float fOffshoreRange = std::max(fOffshoreEnd - gWaterBeachOffshoreFadeStart.mfCurrent, kfBeachOffshoreFadeMinimumWidthMeters);
	rGlobalLayout.water.fWaterBeachOffshoreFadeEnd = fOffshoreEnd;
	rGlobalLayout.water.fWaterBeachOffshoreFadeInverseRange = 1.0f / fOffshoreRange;
	rGlobalLayout.water.fWaterBeachReefBoost = gWaterBeachReefBoost.mfCurrent;
	rGlobalLayout.water.fWaterBeachWavenumberOffshore = beachBounds.fWavenumberOffshore;
	rGlobalLayout.water.fWaterBeachWavenumberDelta = beachBounds.fWavenumberDelta;
	rGlobalLayout.water.fWaterBeachShoalDecayInverse = 1.0f / beachBounds.fShoalDecay;
	rGlobalLayout.water.fWaterBeachPhaseIntegralDecayScale = beachBounds.fWavenumberDelta * beachBounds.fShoalDecay;
	rGlobalLayout.water.fWaterBeachSteepness = gWaterBeachSteepness.mfCurrent;
	// Above kfBeachBorderSlideSteepnessCap the border slide slope holds at 1 - cap so it stays positive. Steepness
	// bounds only the phase-gradient part of the slide's slope, so at no steepness does the border slide rule out
	// a fold.
	float fBorderSlideSlope = 1.0f - std::min(gWaterBeachSteepness.mfCurrent, kfBeachBorderSlideSteepnessCap);
	rGlobalLayout.water.f2WaterBeachBorderSlidePerUv.x = fBorderSlideSlope * fVisibleWidth;
	rGlobalLayout.water.f2WaterBeachBorderSlidePerUv.y = fBorderSlideSlope * fVisibleHeight;
	rGlobalLayout.water.fWaterBeachCrestSharpness = gWaterBeachCrestSharpness.mfCurrent;
	rGlobalLayout.water.fWaterBeachBreakerOffshoreEndInverse = 1.0f / gWaterBeachBreakerOffshoreEnd.mfCurrent;
	float fSurfFoamFadeStart = gWaterBeachSurfFoamFadeStart.mfCurrent;
	float fSurfFoamFadeEnd = gWaterBeachSurfFoamFadeEnd.mfCurrent;
	float fSurfFoamFade = std::clamp((fSurfFoamFadeEnd - engine::gpCamera->RenderFraming()) / std::max(fSurfFoamFadeEnd - fSurfFoamFadeStart, 1.0e-3f), 0.0f, 1.0f);
	rGlobalLayout.water.fWaterBeachSurfFoamEmission = gWaterBeachSurfFoamEmission.mfCurrent * fSurfFoamFade;

	PopulateWaterFoam(rGlobalLayout, elapsedTime);
	PopulateWaterReducedUv(rGlobalLayout, elapsedTime);
}

} // namespace engine

#endif // defined(BT_CLIENT)
