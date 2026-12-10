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
	rGlobalLayout.water.fWaterTerrainHeight = gWaterTerrainHeight.mfCurrent;
	rGlobalLayout.water.fWaterTerrainFadeInverse = 1.0f / gWaterTerrainFade.mfCurrent;

	rGlobalLayout.water.fWaterDepthLookupTableFeather = gWaterDepthLookupTableFeather.mfCurrent;
	rGlobalLayout.water.fWaterDepthColorFeather = gWaterDepthColorFeather.mfCurrent;
	rGlobalLayout.water.fWaterDepthColorFloor = gWaterDepthColorFloor.mfCurrent;
	rGlobalLayout.water.fWaterUnderseaCompressionInverse = 1.0f / gWaterUnderseaCompression.mfCurrent; // TerrainElevation.frag undersea depth-curve exponent
	rGlobalLayout.water.fWaterDepthReflectionFeatherInverse = 1.0f / std::max(fDayPercent * gWaterDepthReflectionFeather.mfCurrent, shaders::kfEpsilon); // Floor at kfEpsilon so fDayPercent == 0 stays finite and shoreline 0 elevation cannot produce NaN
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
	rGlobalLayout.water.fWaterBeachSurfFoamEmission = gWaterBeachSurfFoamEmission.mfCurrent;
	float fSwashRunupHeight = gWaterBeachSwashRunupHeight.mfCurrent;
	rGlobalLayout.water.fWaterBeachSwashRunupHeight = fSwashRunupHeight;
	rGlobalLayout.water.fWaterBeachSwashWetnessMarginInverse = 1.0f / std::max(0.15f * fSwashRunupHeight, 0.05f);
	rGlobalLayout.water.fWaterBeachSwashSheetThickness = gWaterBeachSwashSheetThickness.mfCurrent;
	float fSwashMaxInland = gWaterBeachSwashMaxInland.mfCurrent;
	rGlobalLayout.water.fWaterBeachSwashMaxInland = fSwashMaxInland;
	rGlobalLayout.water.fWaterBeachSwashMaxInlandInverse = 1.0f / fSwashMaxInland;

	PopulateWaterFoam(rGlobalLayout, elapsedTime);
	PopulateWaterReducedUv(rGlobalLayout, elapsedTime);
}

} // namespace engine

#endif // defined(BT_CLIENT)
