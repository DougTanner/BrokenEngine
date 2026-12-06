#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HeightLerpWrapperQuartet.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/PbrWrappersBase.h"
#include "Ui/ShadowWrappersBase.h"
#include "Ui/SmokeWrappersBase.h"
#include "Ui/SunMoonWrappersBase.h"
#include "Ui/TerrainWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Ui/WrapperBase.h"
#include "Render.h"

#include "Graphics/Camera.h"

namespace engine
{

// 0.0 outside the rise/set window (day side), 1.0 inside (night side), smooth lerps in the
// rise and set transition windows. Shape parameters are 4 sun-angle boundaries: rise opens at
// fRiseStart and finishes at fRiseEnd (transition from day to night side), set opens at
// fSetStart and finishes at fSetEnd (transition back).
static float ComputeNightEnvelope(float fSunAngle, float fRiseStart, float fRiseEnd, float fSetStart, float fSetEnd)
{
	if (fSunAngle >= fRiseStart && fSunAngle < fRiseEnd)
	{
		return (fSunAngle - fRiseStart) / (fRiseEnd - fRiseStart);
	}
	if (fSunAngle >= fRiseEnd || fSunAngle <= fSetStart)
	{
		return 1.0f;
	}
	if (fSunAngle >= fSetStart && fSunAngle <= fSetEnd)
	{
		return 1.0f - (fSunAngle - fSetStart) / (fSetEnd - fSetStart);
	}
	return 0.0f;
}

float MoonAmount(float fSunAngle)
{
	return ComputeNightEnvelope(fSunAngle, gSunMoonMoonriseStart.mfCurrent, gSunMoonMoonriseEnd.mfCurrent, gSunMoonMoonsetStart.mfCurrent, gSunMoonMoonsetEnd.mfCurrent);
}

// Sun/Moon direction + tilt: stores the normalized sky direction in f4SunMoonNormal and returns it so
// PopulateShadowStretch can set the object-shadow away-from-light sign without re-reading write-only memory.
static XMVECTOR XM_CALLCONV PopulateSunMoonDirection(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fNoonPercent)
{
	// Sun/Moon direction: night reverses across the sky from sunset back to sunrise
	float fDirectionAngle = fSunAngle < XM_PI ? fSunAngle : XM_2PI - fSunAngle;
	XMMATRIX matSunRotation = XMMatrixMultiply(XMMatrixRotationY(-fDirectionAngle), XMMatrixRotationX(gSunMoonNormalTilt.mfCurrent));
	XMVECTOR vecSunMoonNormal = common::TransformDirection(XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), matSunRotation);
	XMStoreFloat4(&rGlobalLayout.f4SunMoonNormal, vecSunMoonNormal);
	const glm::quat& rModelSunRotation = gpCamera->mModelSunRotation;
	XMVECTOR vecModelSunMoonNormal = common::TransformDirection(vecSunMoonNormal, XMMatrixRotationQuaternion(XMVectorSet(rModelSunRotation.x, rModelSunRotation.y, rModelSunRotation.z, rModelSunRotation.w)));
	XMStoreFloat4(&rGlobalLayout.f4ModelSunMoonNormal, vecModelSunMoonNormal);

	// Uniform-only sun-normal products folded here (both need the finished sun/moon normal): Terrain.frag's
	// snow sun-normal tilt (fTerrainSnowBlend * normal) and Water.frag's skybox biased sun normal.
	XMStoreFloat4(&rGlobalLayout.f4TerrainSnowSunNormal, XMVectorScale(vecSunMoonNormal, gTerrainSnowBlend.mfCurrent));
	float fSunBias = (1.0f - fNoonPercent) * gLightingWaterSkyboxSunBiasSunrise.mfCurrent + fNoonPercent * gLightingWaterSkyboxSunBiasNoon.mfCurrent;
	XMVECTOR vecBiasedSunNormal = common::LerpDirection(vecSunMoonNormal, XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), fSunBias / (1.0f + fSunBias));
	XMStoreFloat4(&rGlobalLayout.f4WaterBiasedSunNormal, vecBiasedSunNormal);

	return vecSunMoonNormal;
}

// Piecewise day-cycle sun/moon color + ambient ramp, the ambient color store, and the precomputed
// uniform-only sun/moon/ambient products consumed by SunLighting, the smoke helpers, Water.frag, and Model.frag. Returns
// the finished ambient color so the shadow-ambient split can be folded without re-reading write-only memory.
static XMVECTOR XM_CALLCONV PopulateDayCycleColors(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent)
{
	float fMinimumAmbient = std::lerp(gSunMoonNightMinimumAmbient.mfCurrent, gSunMoonDayMinimumAmbient.mfCurrent, fDayPercent);
	float fAmbientNight = fMinimumAmbient;
	float fAmbientMorning = std::max(0.075f, fMinimumAmbient);
	XMVECTOR vecSunMorning = XMVectorScale(XMVectorSet(1.0f, 219.0f / 255.0f, 0.0f, 1.0f), 0.5f);
	XMVECTOR vecAmbientMorning = XMVectorSet(fAmbientMorning, fAmbientMorning, fAmbientMorning, 1.0f);
	XMVECTOR vecSunNoon = XMVectorSet(0.8f, 0.8f, 0.8f, 1.0f);
	XMVECTOR vecAmbientNoon = XMVectorSet(0.2f, 0.2f, 0.2f, 1.0f);
	XMVECTOR vecSunEvening = XMVectorScale(XMVectorSet(0.8f, 0.4f, 0.4f, 1.0f), 0.75f);
	XMVECTOR vecAmbientEvening = XMVectorSet(fAmbientMorning, fAmbientMorning, fAmbientMorning, 1.0f);
	XMVECTOR vecMidnight = XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);
	XMVECTOR vecAmbientMidnight = XMVectorSet(fAmbientNight, fAmbientNight, fAmbientNight, 1.0f);
	XMVECTOR vecMoonFloor = XMVectorSet(1.0f, 1.0f, gSunMoonMoonBlueTint.mfCurrent, 0.0f);

	XMVECTOR vecSunMoon = vecMidnight;
	XMVECTOR vecAmbient = vecAmbientMidnight;

	float fMorning = gSunMoonMorning.mfCurrent;
	float fNoonStart = gSunMoonNoonStart.mfCurrent;
	float fNoonEnd = gSunMoonNoonEnd.mfCurrent;
	float fEvening = gSunMoonEvening.mfCurrent;
	float fNightStart = gSunMoonNightStart.mfCurrent;

	if (fSunAngle >= fMorning && fSunAngle < fNoonStart)
	{
		float fInterpolation = (fSunAngle - fMorning) / (fNoonStart - fMorning);
		vecSunMoon = XMVectorLerp(vecSunMorning, vecSunNoon, fInterpolation);
		vecAmbient = XMVectorLerp(vecAmbientMorning, vecAmbientNoon, fInterpolation);
	}
	else if (fSunAngle >= fNoonStart && fSunAngle < fNoonEnd)
	{
		vecSunMoon = vecSunNoon;
		vecAmbient = vecAmbientNoon;
	}
	else if (fSunAngle >= fNoonEnd && fSunAngle < fEvening)
	{
		float fInterpolation = (fSunAngle - fNoonEnd) / (fEvening - fNoonEnd);
		vecSunMoon = XMVectorLerp(vecSunNoon, vecSunEvening, fInterpolation);
		vecAmbient = XMVectorLerp(vecAmbientNoon, vecAmbientEvening, fInterpolation);
	}
	else if (fSunAngle >= fEvening && fSunAngle < fNightStart)
	{
		float fInterpolation = (fSunAngle - fEvening) / (fNightStart - fEvening);
		vecSunMoon = XMVectorLerp(vecSunEvening, vecMidnight, fInterpolation);
		vecAmbient = XMVectorLerp(vecAmbientEvening, vecAmbientMidnight, fInterpolation);
	}
	else if (fSunAngle >= fNightStart)
	{
		vecAmbient = vecAmbientMidnight;
	}
	else if (fSunAngle >= 0.0f)
	{
		float fInterpolation = fSunAngle / fMorning;
		vecSunMoon = XMVectorLerp(vecMidnight, vecSunMorning, fInterpolation);
		vecAmbient = XMVectorLerp(vecAmbientMidnight, vecAmbientMorning, fInterpolation);
	}
	else
	{
		DEBUG_BREAK();
	}

	// vecSunMoon is the sun color alone, (0,0,0) at midnight with no moon-floor clamp.
	// Moon: floor color modulated by the moonrise/moonset envelope, following its own rise/set
	// schedule independent of the shadow night gate.
	float fMoonAmount = MoonAmount(fSunAngle);
	XMVECTOR vecMoon = XMVectorScale(vecMoonFloor, fMoonAmount);

	// Per-target sun/moon intensities. Every target captures these values as locals and folds them into precomputed products.
	float fSunIntensityTerrain = gSunMoonSunIntensityTerrain.mfCurrent;
	float fMoonIntensityTerrain = gSunMoonMoonIntensityTerrain.mfCurrent;
	float fSunIntensityWater = gSunMoonSunIntensityWater.mfCurrent;
	float fMoonIntensityWater = gSunMoonMoonIntensityWater.mfCurrent;
	float fSunIntensitySmoke = gSunMoonSunIntensitySmoke.mfCurrent;
	float fMoonIntensitySmoke = gSunMoonMoonIntensitySmoke.mfCurrent;
	float fSunIntensityObjects = gSunMoonSunIntensityObjects.mfCurrent;
	float fMoonIntensityObjects = gSunMoonMoonIntensityObjects.mfCurrent;

	float fAmbientMultiplier = std::lerp(gSunMoonNightAmbientMultiplier.mfCurrent, gSunMoonDayAmbientMultiplier.mfCurrent, fDayPercent);
	vecAmbient = XMVectorSetW(XMVectorScale(vecAmbient, fAmbientMultiplier), 1.0f);
	XMStoreFloat4(&rGlobalLayout.f4AmbientColor, vecAmbient);

	// Terrain, smoke, and water shaders consume these day-cycle products; all operands are uniform across a draw.
	XMVECTOR vecRecommendation601 = XMVectorSet(0.299f, 0.587f, 0.114f, 0.0f);

	// Terrain sun/moon (SunLighting): per-target-scaled colors + Rec.601 magnitudes for the ambient-shadow blend.
	XMVECTOR vecSunTerrain = XMVectorScale(vecSunMoon, fSunIntensityTerrain);
	XMVECTOR vecMoonTerrain = XMVectorScale(vecMoon, fMoonIntensityTerrain);
	XMStoreFloat4(&rGlobalLayout.f4SunColorTerrain, vecSunTerrain);
	XMStoreFloat4(&rGlobalLayout.f4MoonColorTerrain, vecMoonTerrain);
	float fSunMagnitudeTerrain = XMVectorGetX(XMVector3Dot(vecSunTerrain, vecRecommendation601));
	float fMoonMagnitudeTerrain = XMVectorGetX(XMVector3Dot(vecMoonTerrain, vecRecommendation601));
	rGlobalLayout.fSunMagnitudeTerrain = fSunMagnitudeTerrain;
	rGlobalLayout.fMoonMagnitudeTerrain = fMoonMagnitudeTerrain;
	rGlobalLayout.fSunMoonMagnitudeSumInverseTerrain = 1.0f / std::max(fSunMagnitudeTerrain + fMoonMagnitudeTerrain, 0.001f);

	// Smoke base lighting (AddSmoke): componentwise max(sun, moon) sky term + ambient.
	XMVECTOR vecSmokeBase = XMVectorAdd(XMVectorMax(XMVectorScale(vecSunMoon, fSunIntensitySmoke), XMVectorScale(vecMoon, fMoonIntensitySmoke)), vecAmbient);
	XMStoreFloat4(&rGlobalLayout.f4SmokeBaseLighting, vecSmokeBase);

	// Water sun/moon (Water.frag): max-combine for skybox tint + its /3 scalar, the /3 ambient scalar, and the
	// Rec.601 effective-shadow weights with their guarded reciprocal-sum.
	XMVECTOR vecWaterSun = XMVectorScale(vecSunMoon, fSunIntensityWater);
	XMVECTOR vecWaterMoon = XMVectorScale(vecMoon, fMoonIntensityWater);
	XMVECTOR vecWaterSunOrMoon = XMVectorMax(vecWaterSun, vecWaterMoon);
	XMStoreFloat4(&rGlobalLayout.f4WaterSunOrMoon, vecWaterSunOrMoon);
	rGlobalLayout.fWaterSunScalar = (XMVectorGetX(vecWaterSunOrMoon) + XMVectorGetY(vecWaterSunOrMoon) + XMVectorGetZ(vecWaterSunOrMoon)) / 3.0f;
	rGlobalLayout.fWaterAmbientScalar = (XMVectorGetX(vecAmbient) + XMVectorGetY(vecAmbient) + XMVectorGetZ(vecAmbient)) / 3.0f;
	float fWaterSunWeight = XMVectorGetX(XMVector3Dot(vecWaterSun, vecRecommendation601));
	float fWaterMoonWeight = XMVectorGetX(XMVector3Dot(vecWaterMoon, vecRecommendation601));
	rGlobalLayout.fWaterSunWeight = fWaterSunWeight;
	rGlobalLayout.fWaterMoonWeight = fWaterMoonWeight;
	rGlobalLayout.fWaterShadowWeightSumInverse = 1.0f / std::max(0.001f, fWaterSunWeight + fWaterMoonWeight);

	// Fold Main-phase PBR tunables here while day-cycle colors are CPU-local; reading mapped write-combined uniforms back stalls. Direct BRDF
	// products include Object intensity and gPbrSun. IBL uses separate unscaled Rec.709 luminance / fPbrDayBrightness so it stays linear in
	// gPbrSun. The brightness reciprocal is intentionally unguarded.
	XMVECTOR vecRecommendation709 = XMVectorSet(0.2126f, 0.7152f, 0.0722f, 0.0f);
	float fPhysicallyBasedRenderingSun = gPbrSun.mfCurrent;
	float fPhysicallyBasedRenderingDayBrightnessInverse = 1.0f / gPbrDayBrightness.mfCurrent;
	XMVECTOR vecPhysicallyBasedRenderingSunColorObjects = XMVectorScale(vecSunMoon, fSunIntensityObjects * fPhysicallyBasedRenderingSun);
	XMVECTOR vecPhysicallyBasedRenderingMoonColorObjects = XMVectorScale(vecMoon, fMoonIntensityObjects * fPhysicallyBasedRenderingSun);
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingSunColorObjects, vecPhysicallyBasedRenderingSunColorObjects);
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingMoonColorObjects, vecPhysicallyBasedRenderingMoonColorObjects);
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingSunColorObjectsImageBasedLighting, XMVectorScale(vecPhysicallyBasedRenderingSunColorObjects, XMVectorGetX(XMVector3Dot(vecSunMoon, vecRecommendation709)) * fPhysicallyBasedRenderingDayBrightnessInverse));
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingMoonColorObjectsImageBasedLighting, XMVectorScale(vecPhysicallyBasedRenderingMoonColorObjects, XMVectorGetX(XMVector3Dot(vecMoon, vecRecommendation709)) * fPhysicallyBasedRenderingDayBrightnessInverse));

	return vecAmbient;
}

float NoonPercent(float fSunAngle)
{
	static constexpr float kfNoonFeatherEnd = XM_PIDIV8;
	if (fSunAngle >= kfNoonFeatherEnd && fSunAngle <= XM_PIDIV2)
	{
		return (fSunAngle - kfNoonFeatherEnd) / (XM_PIDIV2 - kfNoonFeatherEnd);
	}
	if (fSunAngle > XM_PIDIV2 && fSunAngle <= (XM_PI - kfNoonFeatherEnd))
	{
		return 1.0f - (fSunAngle - XM_PIDIV2) / (XM_PIDIV2 - kfNoonFeatherEnd);
	}
	return 0.0f;
}

static void PopulateDayCycleFeatherWindows(float fSunAngle, float& rfDayPercent, float& rfNoonPercent)
{
	rfNoonPercent = NoonPercent(fSunAngle);

	rfDayPercent = 0.0f;
	if (fSunAngle >= 0.0f && fSunAngle <= XM_PIDIV2)
	{
		rfDayPercent = fSunAngle / XM_PIDIV2;
	}
	else if (fSunAngle > XM_PIDIV2 && fSunAngle <= XM_PI)
	{
		rfDayPercent = 1.0f - (fSunAngle - XM_PIDIV2) / XM_PIDIV2;
	}
}

static void PopulateSunAndLighting(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float& rfDayPercent, float& rfNoonPercent, XMVECTOR& rvecSunMoonNormalOut, XMVECTOR& rvecAmbientColorOut)
{
	PopulateDayCycleFeatherWindows(fSunAngle, rfDayPercent, rfNoonPercent);
	rvecSunMoonNormalOut = PopulateSunMoonDirection(rGlobalLayout, fSunAngle, rfNoonPercent);
	rvecAmbientColorOut = PopulateDayCycleColors(rGlobalLayout, fSunAngle, rfDayPercent);

	float fLightingTimeOfDayMultiplier = rfDayPercent * gLightingDayFinalMultiplier.mfCurrent + (1.0f - rfDayPercent) * gLightingNightFinalMultiplier.mfCurrent;
	rGlobalLayout.fLightingTimeOfDayMultiplier = fLightingTimeOfDayMultiplier;
	// Smoke lighting multiplier folded with the time-of-day multiplier just above (AddSmoke).
	rGlobalLayout.fSmokeLightingCombinedMultiplier = gCombineDirectionalEnabled.Get<bool>() ? fLightingTimeOfDayMultiplier * gSmokeLightingMultiplier.mfCurrent : 0.0f;
	rGlobalLayout.fLightingWaterSkyboxOne = std::lerp(std::lerp(gLightingWaterSkyboxOneSunrise.mfCurrent, gLightingWaterSkyboxOne.mfCurrent, rfNoonPercent), gLightingWaterSkyboxOneNight.mfCurrent, MoonAmount(fSunAngle));
	// Skybox normal soften blends a sunrise/sunset (low-sun) value toward a noon value by the noon feather (1 at solar noon, 0 toward both horizons / night).
	rGlobalLayout.fLightingWaterSkyboxOneNormalSoften = std::lerp(gLightingWaterSkyboxOneNormalSoftenSunrise.mfCurrent, gLightingWaterSkyboxOneNormalSoftenNoon.mfCurrent, rfNoonPercent);
	rGlobalLayout.fLightingWaterSkyboxTwoNormalSoften = std::lerp(gLightingWaterSkyboxTwoNormalSoftenSunrise.mfCurrent, gLightingWaterSkyboxTwoNormalSoftenNoon.mfCurrent, rfNoonPercent);
	rGlobalLayout.fLightingWaterSkyboxThreeNormalSoften = std::lerp(gLightingWaterSkyboxThreeNormalSoftenSunrise.mfCurrent, gLightingWaterSkyboxThreeNormalSoftenNoon.mfCurrent, rfNoonPercent);
}

static void XM_CALLCONV PopulateShadowStretch(shaders::GlobalLayout& rGlobalLayout, float fSunAngle, FXMVECTOR vecSunMoonNormal)
{
	static constexpr float kfSunriseStretchBegin = XM_2PI - XM_PIDIV4;
	static constexpr float kfSunriseStretchEnd = XM_PIDIV2 - XM_PIDIV16;
	static constexpr float kfSunriseStretchTotal = (XM_2PI - kfSunriseStretchBegin) + kfSunriseStretchEnd;
	float fSunriseStretch = 0.0f;
	static constexpr float kfSunsetStretchBegin = XM_PIDIV2 + XM_PIDIV16;
	static constexpr float kfSunsetStretchEnd = XM_PI + XM_PIDIV4;
	static constexpr float kfSunsetStretchTotal = kfSunsetStretchEnd - kfSunsetStretchBegin;
	float fSunsetStretch = 0.0f;
	if (fSunAngle >= kfSunriseStretchBegin || fSunAngle < 0.0f)
	{
		fSunriseStretch = 1.0f - (fSunAngle - kfSunriseStretchBegin) / (kfSunriseStretchTotal);
	}
	else if (fSunAngle >= 0.0f && fSunAngle < kfSunriseStretchEnd)
	{
		fSunriseStretch = 1.0f - (fSunAngle + (XM_2PI - kfSunriseStretchBegin)) / kfSunriseStretchTotal;
	}
	else if (fSunAngle >= kfSunriseStretchEnd && fSunAngle < kfSunsetStretchBegin)
	{
		// No horizon stretch between the sunrise and sunset ramps.
	}
	else if (fSunAngle >= kfSunsetStretchBegin && fSunAngle < kfSunsetStretchEnd)
	{
		fSunsetStretch = (fSunAngle - kfSunsetStretchBegin) / kfSunsetStretchTotal;
	}
	else if (fSunAngle >= kfSunsetStretchEnd)
	{
		fSunriseStretch = 1.0f;
		fSunsetStretch = 1.0f;
	}

	float fStretchScale = gObjectShadowsSunsetStretch.mfCurrent;
	float fSunriseStretchScaled = fSunriseStretch * fStretchScale;
	float fSunsetStretchScaled = fSunsetStretch * fStretchScale;
	float fSunriseStretchCubed = fSunriseStretchScaled * fSunriseStretchScaled * fSunriseStretchScaled;
	float fSunsetStretchCubed = fSunsetStretchScaled * fSunsetStretchScaled * fSunsetStretchScaled;
	rGlobalLayout.fObjectShadowsExtension = std::max(fSunriseStretchCubed, fSunsetStretchCubed);
	float fSunX = XMVectorGetX(vecSunMoonNormal);
	rGlobalLayout.fObjectShadowsAwayLightX = fSunX > 0.0f ? -1.0f : (fSunX < 0.0f ? 1.0f : 0.0f);
	rGlobalLayout.fObjectShadowsStretchPower = gObjectShadowsStretchPower.mfCurrent;
}

static void PopulateShadowArea(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, float fShadowTextureSizeWidth, float fShadowTextureSizeHeight, float& rfWorldTexelX, float& rfFullWidth, XMFLOAT4& rf4ShadowArea)
{
	// Shadow texels use a coverage-safe framing reference: outward zoom expands it immediately, inward zoom contracts it at the existing
	// rate, and it never falls below live framing times the coverage ratio. Derive texel size from that coverage-safe framing's analytic
	// reference-angle frustum, not the snapped render area, so the grid is bit-stable for a settled footprint and integer-texel XY pan does not
	// shimmer. textureWidth / gExtraArea pixels span that frustum; the texture is sized by the same factor, so the extra area changes coverage
	// past the footprint, not texel size. Use the actual clamped extent for device-independent coverage and center the computed shadow area on
	// the tilted footprint, snapped to the texel grid.
	XMVECTOR vecFootprintCenter = XMVectorAdd(engine::gpCamera->mVecPosition, XMVectorSet(0.0f, engine::gpCamera->mfTexelCenterOffsetNorth, 0.0f, 0.0f));
	WorldSizedTexelArea area = ComputeWorldSizedTexelArea(gExtraArea.mfCurrent, engine::gpCamera->mfShadowTexelFraming, fShadowTextureSizeWidth, fShadowTextureSizeHeight, gpSwapchainManager->mfAspectRatio, vecFootprintCenter);

	// The shadow chain's current and previous world areas advance together on a refresh and are both held on a skip,
	// so consumers keep sampling the texture through the area it was written with. A recreate makes the previous
	// area current and forces pure-current temporal output; otherwise ShadowTemporal.comp rejects reprojected
	// samples that land outside the previous footprint.
	static TemporalAreaLatch sTemporalAreaLatch {};
	// Both retained rectangles are in the camera cell's frame; follow a camera cell change before either is compared
	// or published.
	static RetainedAreaBasis sRetainedAreaBasis {};
	XMFLOAT2 f2Shift = sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate);
	ShiftArea(sTemporalAreaLatch.f4CurrentArea, f2Shift);
	ShiftArea(sTemporalAreaLatch.f4PreviousArea, f2Shift);

	// Refresh on schedule, or early on a teleport. Shadow phase -1 against lighting's phase 0 keeps the two refreshes off
	// the same frame whenever their cadences share a factor.
	bool bShadowRefreshFrame = gbShadowTemporalReset || !sTemporalAreaLatch.bInitialized
	                        || (gpGraphics->miFrameCounter + 1) % gShadowUpdateCadence.Get<int64_t>() == 0
	                        || IsVisibleCenterOutsideArea(engine::gpCamera->mf4RenderVisibleArea, sTemporalAreaLatch.f4CurrentArea);
	if (bShadowRefreshFrame)
	{
		rGlobalLayout.fShadowTemporalBlend = sTemporalAreaLatch.Update(area.f4Area, gbShadowTemporalReset, gShadowTemporalBlend.mfCurrent);
		rGlobalLayout.f4ShadowArea = sTemporalAreaLatch.f4CurrentArea;
	}
	else
	{
		rGlobalLayout.f4ShadowArea = sTemporalAreaLatch.f4CurrentArea;
		rGlobalLayout.fShadowTemporalBlend = sTemporalAreaLatch.fBlend;
	}
	PopulateAreaToUv(rGlobalLayout.shadowAreaToUv, sTemporalAreaLatch.f4CurrentArea);
	PopulateAreaToUv(rGlobalLayout.shadowAreaPreviousToUv, sTemporalAreaLatch.f4PreviousArea);
	gPresentationContinuity.shadow.f4CurrentArea = sTemporalAreaLatch.f4CurrentArea;
	gPresentationContinuity.shadow.f4PreviousArea = sTemporalAreaLatch.f4PreviousArea;

	// The six passes share one refresh: a skip zeroes the elevation instance count and every compute's Z group count,
	// so the recorded Global CB draws and dispatches nothing for them. Pipeline recreation zeroes these slots, so write
	// them every frame, and only iCommandBuffer's slot, since the other slots may still be in use by the GPU.
	VkExtent3D vkShadowTextureExtent = gpTextureManager->mRenderTargetTextures.mShadowTexture.mInfo.vkExtent3D;
	int64_t iShadowGroupsX = TileCount(vkShadowTextureExtent.width);
	int64_t iShadowGroupsY = TileCount(vkShadowTextureExtent.height);
	int64_t iShadowGroupsZ = bShadowRefreshFrame ? 1 : 0;
	Pipeline* pPipelines = gpPipelineManager->mpPipelines;
	pPipelines[kPipelineShadowElevation].WriteIndirectBuffer(iCommandBuffer, bShadowRefreshFrame ? kiMaxActivePlacements : 0);
	pPipelines[kPipelineShadow].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowBlurH].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowBlurV].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowTemporal].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);
	pPipelines[kPipelineShadowHistoryCopy].WriteIndirectComputeBuffer(iCommandBuffer, iShadowGroupsX, iShadowGroupsY, iShadowGroupsZ);

	rfWorldTexelX = area.fWorldTexelX;
	rfFullWidth = area.fFullWidth;
	rf4ShadowArea = sTemporalAreaLatch.f4CurrentArea;
}

static void PopulateObjectShadowsArea(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout)
{
	// The object-shadow raster and both blur passes share one refresh; between refreshes consumers sample the blurred
	// texture through the area it was rasterized for, the visible area scaled about its center by gExtraArea. The held
	// area is in the camera cell's frame; follow a camera cell change before it is compared or published.
	static XMFLOAT4 sf4HeldArea {};
	static RetainedAreaBasis sRetainedAreaBasis {};
	ShiftArea(sf4HeldArea, sRetainedAreaBasis.Advance(engine::gpCamera->mBasisCoordinate));

	// Refresh on schedule, on a forced reset, or early on a teleport. Phase 1 against lighting's and smoke's phase 0 keeps
	// their scheduled refreshes off the same frame whenever the cadences share a factor above 1; against terrain shadow's
	// phase -1 it stays off that frame only when the two cadences share a factor above 2.
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	int64_t iObjectShadowCadence = gObjectShadowCadence.Get<int64_t>();
	gbObjectShadowsRefreshFrame = gbObjectShadowsReset || gpGraphics->miFrameCounter % iObjectShadowCadence == 1 % iObjectShadowCadence
	                           || IsVisibleCenterOutsideArea(rf4VisibleArea, sf4HeldArea);
	gbObjectShadowsReset = false;
	if (gbObjectShadowsRefreshFrame)
	{
		sf4HeldArea = ScaleAreaAboutCenter(rf4VisibleArea, gExtraArea.mfCurrent);
	}
	PopulateAreaToUv(rGlobalLayout.objectShadowsAreaToUv, sf4HeldArea);
	gPresentationContinuity.f4ObjectShadowArea = sf4HeldArea;

	// Main's recorded blur dispatches read these counts; a skip zeroes Z. As with the terrain chain, write them every
	// frame and only iCommandBuffer's slot.
	VkExtent3D vkObjectShadowsBlurExtent = gpTextureManager->mRenderTargetTextures.mObjectShadowsBlurTexture.mInfo.vkExtent3D;
	// Each blur workgroup is one strip of kiObjectShadowsBlurStripLength texels along its blur axis.
	int64_t iWidth = vkObjectShadowsBlurExtent.width;
	int64_t iHeight = vkObjectShadowsBlurExtent.height;
	int64_t iStripsX = (iWidth + shaders::kiObjectShadowsBlurStripLength - 1) / shaders::kiObjectShadowsBlurStripLength;
	int64_t iStripsY = (iHeight + shaders::kiObjectShadowsBlurStripLength - 1) / shaders::kiObjectShadowsBlurStripLength;
	int64_t iGroupsZ = gbObjectShadowsRefreshFrame ? 1 : 0;
	Pipeline* pPipelines = gpPipelineManager->mpPipelines;
	pPipelines[kPipelineObjectShadowsBlurH].WriteIndirectComputeBuffer(iCommandBuffer, iStripsX, iHeight, iGroupsZ);
	pPipelines[kPipelineObjectShadowsBlurV].WriteIndirectComputeBuffer(iCommandBuffer, iWidth, iStripsY, iGroupsZ);
}

static void PopulateShadowSunExtension(shaders::GlobalLayout& rGlobalLayout, const XMFLOAT4& rf4ShadowArea, float fSunAngle, float fWorldTexelX, float fFullWidth, float fShadowElevationTextureSizeWidth, float fShadowTextureSizeWidth, float& rfShadowSunAngle)
{
	// Sun-direction extension: extend by half the shadow-area width on the sun side. The elevation
	// texture is 1.5x wider than the shadow texture and rasterizes f4ShadowAreaExtra; the extension
	// fills exactly the extra half.
	XMFLOAT4 f4ShadowAreaExtra = rf4ShadowArea;
	float fHalfWidth = fFullWidth * 0.5f;
	if (fSunAngle >= XM_PI + XM_PIDIV2 || fSunAngle < XM_PIDIV2)
	{
		f4ShadowAreaExtra.z += fHalfWidth;

		rGlobalLayout.fShadowWidthScale = fWorldTexelX;
		if (fSunAngle >= 0.0f && fSunAngle < XM_PIDIV2)
		{
			rfShadowSunAngle = fSunAngle;
		}
		else
		{
			rfShadowSunAngle = XM_2PI - fSunAngle;
		}
		rGlobalLayout.fShadowDirectionMultiplier = 1.0f;

		rGlobalLayout.iShadowElevationSize = static_cast<int32_t>(fShadowElevationTextureSizeWidth);
		rGlobalLayout.iShadowIncrement = 1;
		rGlobalLayout.iShadowStartOffset = 0;
	}
	else
	{
		f4ShadowAreaExtra.x -= fHalfWidth;

		rGlobalLayout.fShadowWidthScale = -fWorldTexelX;
		rfShadowSunAngle = fSunAngle >= XM_PI ? fSunAngle - XM_PI : XM_PI - fSunAngle;
		rGlobalLayout.fShadowDirectionMultiplier = -1.0f;

		rGlobalLayout.iShadowElevationSize = 0; // Each corner sample blends two columns, so ending at 0 still reaches column 0, mirroring the eastward march.
		rGlobalLayout.iShadowIncrement = -1;
		rGlobalLayout.iShadowStartOffset = static_cast<int32_t>(fShadowElevationTextureSizeWidth - fShadowTextureSizeWidth); // Elevation extension half-width, from real extents.
	}
	rGlobalLayout.f4ShadowAreaExtra = f4ShadowAreaExtra;
}

static void XM_CALLCONV PopulateShadowParameters(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, float fSunAngle, float fDayPercent, float fNoonPercent, FXMVECTOR vecSunMoonNormal, FXMVECTOR vecAmbientColor)
{
	VkExtent3D vkShadowTextureExtent = gpTextureManager->mRenderTargetTextures.mShadowTexture.mInfo.vkExtent3D;
	float fShadowTextureSizeWidth = static_cast<float>(vkShadowTextureExtent.width);
	float fShadowTextureSizeHeight = static_cast<float>(vkShadowTextureExtent.height);
	// 1.5x-wide elevation texture: read the created extent so the width factor and the extra area have a single owner
	// at the allocation site (RenderTargetTextures::CreateShadowTextures), like the shadow extent read just above.
	float fShadowElevationTextureSizeWidth = static_cast<float>(gpTextureManager->mRenderTargetTextures.mShadowElevationTexture.mInfo.vkExtent3D.width);

	float fShadowNoon = std::pow(fDayPercent, gShadowFeatherPower.mfCurrent);
	float fShadowEvening = 1.0f - fShadowNoon;
	float fOffsetNoon = std::pow(fNoonPercent, 2.0f);

	rGlobalLayout.fShadowFeather = 1.0f / (fShadowNoon * gShadowFeatherNoon.mfCurrent + fShadowEvening * gShadowFeatherSunset.mfCurrent);
	// fShadowNoonOffset contributes to fShadowAngleOffsetSum after the sun extension resolves the shadow sun angle.
	float fShadowNoonOffset = fOffsetNoon * gShadowFeatherNoonOffset.mfCurrent;

	float fShadowDistanceFalloff = gShadowDistanceFalloff.mfCurrent;
	rGlobalLayout.fShadowDistanceFalloff = fShadowDistanceFalloff;
	rGlobalLayout.fShadowDistanceFalloffInverse = 1.0f / fShadowDistanceFalloff;

	// Separable Gaussian blur kernel precomputed for ShadowBlurH/V: the kernel is symmetric, so store the
	// half-kernel [0, radius] and the reciprocal of the full-span weight sum (center counts once, each side twice).
	float fShadowBlurSigma = gShadowBlurSigma.mfCurrent;
	float fShadowBlurWeightSum = 0.0f;
	for (int64_t i = 0; i <= shaders::kiShadowBlurRadius; ++i)
	{
		float fNormalizedOffset = static_cast<float>(i) / fShadowBlurSigma;
		float fWeight = std::exp(-0.5f * fNormalizedOffset * fNormalizedOffset);
		rGlobalLayout.pfShadowBlurWeights[i] = fWeight;
		fShadowBlurWeightSum += (i == 0) ? fWeight : 2.0f * fWeight;
	}
	rGlobalLayout.fShadowBlurWeightSumInverse = 1.0f / fShadowBlurWeightSum;

	// ObjectShadowsBlurH/V read a radius-scaled Gaussian half-kernel normalized over the full span.
	// The weights are staged locally because the uniform layout is write-only.
	float fObjectShadowsBlurSigma = gObjectShadowsBlurSigma.mfCurrent;
	int64_t iObjectShadowsBlurRadius = std::lround(fDayPercent * gObjectShadowsBlurRadiusNoon.mfCurrent + (1.0f - fDayPercent) * gObjectShadowsBlurRadiusSunset.mfCurrent);
	float pfObjectShadowsBlurWeights[shaders::kiMaxObjectShadowsBlurRadius + 1] {};
	float fObjectShadowsBlurWeightSum = 0.0f;
	for (int64_t i = 0; i <= iObjectShadowsBlurRadius; ++i)
	{
		float fNormalizedOffset = static_cast<float>(i) * fObjectShadowsBlurSigma / static_cast<float>(iObjectShadowsBlurRadius);
		float fWeight = std::exp(-0.5f * fNormalizedOffset * fNormalizedOffset);
		pfObjectShadowsBlurWeights[i] = fWeight;
		fObjectShadowsBlurWeightSum += (i == 0) ? fWeight : 2.0f * fWeight;
	}
	for (int64_t i = 0; i <= iObjectShadowsBlurRadius; ++i)
	{
		rGlobalLayout.pfObjectShadowsBlurWeights[i] = pfObjectShadowsBlurWeights[i] / fObjectShadowsBlurWeightSum;
	}
	rGlobalLayout.iObjectShadowsBlurRadius = static_cast<int32_t>(iObjectShadowsBlurRadius);
	rGlobalLayout.fObjectShadowsTerrainShadowFadeInverse = 1.0f / gObjectShadowsTerrainShadowFade.mfCurrent;
	rGlobalLayout.fObjectShadowsUnderwaterFadeInverse = 1.0f / gObjectShadowsUnderwaterFade.mfCurrent;
	float fObjectShadowsIntensity = fDayPercent * gObjectShadowsNoon.mfCurrent + (1.0f - fDayPercent) * gObjectShadowsSunset.mfCurrent;
	rGlobalLayout.fObjectShadowsIntensity = fObjectShadowsIntensity * std::pow(fDayPercent, 0.1f);
	// fShadowSunsetOffset contributes to fShadowAngleOffsetSum after the sun extension resolves the shadow sun angle.
	float fShadowSunsetOffset = fShadowEvening * gShadowFeatherSunsetOffset.mfCurrent;

	PopulateShadowStretch(rGlobalLayout, fSunAngle, vecSunMoonNormal);
	// fShadowAffectAmbient and the two f4AmbientColor products (SunLighting ambient split) are uniform-only;
	// fold the split here where both fShadowAffectAmbient and the finished ambient color are CPU-local.
	float fShadowAffectAmbient = std::pow(fDayPercent, 0.25f) * gShadowAffectAmbient.mfCurrent;
	rGlobalLayout.fShadowAffectAmbient = fShadowAffectAmbient;
	XMStoreFloat4(&rGlobalLayout.f4AmbientUnshadowed, XMVectorScale(vecAmbientColor, 1.0f - fShadowAffectAmbient));
	XMStoreFloat4(&rGlobalLayout.f4AmbientShadowed, XMVectorScale(vecAmbientColor, fShadowAffectAmbient));

	rGlobalLayout.f2ShadowTextureSizeInverse.x = 1.0f / fShadowTextureSizeWidth;
	rGlobalLayout.f2ShadowTextureSizeInverse.y = 1.0f / fShadowTextureSizeHeight;
	rGlobalLayout.f2ShadowElevationTextureSizeInverse.x = 1.0f / fShadowElevationTextureSizeWidth;
	rGlobalLayout.f2ShadowElevationTextureSizeInverse.y = 1.0f / fShadowTextureSizeHeight; // Elevation texture shares the shadow texture's height.

	float fShadowHeightFadeTop = gShadowHeightFadeTop.mfCurrent;
	float fShadowHeightFadeBottom = gShadowHeightFadeBottom.mfCurrent;
	rGlobalLayout.fShadowHeightFadeBottom = fShadowHeightFadeBottom;
	// Fade top is [0,20] and bottom is [-30,0], so the range is nonnegative; top == bottom == 0 yields +inf, which Shadow.comp's final clamp
	// absorbs.
	rGlobalLayout.fShadowHeightFadeRangeInverse = 1.0f / (fShadowHeightFadeTop - fShadowHeightFadeBottom);

	float fWorldTexelX = 0.0f;
	float fFullWidth = 0.0f;
	XMFLOAT4 f4ShadowArea {};
	PopulateShadowArea(iCommandBuffer, rGlobalLayout, fShadowTextureSizeWidth, fShadowTextureSizeHeight, fWorldTexelX, fFullWidth, f4ShadowArea);
	PopulateObjectShadowsArea(iCommandBuffer, rGlobalLayout);

	float fShadowSunAngle = 0.0f;
	PopulateShadowSunExtension(rGlobalLayout, f4ShadowArea, fSunAngle, fWorldTexelX, fFullWidth, fShadowElevationTextureSizeWidth, fShadowTextureSizeWidth, fShadowSunAngle);

	// Shadow.comp's per-occluder feather term uses the sum of the shadow sun angle and noon/sunset offsets.
	rGlobalLayout.fShadowAngleOffsetSum = fShadowSunAngle + fShadowNoonOffset + fShadowSunsetOffset;

	// Shadow night-gate timing is independent of the moon-color envelope.
	// Shadow night-gate envelope — drives fShadowMoonMultiplier (Shadow.comp output scaling).
	rGlobalLayout.fShadowMoonMultiplier = std::lerp(1.0f, gSunMoonShadowNightMultiplier.mfCurrent, ComputeNightEnvelope(fSunAngle, gSunMoonShadowSunsetStart.mfCurrent, gSunMoonShadowSunsetEnd.mfCurrent, gSunMoonShadowSunriseStart.mfCurrent, gSunMoonShadowSunriseEnd.mfCurrent));
}

static void PopulateTerrainParameters(shaders::GlobalLayout& rGlobalLayout, float fDayPercent, float fNoonPercent)
{
	// Terrain. Heightmap pixel values carry absolute meters directly, so the shader applies no
	// height/depth multiplier.
	rGlobalLayout.fIslandAmbientOcclusion = fNoonPercent * gIslandAmbientOcclusion.mfCurrent;

	// PopulateSunMoonDirection folds fTerrainSnowBlend into f4TerrainSnowSunNormal.
	rGlobalLayout.fTerrainSnowAmbientOcclusionExclusion = gTerrainSnowAmbientOcclusionExclusion.mfCurrent;
	float fRenderFraming = engine::gpCamera->RenderFraming();
	float fTerrainDetailNormalsMultiplier = engine::LerpAtHeight(fRenderFraming, gTerrainDetailNormalsMultiplier);
	float fTerrainMacroBreakupMultiplier = engine::LerpAtHeight(fRenderFraming, gTerrainMacroBreakupMultiplier);

	rGlobalLayout.fTerrainRockSize = gTerrainRockSize.mfCurrent;
	rGlobalLayout.fTerrainRockBlend = gTerrainRockBlend.mfCurrent;
	rGlobalLayout.fTerrainRockNormalsSizeOne = gTerrainRockNormalsSizeOne.mfCurrent;
	rGlobalLayout.fTerrainRockNormalsSizeTwo = gTerrainRockNormalsSizeTwo.mfCurrent;
	rGlobalLayout.fTerrainRockNormalsSizeThree = gTerrainRockNormalsSizeThree.mfCurrent;
	rGlobalLayout.fTerrainRockNormalsBlend = fTerrainDetailNormalsMultiplier * gTerrainRockNormalsBlend.mfCurrent;

	rGlobalLayout.fTerrainBeachSandSize = gTerrainBeachSandSize.mfCurrent;
	rGlobalLayout.fTerrainBeachSandBlend = gTerrainBeachSandBlend.mfCurrent;
	rGlobalLayout.fTerrainBeachNormalsSizeOne = gTerrainBeachNormalsSizeOne.mfCurrent;
	rGlobalLayout.fTerrainBeachNormalsSizeTwo = gTerrainBeachNormalsSizeTwo.mfCurrent;
	rGlobalLayout.fTerrainBeachNormalsSizeThree = gTerrainBeachNormalsSizeThree.mfCurrent;
	rGlobalLayout.fTerrainBeachNormalsBlend = std::max(fDayPercent * fDayPercent, 0.25f) * gTerrainBeachNormalsBlend.mfCurrent * fTerrainDetailNormalsMultiplier;

	bool bBreakRepetition = gBreakRepetition.Get<bool>();
	rGlobalLayout.fTerrainPatchWeightThreshold = gTerrainPatchWeightThreshold.mfCurrent;
	uint32_t uiTerrainPatchBlendMask = 0;
	if (bBreakRepetition)
	{
		if (gTerrainRockPatchBlendEnabled.Get<bool>())
		{
			uiTerrainPatchBlendMask |= shaders::kuiTerrainPatchBlendRockBit;
		}
		if (gTerrainBeachPatchBlendEnabled.Get<bool>())
		{
			uiTerrainPatchBlendMask |= shaders::kuiTerrainPatchBlendBeachBit;
		}
		if (gTerrainGrassPatchBlendEnabled.Get<bool>())
		{
			uiTerrainPatchBlendMask |= shaders::kuiTerrainPatchBlendGrassBit;
		}
		if (gTerrainSoilPatchBlendEnabled.Get<bool>())
		{
			uiTerrainPatchBlendMask |= shaders::kuiTerrainPatchBlendSoilBit;
		}
		if (gTerrainMacroBreakupPatchBlendEnabled.Get<bool>())
		{
			uiTerrainPatchBlendMask |= shaders::kuiTerrainPatchBlendMacroBreakupBit;
		}
	}
	rGlobalLayout.uiTerrainPatchBlendMask = uiTerrainPatchBlendMask;

	auto PopulateNormalIndices = [](std::span<uint32_t, 3> indices, int64_t iStyleIndex, common::crc_t selectedNormalCrc, common::crc_t defaultNormalOneCrc, common::crc_t defaultNormalTwoCrc)
	{
		uint32_t uiNormal0 = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(selectedNormalCrc));
		indices[0] = uiNormal0;
		indices[1] = iStyleIndex == 0 ? static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(defaultNormalOneCrc)) : uiNormal0;
		indices[2] = iStyleIndex == 0 ? static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(defaultNormalTwoCrc)) : uiNormal0;
	};

	int64_t iRockIndex = gTerrainRockTexture.GetIndex();
	const XMFLOAT3A& rf3RockMeanColor = TextureManager::kpf3TerrainRockMeanColors[iRockIndex];
	rGlobalLayout.f3TerrainRockMeanColor.x = rf3RockMeanColor.x;
	rGlobalLayout.f3TerrainRockMeanColor.y = rf3RockMeanColor.y;
	rGlobalLayout.f3TerrainRockMeanColor.z = rf3RockMeanColor.z;
	rGlobalLayout.uiTerrainRockTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(TextureManager::kpTerrainRockCrcs[iRockIndex]));
	PopulateNormalIndices(rGlobalLayout.puiTerrainRockNormalTextureIndices, iRockIndex, TextureManager::kpTerrainRockNormalCrcs[iRockIndex], data::kTexturesTerrainBC5RockNormal2jpgCrc, data::kTexturesTerrainBC5RockNormal4jpgCrc);

	int64_t iBeachIndex = gTerrainBeachTexture.GetIndex();
	rGlobalLayout.fTerrainBeachMeanLuminance = TextureManager::kpfTerrainBeachMeanLuminances[iBeachIndex];
	rGlobalLayout.uiTerrainBeachTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(TextureManager::kpTerrainBeachCrcs[iBeachIndex]));
	PopulateNormalIndices(rGlobalLayout.puiTerrainBeachNormalTextureIndices, iBeachIndex, TextureManager::kpTerrainBeachNormalCrcs[iBeachIndex], data::kTexturesTerrainBC5SandNormal1pngCrc, data::kTexturesTerrainBC5SandNormal2pngCrc);

	int64_t iGrassIndex = gTerrainGrassTexture.GetIndex();
	const XMFLOAT3A& rf3GrassMeanColor = TextureManager::kpf3TerrainGrassMeanColors[iGrassIndex];
	rGlobalLayout.f3TerrainGrassMeanColor.x = rf3GrassMeanColor.x;
	rGlobalLayout.f3TerrainGrassMeanColor.y = rf3GrassMeanColor.y;
	rGlobalLayout.f3TerrainGrassMeanColor.z = rf3GrassMeanColor.z;
	rGlobalLayout.uiTerrainGrassTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(TextureManager::kpTerrainGrassCrcs[iGrassIndex]));
	rGlobalLayout.uiTerrainGrassNormalTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(TextureManager::kpTerrainGrassNormalCrcs[iGrassIndex]));

	int64_t iSoilIndex = gTerrainSoilTexture.GetIndex();
	const XMFLOAT3A& rf3SoilMeanColor = TextureManager::kpf3TerrainSoilMeanColors[iSoilIndex];
	rGlobalLayout.f3TerrainSoilMeanColor.x = rf3SoilMeanColor.x;
	rGlobalLayout.f3TerrainSoilMeanColor.y = rf3SoilMeanColor.y;
	rGlobalLayout.f3TerrainSoilMeanColor.z = rf3SoilMeanColor.z;
	rGlobalLayout.uiTerrainSoilTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(TextureManager::kpTerrainSoilCrcs[iSoilIndex]));
	rGlobalLayout.uiTerrainSoilNormalTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(TextureManager::kpTerrainSoilNormalCrcs[iSoilIndex]));
	float fTerrainMaskHeightSharpness = gTerrainMaskHeightSharpness.mfCurrent;
	rGlobalLayout.fTerrainMaskHeightSharpness = fTerrainMaskHeightSharpness;
	rGlobalLayout.fTerrainMaskHeightDepth = 1.0f / (1.0f + 4.0f * fTerrainMaskHeightSharpness);
	rGlobalLayout.fTerrainVegetationGreennessThreshold = gTerrainVegetationGreennessThreshold.mfCurrent;
	rGlobalLayout.fTerrainVegetationSlopeCutoff = gTerrainVegetationSlopeCutoff.mfCurrent;
	rGlobalLayout.fTerrainGrassDetailBlend = fTerrainDetailNormalsMultiplier * gTerrainGrassDetailBlend.mfCurrent;
	rGlobalLayout.fTerrainGrassNormalBlend = fTerrainDetailNormalsMultiplier * gTerrainGrassNormalBlend.mfCurrent;
	rGlobalLayout.fTerrainGrassDetailScale = gTerrainGrassDetailScale.mfCurrent;
	rGlobalLayout.fTerrainSoilDetailBlend = fTerrainDetailNormalsMultiplier * gTerrainSoilDetailBlend.mfCurrent;
	rGlobalLayout.fTerrainSoilNormalBlend = fTerrainDetailNormalsMultiplier * gTerrainSoilNormalBlend.mfCurrent;
	rGlobalLayout.fTerrainSoilDetailScale = gTerrainSoilDetailScale.mfCurrent;
	rGlobalLayout.fTerrainMacroBreakupBlend = fTerrainMacroBreakupMultiplier * gTerrainMacroBreakupBlend.mfCurrent;
	float fTerrainMacroBreakupScale = gTerrainMacroBreakupScale.mfCurrent;
	rGlobalLayout.fTerrainMacroBreakupScale = fTerrainMacroBreakupScale;
	rGlobalLayout.fTerrainMacroBreakupScaleHigh = 2.17f * fTerrainMacroBreakupScale;
}

LatticeReport PopulatePatchLattice(shaders::PatchLatticeLayout& rLattice, double fFrequency, uint32_t uiSeed)
{
	static constexpr double kfMinimumExponent = -6.0;
	static constexpr double kfMaximumExponent = 15.0;
	LatticeReport report {};
	if (fFrequency > 0.0)
	{
		double fBasisLength = std::hypot(static_cast<double>(kCellDirections.f2BasisQ.x), static_cast<double>(kCellDirections.f2BasisQ.y));
		report.iExponent = static_cast<int32_t>(std::clamp(std::floor(std::log2(fBasisLength * fFrequency) + 0.5), kfMinimumExponent, kfMaximumExponent));
	}

	// A coarse lattice (k < 0) steps 2^-k cells: vertex identities count from each camera cell index's floor quotient by
	// 2^-k, and the shader's lattice position adds the remainder times 2^k (exact in float). C++20 >> floors a negative
	// index. Otherwise the anchor is the camera cell itself and the remainder 0.
	int64_t iShift = std::max(-report.iExponent, 0);
	auto Split = [&](int32_t iCell, uint32_t& ruiAnchor, float& rfRemainder)
	{
		int64_t iQuotient = static_cast<int64_t>(iCell) >> iShift;
		ruiAnchor = static_cast<uint32_t>(iQuotient);
		rfRemainder = static_cast<float>(std::ldexp(static_cast<double>(static_cast<int64_t>(iCell) - (iQuotient << iShift)), report.iExponent));
	};
	GridCoord cameraCoordinate = engine::gpCamera->mBasisCoordinate;
	Split(cameraCoordinate.iQ, report.puiAnchor[0], report.f2Remainder.x);
	Split(cameraCoordinate.iR, report.puiAnchor[1], report.f2Remainder.y);

	rLattice.iExponent = report.iExponent;
	rLattice.uiSeed = static_cast<uint32_t>(common::RandomEngine(static_cast<uint64_t>(uiSeed) << 32 | static_cast<uint32_t>(report.iExponent)).State() >> 32);
	rLattice.puiAnchor[0] = report.puiAnchor[0];
	rLattice.puiAnchor[1] = report.puiAnchor[1];
	rLattice.f2Remainder.x = report.f2Remainder.x;
	rLattice.f2Remainder.y = report.f2Remainder.y;
	return report;
}

void RenderFrameGlobal(int64_t iCommandBuffer, std::chrono::duration<double> currentTime)
{
	RenderLightingGlobal(iCommandBuffer);
	RenderSmokeGlobal(iCommandBuffer);
	RenderWindGlobal(iCommandBuffer);

	float fSunAngle = static_cast<game::Camera&>(*engine::gpCamera).SunAngle();

	shaders::GlobalLayout& rGlobalLayout = *reinterpret_cast<shaders::GlobalLayout*>(&gpBufferManager->mGlobalLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory[0]);

	float fElapsedTime = static_cast<float>(currentTime.count());
	rGlobalLayout.fElapsedTime = fElapsedTime;
	// Smoke swirl time offset (SmokeSpread): a circle of radius 4 noise UV at 0.01 rad/s, moving at 0.04 noise UV/s.
	float fSmokeSwirlTime = 0.01f * fElapsedTime;
	float fSmokeSwirlTimeOffsetX = 2.0f * (-1.0f + 2.0f * std::sin(fSmokeSwirlTime));
	float fSmokeSwirlTimeOffsetY = 2.0f * (-1.0f + 2.0f * std::cos(fSmokeSwirlTime));
	rGlobalLayout.f2SmokeSwirlTimeOffset.x = fSmokeSwirlTimeOffsetX;
	rGlobalLayout.f2SmokeSwirlTimeOffset.y = fSmokeSwirlTimeOffsetY;
	float fSmokeWindTime = 0.5f * fElapsedTime;
	rGlobalLayout.f2SmokeWindTimeOffset.x = std::sin(fSmokeWindTime);
	rGlobalLayout.f2SmokeWindTimeOffset.y = std::cos(fSmokeWindTime);
	// Smoke curl time offset (SmokeCurlOffset): the swirl offset scaled by kfSmokeCurlTimeScale to 0.001 noise UV/s,
	// about one glass feature per 10 s at Smoke Curl Speed 1.
	static constexpr float kfSmokeCurlTimeScale = 0.025f;
	float fSmokeCurlTimeOffsetScale = gSmokeCurlSpeed.mfCurrent * kfSmokeCurlTimeScale;
	rGlobalLayout.f2SmokeCurlTimeOffset.x = fSmokeSwirlTimeOffsetX * fSmokeCurlTimeOffsetScale;
	rGlobalLayout.f2SmokeCurlTimeOffset.y = fSmokeSwirlTimeOffsetY * fSmokeCurlTimeOffsetScale;
	float fBaseHeight = game::kfBaseHeightMeters;
	rGlobalLayout.fBaseHeight = fBaseHeight;
	rGlobalLayout.fBaseHeightInverse = 1.0f / std::max(fBaseHeight, 0.001f);
	rGlobalLayout.fAspectRatioInverse = 1.0f / gpSwapchainManager->mfAspectRatio;

	XMFLOAT4A f4CameraPositionGlobal {};
	XMStoreFloat4A(&f4CameraPositionGlobal, engine::gpCamera->mVecPosition);
	rGlobalLayout.f2CameraPosition.x = f4CameraPositionGlobal.x;
	rGlobalLayout.f2CameraPosition.y = f4CameraPositionGlobal.y;
	rGlobalLayout.f4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	PopulateAreaToUv(rGlobalLayout.visibleAreaToUv, engine::gpCamera->mf4RenderVisibleArea);
	// Analytic inverse of the float basis the cell centers use, in double: columns (r.y, -q.y) and (-r.x, q.x) over det.
	double fBasisQX = static_cast<double>(kCellDirections.f2BasisQ.x);
	double fBasisQY = static_cast<double>(kCellDirections.f2BasisQ.y);
	double fBasisRX = static_cast<double>(kCellDirections.f2BasisR.x);
	double fBasisRY = static_cast<double>(kCellDirections.f2BasisR.y);
	double fBasisDeterminantInverse = 1.0 / (fBasisQX * fBasisRY - fBasisRX * fBasisQY);
	rGlobalLayout.f4PatchInverseBasis = {static_cast<float>(fBasisRY * fBasisDeterminantInverse), static_cast<float>(-fBasisQY * fBasisDeterminantInverse), static_cast<float>(-fBasisRX * fBasisDeterminantInverse), static_cast<float>(fBasisQX * fBasisDeterminantInverse)};
	rGlobalLayout.fPatchWeightThreshold = gPatchWeightThreshold.mfCurrent;

	float fDayPercent = 0.0f;
	float fNoonPercent = 0.0f;
	XMVECTOR vecSunMoonNormal = XMVectorZero();
	XMVECTOR vecAmbientColor = XMVectorZero();
	PopulateSunAndLighting(rGlobalLayout, fSunAngle, fDayPercent, fNoonPercent, vecSunMoonNormal, vecAmbientColor);
	PopulateShadowParameters(iCommandBuffer, rGlobalLayout, fSunAngle, fDayPercent, fNoonPercent, vecSunMoonNormal, vecAmbientColor);
	PopulateTerrainParameters(rGlobalLayout, fDayPercent, fNoonPercent);
	PopulateWaterParameters(rGlobalLayout, fSunAngle, fDayPercent, currentTime);

	rGlobalLayout.fDebugTextureIndex = gDebugTextureIndex.mfCurrent;
	rGlobalLayout.fDebugTextureFormat = static_cast<float>(gpTextureManager->mRenderTargetTextures.mpiDebugTextureFormats[static_cast<int64_t>(gDebugTextureIndex.mfCurrent)]);
	rGlobalLayout.fDebugTextureLinearRange = gMiscDebugTextureLinearRange.mfCurrent;

	float fSeaFloorElevation = gpIslandTerrain->mfSeaFloorElevation;
	rGlobalLayout.fSeaFloorElevation = fSeaFloorElevation;
	rGlobalLayout.fSeaFloorElevationInverse = 1.0f / fSeaFloorElevation;
	// Zero-out line Terrain.vert uses to sink each island's submerged verts to the sea floor. Single source
	// of truth = the same constant DataPacker bakes the valid-area hull / texture masking from.
	rGlobalLayout.fUnderwaterMaskThreshold = common::kfUnderwaterMaskThresholdMeters;
	float fHigh = 0.0f;
	for (const auto& [rCrc, rIsland] : gpIslandTerrain->mIslands)
	{
		if (rIsland.bGpuResident)
		{
			fHigh = std::max(fHigh, rIsland.fWorldElevationMeters);
		}
	}
	rGlobalLayout.fDebugTerrainElevationHigh = fHigh;
}

} // namespace engine

#endif // defined(BT_CLIENT)
