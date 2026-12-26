#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/ExplosionWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/HeightLerpWrapperQuartet.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/MiscWrappersBase.h"
#include "Ui/PbrWrappersBase.h"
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
float ComputeNightEnvelope(float fSunAngle, float fRiseStart, float fRiseEnd, float fSetStart, float fSetEnd)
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
	// snow sun-normal tilt (gTerrainSnowBlend * normal) and Water.frag's skybox biased sun normal.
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
	XMStoreFloat4(&rGlobalLayout.f4WaterAmbientFloor, XMVectorScale(vecAmbient, gWaterAmbientFloor.mfCurrent));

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
	// products include Object intensity and gPbrSun. IBL specular uses separate gPbrIblSpecular * unscaled Rec.709 luminance / gPbrDayBrightness
	// so it stays linear in gPbrSun. The division by gPbrDayBrightness is intentionally unguarded.
	XMVECTOR vecRecommendation709 = XMVectorSet(0.2126f, 0.7152f, 0.0722f, 0.0f);
	float fPhysicallyBasedRenderingSun = gPbrSun.mfCurrent;
	float fPhysicallyBasedRenderingImageBasedLightingSpecular = gPbrIblSpecular.mfCurrent / gPbrDayBrightness.mfCurrent;
	XMVECTOR vecPhysicallyBasedRenderingSunColorObjects = XMVectorScale(vecSunMoon, fSunIntensityObjects * fPhysicallyBasedRenderingSun);
	XMVECTOR vecPhysicallyBasedRenderingMoonColorObjects = XMVectorScale(vecMoon, fMoonIntensityObjects * fPhysicallyBasedRenderingSun);
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingSunColorObjects, vecPhysicallyBasedRenderingSunColorObjects);
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingMoonColorObjects, vecPhysicallyBasedRenderingMoonColorObjects);
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingSunColorObjectsImageBasedLighting, XMVectorScale(vecPhysicallyBasedRenderingSunColorObjects, XMVectorGetX(XMVector3Dot(vecSunMoon, vecRecommendation709)) * fPhysicallyBasedRenderingImageBasedLightingSpecular));
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingMoonColorObjectsImageBasedLighting, XMVectorScale(vecPhysicallyBasedRenderingMoonColorObjects, XMVectorGetX(XMVector3Dot(vecMoon, vecRecommendation709)) * fPhysicallyBasedRenderingImageBasedLightingSpecular));
	XMStoreFloat4(&rGlobalLayout.f4PhysicallyBasedRenderingAmbientColorObjectsImageBasedLighting, XMVectorScale(vecAmbient, gPbrIblDiffuse.mfCurrent * gPbrIblAmbient.mfCurrent));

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
	// Smoke lighting multiplier folded with the time-of-day multiplier just above (AddSmoke).
	rGlobalLayout.fSmokeLightingCombinedMultiplier = gCombineDirectionalEnabled.Get<bool>() ? fLightingTimeOfDayMultiplier * gSmokeLightingMultiplier.mfCurrent : 0.0f;
	rGlobalLayout.fLightingTerrain = gLightingTerrain.mfCurrent * fLightingTimeOfDayMultiplier;
	rGlobalLayout.fLightingObjects = gpGraphics->mFlags & GraphicsFlags::kDrawModelsOverWorld ? 0.0f : fLightingTimeOfDayMultiplier * gLightingObjects.mfCurrent * gPbrLighting.mfCurrent * gPbrDayBrightness.mfCurrent;
	rGlobalLayout.fLightingWaterReflectedAmount = gCombineAmbientEnabled.Get<bool>() ? fLightingTimeOfDayMultiplier * gLightingWaterReflectedAmount.mfCurrent : 0.0f;
	rGlobalLayout.fLightingWaterIntensity = gCombineDirectionalEnabled.Get<bool>() ? fLightingTimeOfDayMultiplier * gLightingWaterIntensity.mfCurrent : 0.0f;
	rGlobalLayout.fLightingWaterAmbientIntensity = gCombineAmbientEnabled.Get<bool>() ? fLightingTimeOfDayMultiplier * gLightingWaterAmbientIntensity.mfCurrent : 0.0f;
	rGlobalLayout.fLightingWaterSkyboxOne = std::lerp(std::lerp(gLightingWaterSkyboxOneSunrise.mfCurrent, gLightingWaterSkyboxOne.mfCurrent, rfNoonPercent), gLightingWaterSkyboxOneNight.mfCurrent, MoonAmount(fSunAngle));
	// Skybox normal soften blends a sunrise/sunset (low-sun) value toward a noon value by the noon feather (1 at solar noon, 0 toward both horizons / night).
	rGlobalLayout.fLightingWaterSkyboxOneNormalSoften = std::lerp(gLightingWaterSkyboxOneNormalSoftenSunrise.mfCurrent, gLightingWaterSkyboxOneNormalSoftenNoon.mfCurrent, rfNoonPercent);
	rGlobalLayout.fLightingWaterSkyboxTwoNormalSoften = std::lerp(gLightingWaterSkyboxTwoNormalSoftenSunrise.mfCurrent, gLightingWaterSkyboxTwoNormalSoftenNoon.mfCurrent, rfNoonPercent);
	rGlobalLayout.fLightingWaterSkyboxThreeNormalSoften = std::lerp(gLightingWaterSkyboxThreeNormalSoftenSunrise.mfCurrent, gLightingWaterSkyboxThreeNormalSoftenNoon.mfCurrent, rfNoonPercent);
}

static void PopulateTerrainParameters(shaders::GlobalLayout& rGlobalLayout, float fDayPercent, float fNoonPercent)
{
	// Terrain. Heightmap pixel values carry absolute meters directly, so the shader applies no
	// height/depth multiplier.
	rGlobalLayout.fIslandAmbientOcclusion = fNoonPercent * gIslandAmbientOcclusion.mfCurrent;

	// PopulateSunMoonDirection folds gTerrainSnowBlend into f4TerrainSnowSunNormal.
	rGlobalLayout.fTerrainSnowAmbientOcclusionExclusion = gTerrainSnowAmbientOcclusionExclusion.mfCurrent;
	float fRenderFraming = engine::gpCamera->RenderFraming();
	float fTerrainDetailNormalsMultiplier = engine::LerpAtHeight(fRenderFraming, gTerrainDetailNormalsMultiplier);
	float fTerrainMacroBreakupMultiplier = engine::LerpAtHeight(fRenderFraming, gTerrainMacroBreakupMultiplier);
	float fTerrainCanopyNormalMultiplier = engine::LerpAtHeight(fRenderFraming, gTerrainCanopyNormalMultiplier);

	shaders::TerrainMultiNormalDetailLayerLayout& rRockDetail = rGlobalLayout.terrainRockDetail;
	rRockDetail.fAlbedoScale = gTerrainRockSize.mfCurrent;
	rRockDetail.fAlbedoBlend = gTerrainRockBlend.mfCurrent;
	rRockDetail.pfNormalScales[0] = gTerrainRockNormalsSizeOne.mfCurrent;
	rRockDetail.pfNormalScales[1] = gTerrainRockNormalsSizeTwo.mfCurrent;
	rRockDetail.pfNormalScales[2] = gTerrainRockNormalsSizeThree.mfCurrent;
	rRockDetail.fNormalBlend = fTerrainDetailNormalsMultiplier * gTerrainRockNormalsBlend.mfCurrent;

	shaders::TerrainMultiNormalDetailLayerLayout& rBeachDetail = rGlobalLayout.terrainBeachDetail;
	rBeachDetail.fAlbedoScale = gTerrainBeachSandSize.mfCurrent;
	rBeachDetail.fAlbedoBlend = gTerrainBeachSandBlend.mfCurrent;
	rBeachDetail.pfNormalScales[0] = gTerrainBeachNormalsSizeOne.mfCurrent;
	rBeachDetail.pfNormalScales[1] = gTerrainBeachNormalsSizeTwo.mfCurrent;
	rBeachDetail.pfNormalScales[2] = gTerrainBeachNormalsSizeThree.mfCurrent;
	rBeachDetail.fNormalBlend = std::max(fDayPercent * fDayPercent, 0.25f) * gTerrainBeachNormalsBlend.mfCurrent * fTerrainDetailNormalsMultiplier;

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

	auto PopulateStyle = [](auto& rDetail, const TerrainStyleEntry& rStyle)
	{
		rDetail.f3MeanColor.x = rStyle.f3MeanColor.x;
		rDetail.f3MeanColor.y = rStyle.f3MeanColor.y;
		rDetail.f3MeanColor.z = rStyle.f3MeanColor.z;
		rDetail.uiAlbedoTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(rStyle.albedoCrc));
	};

	int64_t iRockIndex = gTerrainRockTexture.GetIndex();
	const TerrainStyleEntry& rRockStyle = TextureManager::kpTerrainRockStyles[iRockIndex];
	PopulateStyle(rRockDetail, rRockStyle);
	PopulateNormalIndices(rRockDetail.puiNormalTextureIndices, iRockIndex, rRockStyle.normalCrc, data::kTexturesTerrainBC5RockNormal2jpgCrc, data::kTexturesTerrainBC5RockNormal4jpgCrc);

	int64_t iBeachIndex = gTerrainBeachTexture.GetIndex();
	const TerrainStyleEntry& rBeachStyle = TextureManager::kpTerrainBeachStyles[iBeachIndex];
	PopulateStyle(rBeachDetail, rBeachStyle);
	PopulateNormalIndices(rBeachDetail.puiNormalTextureIndices, iBeachIndex, rBeachStyle.normalCrc, data::kTexturesTerrainBC5SandNormal1pngCrc, data::kTexturesTerrainBC5SandNormal2pngCrc);

	shaders::TerrainDetailLayerLayout& rGrassDetail = rGlobalLayout.terrainGrassDetail;
	const TerrainStyleEntry& rGrassStyle = TextureManager::kpTerrainGrassStyles[gTerrainGrassTexture.GetIndex()];
	PopulateStyle(rGrassDetail, rGrassStyle);
	rGrassDetail.uiNormalTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(rGrassStyle.normalCrc));
	rGrassDetail.fDetailScale = gTerrainGrassDetailScale.mfCurrent;
	rGrassDetail.fDetailBlend = fTerrainDetailNormalsMultiplier * gTerrainGrassDetailBlend.mfCurrent;
	rGrassDetail.fNormalBlend = fTerrainDetailNormalsMultiplier * gTerrainGrassNormalBlend.mfCurrent;

	shaders::TerrainDetailLayerLayout& rSoilDetail = rGlobalLayout.terrainSoilDetail;
	const TerrainStyleEntry& rSoilStyle = TextureManager::kpTerrainSoilStyles[gTerrainSoilTexture.GetIndex()];
	PopulateStyle(rSoilDetail, rSoilStyle);
	rSoilDetail.uiNormalTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(rSoilStyle.normalCrc));
	rSoilDetail.fDetailScale = gTerrainSoilDetailScale.mfCurrent;
	rSoilDetail.fDetailBlend = fTerrainDetailNormalsMultiplier * gTerrainSoilDetailBlend.mfCurrent;
	rSoilDetail.fNormalBlend = fTerrainDetailNormalsMultiplier * gTerrainSoilNormalBlend.mfCurrent;

	rGlobalLayout.uiTerrainNoiseTextureIndex = static_cast<uint32_t>(gpTextureManager->mTextureDescriptors.CrcToIndex(TextureManager::kpNoiseTextureCrcs[gTerrainMacroBreakupNoiseTexture.GetIndex()]));
	float fTerrainMaskHeightSharpness = gTerrainMaskHeightSharpness.mfCurrent;
	rGlobalLayout.fTerrainMaskHeightSharpness = fTerrainMaskHeightSharpness;
	rGlobalLayout.fTerrainMaskHeightDepth = 1.0f / (1.0f + 4.0f * fTerrainMaskHeightSharpness);
	rGlobalLayout.fTerrainVegetationGreennessThreshold = gTerrainVegetationGreennessThreshold.mfCurrent;
	rGlobalLayout.fTerrainVegetationSlopeCutoff = gTerrainVegetationSlopeCutoff.mfCurrent;
	rGlobalLayout.fTerrainMacroBreakupBlend = fTerrainMacroBreakupMultiplier * gTerrainMacroBreakupBlend.mfCurrent;
	float fTerrainMacroBreakupScale = gTerrainMacroBreakupScale.mfCurrent;
	rGlobalLayout.fTerrainMacroBreakupScale = fTerrainMacroBreakupScale;
	rGlobalLayout.fTerrainMacroBreakupScaleHigh = 2.17f * fTerrainMacroBreakupScale;
	rGlobalLayout.fTerrainCanopyNormalBlend = fTerrainCanopyNormalMultiplier * gTerrainCanopyNormalBlend.mfCurrent;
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
	PopulateWaterParameters(iCommandBuffer, rGlobalLayout, fSunAngle, fDayPercent, currentTime);

	rGlobalLayout.fDebugTextureIndex = gDebugTextureIndex.mfCurrent;
	rGlobalLayout.fDebugTextureFormat = static_cast<float>(gpTextureManager->mRenderTargetTextures.mpiDebugTextureFormats[static_cast<int64_t>(gDebugTextureIndex.mfCurrent)]);
	rGlobalLayout.fDebugTextureLinearRange = gMiscDebugTextureLinearRange.mfCurrent;

	rGlobalLayout.iExplosionFlipbookTextureIndex = static_cast<int32_t>(gExplosionFlipbookTextureIndex.GetIndex());
	rGlobalLayout.fExplosionFlipbookSize = gExplosionFlipbookSize.mfCurrent;
	rGlobalLayout.fExplosionFlipbookDuration = gExplosionFlipbookDuration.mfCurrent;
	rGlobalLayout.fExplosionFlipbookBrightness = gExplosionFlipbookBrightness.mfCurrent;
	rGlobalLayout.fExplosionFlipbookOpacity = gExplosionFlipbookOpacity.mfCurrent;
	rGlobalLayout.fExplosionFlipbookSoftFade = gExplosionFlipbookSoftFade.mfCurrent;
	rGlobalLayout.fExplosionFlipbookLightingArea = gExplosionFlipbookLightingArea.mfCurrent;
	rGlobalLayout.fExplosionFlipbookLightingIntensity = gExplosionFlipbookLightingIntensity.mfCurrent;

	float fSeaFloorElevation = gpIslandTerrain->mfSeaFloorElevation;
	rGlobalLayout.fSeaFloorElevation = fSeaFloorElevation;
	rGlobalLayout.fSeaFloorElevationInverse = 1.0f / fSeaFloorElevation;
	// Threshold below which Terrain.vert sinks each island's submerged verts to the sea floor. Single source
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
