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
	rGlobalLayout.water.fWaterDepthLookupTableSunsetFade = gWaterDepthLookupTableSunsetFadeIntensity.mfCurrent * std::pow(fSunsetFade, gWaterDepthLookupTableSunsetFadePower.mfCurrent);
}

bool WaterFoamActive()
{
	return gWaterFoamSystemEnabled.Get<bool>() && gWaterLevel.Get<int64_t>() > static_cast<int64_t>(GraphicsQualityLevel::kLow);
}

static float ComputeWaterFoamAltitudeBlend(float fCameraFraming)
{
	return engine::LerpAtHeight(fCameraFraming, gWaterFoamAltitudeBlendStart.mfCurrent, gWaterFoamAltitudeBlendEnd.mfCurrent, 0.0f, 1.0f);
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

// Reduced-time accumulators require exactly one call per frame.
static void PopulateWaterReducedUv(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime)
{
	XMFLOAT4A f4CameraPosition {};
	XMStoreFloat4A(&f4CameraPosition, engine::gpCamera->mVecPosition);
	rGlobalLayout.water.fWaterOriginX = f4CameraPosition.x;
	rGlobalLayout.water.fWaterOriginY = f4CameraPosition.y;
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
	HighWaterClockStep clockStep = AdvanceHighWaterClock(sbNormalScrollClockInitialized, sNormalScrollHighWaterElapsedTime, elapsedTime);
	double fPreciseDeltaTime = clockStep.fDeltaSeconds;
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

	if (!sbBeachClockAdvancedThisFrame)
	{
		AdvanceWaterBeachTime(elapsedTime);
	}
	sbBeachClockAdvancedThisFrame = false;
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
	rGlobalLayout.water.fWaterReducedNormalOriginX = static_cast<float>(std::fmod(fSizeBaseOne * fRotatedCameraXOne, 10.0));
	rGlobalLayout.water.fWaterReducedNormalOriginY = static_cast<float>(std::fmod(fSizeBaseOne * fRotatedCameraYOne, 10.0));
	rGlobalLayout.water.fWaterReducedNormalTimeX = static_cast<float>(sfReducedTimeOneX);
	rGlobalLayout.water.fWaterReducedNormalTimeY = static_cast<float>(sfReducedTimeOneY);
	rGlobalLayout.water.fWaterReducedNormalOriginTwoX = static_cast<float>(std::fmod(fSizeBaseTwo * fRotatedCameraXTwo, 10.0));
	rGlobalLayout.water.fWaterReducedNormalOriginTwoY = static_cast<float>(std::fmod(fSizeBaseTwo * fRotatedCameraYTwo, 10.0));
	rGlobalLayout.water.fWaterReducedNormalTimeTwoX = static_cast<float>(sfReducedTimeTwoX);
	rGlobalLayout.water.fWaterReducedNormalTimeTwoY = static_cast<float>(sfReducedTimeTwoY);
	rGlobalLayout.water.fWaterReducedNormalOriginThreeX = static_cast<float>(std::fmod(fSizeBaseThree * fRotatedCameraXThree, 10.0));
	rGlobalLayout.water.fWaterReducedNormalOriginThreeY = static_cast<float>(std::fmod(fSizeBaseThree * fRotatedCameraYThree, 10.0));
	rGlobalLayout.water.fWaterReducedNormalTimeThreeX = static_cast<float>(sfReducedTimeThreeX);
	rGlobalLayout.water.fWaterReducedNormalTimeThreeY = static_cast<float>(sfReducedTimeThreeY);

	// Modulo 10.0 requires noise and normal-map octave multipliers in tenths for seamless fract() wraps.
	double fNoiseFrequency = static_cast<double>(gWaterColorNoiseFrequency.mfCurrent);
	XMFLOAT2 f2ReducedNoiseOrigin {static_cast<float>(std::fmod(fNoiseFrequency * fCameraX, 10.0)), static_cast<float>(std::fmod(fNoiseFrequency * fCameraY, 10.0))};
	rGlobalLayout.fWaterReducedNoiseOriginX = f2ReducedNoiseOrigin.x;
	rGlobalLayout.fWaterReducedNoiseOriginY = f2ReducedNoiseOrigin.y;
	gPresentationContinuity.f2ReducedNoiseOrigin = f2ReducedNoiseOrigin;
	gPresentationContinuity.fNoiseFrequency = static_cast<float>(fNoiseFrequency);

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
	static constexpr float kpfNormalSizeMultipliers[] = {shaders::kfWaterNormalOneOctaveOneSizeMultiplier, shaders::kfWaterNormalTwoOctaveOneSizeMultiplier, shaders::kfWaterNormalThreeOctaveOneSizeMultiplier};
	static_assert(std::size(kpfNormalSizeMultipliers) == std::extent_v<decltype(shaders::WaterLayout::pWaterNormalPatchLattices)>);
	double pfSizeBases[] = {fSizeBaseOne, fSizeBaseTwo, fSizeBaseThree};
	uint32_t uiSeed = 0;
	for (int64_t i = 0; i < std::ssize(kpfNormalSizeMultipliers); ++i)
	{
		gPresentationContinuity.pWaterNormalLattices[i] = PopulatePatchLattice(rGlobalLayout.water.pWaterNormalPatchLattices[i], static_cast<double>(kpfNormalSizeMultipliers[i]) * pfSizeBases[i], uiSeed++);
	}
	gPresentationContinuity.pWaterColorNoiseLattices[0] = PopulatePatchLattice(rGlobalLayout.water.pWaterColorNoisePatchLattices[0], static_cast<double>(gWaterColorNoiseMultiplierOne.mfCurrent) * fNoiseFrequency, uiSeed++);
	gPresentationContinuity.pWaterColorNoiseLattices[1] = PopulatePatchLattice(rGlobalLayout.water.pWaterColorNoisePatchLattices[1], static_cast<double>(gWaterColorNoiseMultiplierTwo.mfCurrent) * fNoiseFrequency, uiSeed++);
	float fFoamAltitudeBlend = ComputeWaterFoamAltitudeBlend(engine::gpCamera->RenderFraming());
	rGlobalLayout.water.fWaterFoamAltitudeBlend = fFoamAltitudeBlend;
	bool bFoamVisible = gWaterFoamEnabled.Get<bool>() && !gbGraphicsPinned;
	float fLowFoamTextureStrength = bFoamVisible ? gWaterFoamLowTextureStrength.mfCurrent : 0.0f;
	float fHighFoamTextureStrength = bFoamVisible ? gWaterFoamHighTextureStrength.mfCurrent : 0.0f;
	rGlobalLayout.water.fWaterFoamTextureStrength = bFoamVisible ? std::lerp(fLowFoamTextureStrength, fHighFoamTextureStrength, fFoamAltitudeBlend) : 0.0f;
	if (WaterFoamActive())
	{
		auto ReduceFoamOrigin = [&](float fTileSize, shaders::vec2& rf2ReducedOrigin)
		{
			float fInverseTileSize = static_cast<float>(1.0 / static_cast<double>(fTileSize));
			rf2ReducedOrigin.x = static_cast<float>(std::fmod(static_cast<double>(fInverseTileSize) * fCameraX, 2.0));
			rf2ReducedOrigin.y = static_cast<float>(std::fmod(static_cast<double>(fInverseTileSize) * fCameraY, 2.0));
			return fInverseTileSize;
		};
		float fStreakStrength = gWaterFoamHighStreakStrength.mfCurrent;
		float fStreakStretch = gWaterFoamHighStreakStretch.mfCurrent;
		double fStreakCosine = 1.0;
		double fStreakSine = 0.0;
		if (fStreakStrength > 0.0f)
		{
			float fWindDegrees = std::fmod(gWaterMediumWindDirectionDegrees.mfCurrent, 360.0f);
			float fWindRadians = XMConvertToRadians(fWindDegrees);
			fStreakCosine = static_cast<double>(std::cos(fWindRadians));
			fStreakSine = static_cast<double>(std::sin(fWindRadians));
		}
		double fEffectiveStreakStretch = static_cast<double>(std::lerp(1.0f, fStreakStretch, fStreakStrength));
		auto PopulateRotatedFoamBasis = [&](double fAlongScale, double fCrossScale, shaders::vec2& rf2RowU, shaders::vec2& rf2RowV, shaders::vec2& rf2ReducedOrigin)
		{
			float fRowUx = static_cast<float>(fStreakCosine * fAlongScale);
			float fRowUy = static_cast<float>(fStreakSine * fAlongScale);
			float fRowVx = static_cast<float>(-fStreakSine * fCrossScale);
			float fRowVy = static_cast<float>(fStreakCosine * fCrossScale);
			rf2RowU.x = fRowUx;
			rf2RowU.y = fRowUy;
			rf2RowV.x = fRowVx;
			rf2RowV.y = fRowVy;
			rf2ReducedOrigin.x = static_cast<float>(std::fmod(static_cast<double>(fRowUx) * fCameraX + static_cast<double>(fRowUy) * fCameraY, 2.0));
			rf2ReducedOrigin.y = static_cast<float>(std::fmod(static_cast<double>(fRowVx) * fCameraX + static_cast<double>(fRowVy) * fCameraY, 2.0));
		};

		float fLowTextureInverseTileSize = ReduceFoamOrigin(gWaterFoamLowTextureTileSize.mfCurrent, rGlobalLayout.water.f2WaterFoamLowReducedTextureOrigin);
		rGlobalLayout.water.fWaterFoamLowTextureInverseTileSize = fLowTextureInverseTileSize;
		rGlobalLayout.water.fWaterFoamLowTextureStrength = fLowFoamTextureStrength;
		rGlobalLayout.water.fWaterFoamLowEdgeSoftness = gWaterFoamLowEdgeSoftness.mfCurrent;
		rGlobalLayout.water.fWaterFoamLowErosionCurve = gWaterFoamLowErosionCurve.mfCurrent;
		rGlobalLayout.water.fWaterFoamLowDistanceSoften = gWaterFoamLowDistanceSoften.mfCurrent;
		float fLowBreakupInverseTileSize = ReduceFoamOrigin(gWaterFoamLowBreakupTileSize.mfCurrent, rGlobalLayout.water.f2WaterFoamLowBreakupReducedTextureOrigin);
		rGlobalLayout.water.fWaterFoamLowBreakupInverseTileSize = fLowBreakupInverseTileSize;
		rGlobalLayout.water.fWaterFoamLowBreakupAmount = gWaterFoamLowBreakupAmount.mfCurrent;
		rGlobalLayout.water.uiWaterFoamLowTextureIndex = static_cast<uint32_t>(gWaterFoamLowTextureIndex.GetIndex());
		rGlobalLayout.water.uiWaterFoamLowBreakupTextureIndex = static_cast<uint32_t>(gWaterFoamLowBreakupTextureIndex.GetIndex());

		double fHighTextureInverseTileSize = 1.0 / static_cast<double>(gWaterFoamHighTextureTileSize.mfCurrent);
		PopulateRotatedFoamBasis(fHighTextureInverseTileSize / fEffectiveStreakStretch, fHighTextureInverseTileSize, rGlobalLayout.water.f2WaterFoamHighTextureUvRowU, rGlobalLayout.water.f2WaterFoamHighTextureUvRowV, rGlobalLayout.water.f2WaterFoamHighReducedTextureOrigin);
		rGlobalLayout.water.fWaterFoamHighTextureStrength = fHighFoamTextureStrength;
		rGlobalLayout.water.fWaterFoamHighEdgeSoftness = gWaterFoamHighEdgeSoftness.mfCurrent;
		rGlobalLayout.water.fWaterFoamHighErosionCurve = gWaterFoamHighErosionCurve.mfCurrent;
		rGlobalLayout.water.fWaterFoamHighDistanceSoften = gWaterFoamHighDistanceSoften.mfCurrent;
		double fHighBreakupInverseTileSize = 1.0 / static_cast<double>(gWaterFoamHighBreakupTileSize.mfCurrent);
		double fHighBreakupCrossStretch = static_cast<double>(std::lerp(1.0f, fStreakStretch, fStreakStrength * gWaterFoamHighStreakBreakup.mfCurrent));
		PopulateRotatedFoamBasis(fHighBreakupInverseTileSize, fHighBreakupInverseTileSize * fHighBreakupCrossStretch, rGlobalLayout.water.f2WaterFoamHighBreakupUvRowU, rGlobalLayout.water.f2WaterFoamHighBreakupUvRowV, rGlobalLayout.water.f2WaterFoamHighBreakupReducedTextureOrigin);
		rGlobalLayout.water.fWaterFoamHighBreakupAmount = gWaterFoamHighBreakupAmount.mfCurrent;
		rGlobalLayout.water.uiWaterFoamHighTextureIndex = static_cast<uint32_t>(gWaterFoamHighTextureIndex.GetIndex());
		rGlobalLayout.water.uiWaterFoamHighBreakupTextureIndex = static_cast<uint32_t>(gWaterFoamHighBreakupTextureIndex.GetIndex());

		bool bTexturePatchBlendEnabled = bBreakRepetition && gWaterFoamTexturePatchBlendEnabled.Get<bool>();
		bool bBreakupPatchBlendEnabled = bBreakRepetition && gWaterFoamBreakupPatchBlendEnabled.Get<bool>();
		rGlobalLayout.water.fWaterFoamLowTexturePatchBlend = bTexturePatchBlendEnabled ? gWaterFoamLowTexturePatchBlend.mfCurrent : 0.0f;
		rGlobalLayout.water.fWaterFoamLowBreakupPatchBlend = bBreakupPatchBlendEnabled ? gWaterFoamLowBreakupPatchBlend.mfCurrent : 0.0f;
		rGlobalLayout.water.fWaterFoamHighTexturePatchBlend = bTexturePatchBlendEnabled ? gWaterFoamHighTexturePatchBlend.mfCurrent : 0.0f;
		rGlobalLayout.water.fWaterFoamHighBreakupPatchBlend = bBreakupPatchBlendEnabled ? gWaterFoamHighBreakupPatchBlend.mfCurrent : 0.0f;
		gPresentationContinuity.waterFoamTextureLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamLowTexturePatchLattice, static_cast<double>(fLowTextureInverseTileSize), uiSeed++);
		gPresentationContinuity.waterFoamBreakupLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamLowBreakupPatchLattice, static_cast<double>(fLowBreakupInverseTileSize), uiSeed++);
		// Keep the low spawn-noise seed ahead of the high-altitude material lattices.
		uint32_t uiLowSpawnNoiseSeed = uiSeed++;
		gPresentationContinuity.waterFoamHighTextureLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamHighTexturePatchLattice, fHighTextureInverseTileSize, uiSeed++);
		gPresentationContinuity.waterFoamHighBreakupLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamHighBreakupPatchLattice, fHighBreakupInverseTileSize, uiSeed++);

		bool bSpawnNoisePatchBlendEnabled = bBreakRepetition && gWaterFoamSpawnNoisePatchBlendEnabled.Get<bool>();
		float fLowSpawnNoiseInverseTileSize = ReduceFoamOrigin(gWaterFoamLowSpawnNoiseTileSize.mfCurrent, rGlobalLayout.water.f2WaterFoamLowSpawnNoiseReducedOrigin);
		rGlobalLayout.water.fWaterFoamLowSpawnNoiseInverseTileSize = fLowSpawnNoiseInverseTileSize;
		rGlobalLayout.water.fWaterFoamLowSpawnNoisePatchBlend = bSpawnNoisePatchBlendEnabled ? gWaterFoamLowSpawnNoisePatchBlend.mfCurrent : 0.0f;
		gPresentationContinuity.waterFoamSpawnNoiseLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamLowSpawnNoisePatchLattice, static_cast<double>(fLowSpawnNoiseInverseTileSize), uiLowSpawnNoiseSeed);

		double fHighSpawnNoiseInverseTileSize = 1.0 / static_cast<double>(gWaterFoamHighSpawnNoiseTileSize.mfCurrent);
		PopulateRotatedFoamBasis(fHighSpawnNoiseInverseTileSize / fEffectiveStreakStretch, fHighSpawnNoiseInverseTileSize, rGlobalLayout.water.f2WaterFoamHighSpawnNoiseUvRowU, rGlobalLayout.water.f2WaterFoamHighSpawnNoiseUvRowV, rGlobalLayout.water.f2WaterFoamHighSpawnNoiseReducedOrigin);
		rGlobalLayout.water.fWaterFoamHighSpawnNoisePatchBlend = bSpawnNoisePatchBlendEnabled ? gWaterFoamHighSpawnNoisePatchBlend.mfCurrent : 0.0f;
		gPresentationContinuity.waterFoamHighSpawnNoiseLattice = PopulatePatchLattice(rGlobalLayout.water.waterFoamHighSpawnNoisePatchLattice, fHighSpawnNoiseInverseTileSize, uiSeed++);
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
	float fAltitudeBlend = ComputeWaterFoamAltitudeBlend(fCameraFraming);
	return std::lerp(gWaterFoamLowEmissionRate.mfCurrent, gWaterFoamHighEmissionRate.mfCurrent, fAltitudeBlend) * fScale;
}

constexpr float kfWaterFoamShrinkSettleSeconds = 0.2f;

static void PopulateWaterFoam(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime)
{
	static bool sbInitialized = false;
	static bool sbPreviousBeachEnabled = true;
	static bool sbHistoryMayContainBeachFoam = false;
	static RetainedAreaBasis sRetainedBasis {};
	static XMFLOAT4 sf4PreviousArea {};
	static float sfPreviousFullWidth = 0.0f;
	static float sfActiveFraming = 0.0f;
	static float sfLastRequiredFraming = 0.0f;
	static float sfShrinkSettleSeconds = 0.0f;
	static std::chrono::duration<double> sPreviousElapsedTime(0.0);
	static std::chrono::steady_clock::time_point sPreviousUpdate {};

	if (!WaterFoamActive())
	{
		rGlobalLayout.water.iWaterFoamEnabled = 0;
		sbInitialized = false;
		sbHistoryMayContainBeachFoam = false;
		return;
	}

	std::chrono::steady_clock::time_point updateTime = std::chrono::steady_clock::now();
	XMFLOAT2 f2Offset = sRetainedBasis.Advance(engine::gpCamera->mBasisCoordinate);
	bool bBeachEnabled = !gWaterDisableBeachWaves.Get<bool>();
	bool bBeachDisabledEdge = sbInitialized && sbPreviousBeachEnabled && !bBeachEnabled && sbHistoryMayContainBeachFoam;
	bool bClockReset = sbInitialized && (sPreviousElapsedTime - elapsedTime) > kWaterFoamRewindThreshold;
	bool bReset = !sbInitialized || gbWaterFoamReset || bClockReset || bBeachDisabledEdge;
	// Wave elapsedTime follows simulation time; foam lifetime uses wall time across render gaps and holds while gameplay is paused.
	float fWallDeltaTime = !bReset ? std::chrono::duration<float>(updateTime - sPreviousUpdate).count() : 0.0f;
	float fDeltaTime = !gbGameplayPaused ? fWallDeltaTime : 0.0f;

	float fRenderFraming = engine::gpCamera->RenderFraming();
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	// Derive span from latched quad count and size so panning does not introduce floating-point
	// cancellation jitter into fRequiredFraming.
	const BufferManager::VisibleAreaMeshLod& rWaterLevelOfDetail = gpBufferManager->mpWaterMeshLods[engine::gpCamera->miVisibleAreaLevelOfDetail];
	float fVisibleWidth = static_cast<float>(rWaterLevelOfDetail.iQuadCountX) * engine::gpCamera->mf2VisibleAreaQuadSize.x;
	float fVisibleHeight = static_cast<float>(rWaterLevelOfDetail.iQuadCountY) * engine::gpCamera->mf2VisibleAreaQuadSize.y;
	float fAspectRatio = gpSwapchainManager->mfAspectRatio;
	float fReferenceHeight = 2.0f * std::tan(0.5f * XMConvertToRadians(CameraBase::kfFramingFieldOfView));
	float fReferenceWidth = fReferenceHeight * fAspectRatio;
	VkExtent3D vkFoamExtent = gpTextureManager->mRenderTargetTextures.mWaterFoamHistoryTexture.mInfo.vkExtent3D;
	float fFoamWidth = static_cast<float>(vkFoamExtent.width);
	float fFoamHeight = static_cast<float>(vkFoamExtent.height);
	// Reserve two texels on each axis so floor-snapping in ComputeWorldSizedTexelArea keeps all four
	// edges of rf4VisibleArea inside f4Area, independently of gExtraArea.
	float fRequiredFraming = std::max(fVisibleWidth / (fReferenceWidth * (1.0f - 2.0f / fFoamWidth)), fVisibleHeight / (fReferenceHeight * (1.0f - 2.0f / fFoamHeight)));

	// Expand immediately on zoom-out; hold active framing during zoom-in until framing settles to avoid per-frame resampling.
	if (bReset)
	{
		sfActiveFraming = fRequiredFraming;
		sfLastRequiredFraming = fRequiredFraming;
		sfShrinkSettleSeconds = 0.0f;
	}
	else
	{
		if (fRequiredFraming >= sfActiveFraming)
		{
			sfActiveFraming = fRequiredFraming;
			sfShrinkSettleSeconds = 0.0f;
		}
		else if (fRequiredFraming != sfLastRequiredFraming)
		{
			sfShrinkSettleSeconds = 0.0f;
		}
		else
		{
			sfShrinkSettleSeconds += fWallDeltaTime;
			if (sfShrinkSettleSeconds >= kfWaterFoamShrinkSettleSeconds)
			{
				sfActiveFraming = fRequiredFraming;
				sfShrinkSettleSeconds = 0.0f;
			}
		}
		sfLastRequiredFraming = fRequiredFraming;
	}

	XMVECTOR vecVisibleCenter = XMVectorSet(0.5f * (rf4VisibleArea.x + rf4VisibleArea.z), 0.5f * (rf4VisibleArea.y + rf4VisibleArea.w), 0.0f, 1.0f);
	WorldSizedTexelArea area = ComputeWorldSizedTexelArea(1.0f, sfActiveFraming, fFoamWidth, fFoamHeight, fAspectRatio, vecVisibleCenter);
	XMFLOAT4 f4Area = area.f4Area;
	XMFLOAT4 f4PreviousArea = sf4PreviousArea;
	float fPreviousFullWidth = sfPreviousFullWidth;
	if (bReset)
	{
		f4PreviousArea = f4Area;
		fPreviousFullWidth = area.fFullWidth;
	}
	else
	{
		ShiftArea(f4PreviousArea, f2Offset);
	}
	float fAreaWidth = f4Area.z - f4Area.x;
	float fAreaHeight = f4Area.y - f4Area.w;
	float fPreviousAreaWidth = f4PreviousArea.z - f4PreviousArea.x;
	float fPreviousAreaHeight = f4PreviousArea.y - f4PreviousArea.w;
	float fFootprintRatio = area.fFullWidth / fPreviousFullWidth;
	float fAltitudeBlend = ComputeWaterFoamAltitudeBlend(fRenderFraming);
	float fJStart = std::lerp(gWaterFoamLowJStart.mfCurrent, gWaterFoamHighJStart.mfCurrent, fAltitudeBlend);
	float fJFull = std::min(std::lerp(gWaterFoamLowJFull.mfCurrent, gWaterFoamHighJFull.mfCurrent, fAltitudeBlend), fJStart - 0.001f);
	float fHalfLife = std::lerp(gWaterFoamLowHalfLife.mfCurrent, gWaterFoamHighHalfLife.mfCurrent, fAltitudeBlend);
	rGlobalLayout.water.f4WaterFoamArea = f4Area;
	rGlobalLayout.water.f4WaterFoamPreviousArea = f4PreviousArea;
	rGlobalLayout.water.f2WaterFoamAreaSize.x = fAreaWidth;
	rGlobalLayout.water.f2WaterFoamAreaSize.y = fAreaHeight;
	rGlobalLayout.water.f2WaterFoamAreaInverseSize.x = 1.0f / fAreaWidth;
	rGlobalLayout.water.f2WaterFoamAreaInverseSize.y = 1.0f / fAreaHeight;
	rGlobalLayout.water.f2WaterFoamPreviousAreaInverseSize.x = 1.0f / fPreviousAreaWidth;
	rGlobalLayout.water.f2WaterFoamPreviousAreaInverseSize.y = 1.0f / fPreviousAreaHeight;
	float fEmissionRate = ComputeWaterFoamEmissionRate(fRenderFraming);
	rGlobalLayout.water.fWaterFoamHistoryMip = fFootprintRatio > 1.0f ? std::log2(fFootprintRatio) : 0.0f;
	rGlobalLayout.water.fWaterFoamEmissionRate = fEmissionRate;
	rGlobalLayout.water.fWaterFoamJStart = fJStart;
	rGlobalLayout.water.fWaterFoamJInverseRange = 1.0f / (fJStart - fJFull);
	rGlobalLayout.water.fWaterFoamLowSpawnNoiseWeight = gWaterFoamLowSpawnNoiseAmount.mfCurrent * (1.0f - fAltitudeBlend);
	rGlobalLayout.water.fWaterFoamHighSpawnNoiseWeight = (gWaterFoamHighSpawnNoiseAmount.mfCurrent + gWaterFoamHighStreakStrength.mfCurrent) * fAltitudeBlend;
	rGlobalLayout.water.fWaterFoamDecayRate = std::log(2.0f) / fHalfLife;
	rGlobalLayout.water.fWaterFoamDeltaTime = fDeltaTime;
	rGlobalLayout.water.iWaterFoamReset = bReset ? 1 : 0;
	rGlobalLayout.water.iWaterFoamEnabled = 1;
	sf4PreviousArea = f4Area;
	sfPreviousFullWidth = area.fFullWidth;
	sPreviousElapsedTime = bReset ? elapsedTime : std::max(sPreviousElapsedTime, elapsedTime);
	sPreviousUpdate = updateTime;
	sbPreviousBeachEnabled = bBeachEnabled;
	if (bReset)
	{
		sbHistoryMayContainBeachFoam = false;
	}
	else if (bBeachEnabled && gWaterBeachSurfFoamEmission.mfCurrent > 0.0f && fEmissionRate > 0.0f && fDeltaTime > 0.0f)
	{
		sbHistoryMayContainBeachFoam = true;
	}
	sbInitialized = true;
	gbWaterFoamReset = false;
}

// Each wave's k*A is Slope / sqrt(count), so Choppiness 1 sets the band's RMS of the summed Q*k*A terms to 0.4, below
// the fold limit of 1. Amplitude publishes Slope only as the shader's band gate.
constexpr float kfSteepnessPerChoppiness = std::numbers::sqrt2_v<float> / 2.5f;
constexpr float kfBeachOffshoreFadeMinimumWidthMeters = 1.0f;
// Smoothstep 2D value noise has gradient magnitude <= 1.5 * sqrt(2) * fNoiseFreq.
constexpr float kfBeachNoiseMaxGradientFactor = 1.5f * std::numbers::sqrt2_v<float>;
constexpr float kfBeachBorderSlideSteepnessCap = 0.65f;

struct BeachShoalingBounds
{
	float fWavenumberOffshore = 0.0f;
	float fWavenumberDelta = 0.0f;
	float fShoalDecay = 0.0f;
	float fJitterAmplitude = 0.0f;
	float fJitterMaxWavenumber = 0.0f;
	float fMaxEffectiveWavelength = 0.0f;
};

static BeachShoalingBounds ComputeBeachShoalingBounds()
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

static float ComputeGerstnerBandSteepness(float fSlope, float fChoppiness)
{
	return fSlope > 0.0f ? fChoppiness * kfSteepnessPerChoppiness / fSlope : 0.0f;
}

void PopulateWaterParameters(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent, std::chrono::duration<double> elapsedTime)
{
	rGlobalLayout.water.fWaterTerrainHeight = gWaterTerrainHeight.mfCurrent;
	rGlobalLayout.water.fWaterTerrainFadeInverse = 1.0f / gWaterTerrainFade.mfCurrent;

	rGlobalLayout.water.fWaterDepthLookupTableFeather = gWaterDepthLookupTableFeather.mfCurrent;
	rGlobalLayout.water.fWaterDepthColorFeather = gWaterDepthColorFeather.mfCurrent;
	rGlobalLayout.water.fWaterDepthColorFloor = gWaterDepthColorFloor.mfCurrent;
	rGlobalLayout.water.fWaterUnderseaCompressionInverse = 1.0f / gWaterUnderseaCompression.mfCurrent; // TerrainElevation.frag undersea depth-curve exponent
	rGlobalLayout.water.fWaterDepthReflectionFeatherInverse = 1.0f / (fDayPercent * gWaterDepthReflectionFeather.mfCurrent); // unguarded: night dayPercent=0 -> +inf absorbed by the shader clamp
	rGlobalLayout.water.fWaterColorNoiseFrequency = gWaterColorNoiseFrequency.mfCurrent;

	PopulateWaterSunsetFade(rGlobalLayout, fSunAngle);

	rGlobalLayout.water.fWaterFresnel = std::pow(fDayPercent, 0.5f) * gWaterFresnel.mfCurrent;
	rGlobalLayout.water.fWaterColorBottom = gWaterColorBottom.mfCurrent;
	rGlobalLayout.water.fWaterColorHeightInverse = 1.0f / gWaterColorHeight.mfCurrent;
	rGlobalLayout.water.fWaterColorNoiseAmount = gWaterColorNoiseAmount.mfCurrent;
	rGlobalLayout.water.fWaterColorNoiseWeightOne = gWaterColorNoiseWeightOne.mfCurrent;
	rGlobalLayout.water.fWaterColorNoiseWeightTwo = gWaterColorNoiseWeightTwo.mfCurrent;
	rGlobalLayout.water.fWaterColorNoiseMultiplierOne = gWaterColorNoiseMultiplierOne.mfCurrent;
	rGlobalLayout.water.fWaterColorNoiseMultiplierTwo = gWaterColorNoiseMultiplierTwo.mfCurrent;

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
	float fBeachWaveAmplitude = gWaterBeachWaveAmplitude.mfCurrent;
	rGlobalLayout.water.fWaterBeachWaveAmplitude = fBeachWaveAmplitude;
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
	rGlobalLayout.water.fWaterBeachSurfFoamEmissionPerAmplitude = fBeachWaveAmplitude > 0.0f ? gWaterBeachSurfFoamEmission.mfCurrent / fBeachWaveAmplitude : 0.0f;

	PopulateWaterFoam(rGlobalLayout, elapsedTime);
	PopulateWaterReducedUv(rGlobalLayout, elapsedTime);
}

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

// Wave phase reduction uses the same elapsed time as RenderFrameGlobal. PopulateGerstnerBand publishes a zero
// count when framing fully fades the low band (or every visual wave aliases out) and foam generation is inactive
// or faded out, so WaterDisplacement.comp skips that band's Gerstner loop.
static void PopulateWaves(int64_t iCommandBuffer, shaders::MainLayout& rMainLayout, double fCurrentTime, GraphicsQualityLevel eWaterLevel, int64_t iActiveQuadX, int64_t iActiveQuadY)
{
	if (eWaterLevel == GraphicsQualityLevel::kLow)
	{
		rMainLayout.iWaterLowCount = 0;
		rMainLayout.fWaterLowAmplitudeScale = 0.0f;
		rMainLayout.fWaterMediumAmplitudeScale = 0.0f;
		rMainLayout.fWaterBeachAmplitudeScale = 0.0f;
		rMainLayout.fWaterActiveQuadWavenumber = 0.0f;
		rMainLayout.f2WaterBeachNormalHalfStepUv.x = 0.0f;
		rMainLayout.f2WaterBeachNormalHalfStepUv.y = 0.0f;
		rMainLayout.f2WaterBeachNormalSpanInverse.x = 0.0f;
		rMainLayout.f2WaterBeachNormalSpanInverse.y = 0.0f;
		WriteZeroWaterFftDispatches(iCommandBuffer);
		return;
	}

	double fWaveTime = fCurrentTime;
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
	float fQuadSizeX = engine::gpCamera->mf2VisibleAreaQuadSize.x;
	float fQuadSizeY = engine::gpCamera->mf2VisibleAreaQuadSize.y;
	float fQuadSize = std::max(fQuadSizeX, fQuadSizeY);
	float fQuadSizeInverse = 1.0f / fQuadSize;
	rMainLayout.fWaterActiveQuadWavenumber = XM_2PI * fQuadSizeInverse;
	rMainLayout.f2WaterBeachNormalHalfStepUv.x = 0.5f / static_cast<float>(iActiveQuadX);
	rMainLayout.f2WaterBeachNormalHalfStepUv.y = 0.5f / static_cast<float>(iActiveQuadY);
	rMainLayout.f2WaterBeachNormalSpanInverse.x = 1.0f / fQuadSizeX;
	rMainLayout.f2WaterBeachNormalSpanInverse.y = 1.0f / fQuadSizeY;

	float fBeachFadeStart = gWaterBeachAmplitudeFadeStart.mfCurrent;
	float fBeachFadeEnd = gWaterBeachAmplitudeFadeEnd.mfCurrent;
	float fBeachFramingFade = std::clamp((fBeachFadeEnd - fCameraFraming) / std::max(fBeachFadeEnd - fBeachFadeStart, 1.0e-3f), 0.0f, 1.0f);
	BeachShoalingBounds beachBounds = ComputeBeachShoalingBounds();
	float fBeachNyquistQuads = beachBounds.fMaxEffectiveWavelength * fQuadSizeInverse;
	bool bBeachActive = !gWaterDisableBeachWaves.Get<bool>() && gWaterBeachWaveAmplitude.mfCurrent > 0.0f && fBeachFramingFade > 0.0f && fBeachNyquistQuads > 2.0f;
	rMainLayout.fWaterBeachAmplitudeScale = bBeachActive ? fBeachFramingFade : 0.0f;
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
	rMainLayout.fWaterBeachAmplitudeScale = 0.0f;
	rMainLayout.fWaterActiveQuadWavenumber = 0.0f;
	rMainLayout.f2WaterBeachNormalHalfStepUv.x = 0.0f;
	rMainLayout.f2WaterBeachNormalHalfStepUv.y = 0.0f;
	rMainLayout.f2WaterBeachNormalSpanInverse.x = 0.0f;
	rMainLayout.f2WaterBeachNormalSpanInverse.y = 0.0f;
}

void RenderWaterMain(int64_t iCommandBuffer, std::chrono::duration<double> currentTime)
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

	PopulateWaves(iCommandBuffer, rMainLayout, currentTime.count(), eWaterLevel, rWaterLevelOfDetail.iQuadCountX, rWaterLevelOfDetail.iQuadCountY);
}

} // namespace engine

#endif // defined(BT_CLIENT)
