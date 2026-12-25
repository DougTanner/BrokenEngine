#pragma once

#if defined(BT_CLIENT)

#include "CurveData.h"
#include "WrapperBase.h"

namespace engine
{

// Write - Pre-Blur
inline Wrapper gLightingBlurSigma(4.0f, 0.01f, 4.0f);
inline Wrapper gLightingBlurSampleCount(512.0f, 8.0f, 1'024.0f, 1.0f);
inline Wrapper gLightingBlurEdgeFalloff(0.19514f, 0.01f, 1.0f);

// Write - Deposit
inline Wrapper gLightingDepositTextureMultiplier(1.0f, 0.1f, 1.0f);
inline Wrapper gAreaLightAreaMultiplier(0.5f, 0.5f, 4.0f);
inline Wrapper gAreaLightForcedSquare(0.049719f, 0.0f, 0.1f);
inline Wrapper gExplosionLightTexture(0i64, TextureIndices(TextureManager::kiExplosionLightCount));

// Write - Spread
inline Wrapper gSpreadBrightness(0.201568f, 0.0f, 1.0f); // Multiplies the summed spread light before the combine tone curve, so LightCombine.comp still caps it.
inline Wrapper gSpreadPassCount(32.0f, 1.0f, static_cast<float>(shaders::kiMaxSpreadPasses), 1.0f); // Mainly smoothness: RenderLightingGlobal (LightingUniforms.cpp) holds brightness and reach at counts near kiSpreadReferencePassCount; very low counts lose the reach. min >= 1.0f load-bearing: keeps its fPassRatio finite. Step 1.0f load-bearing: RenderTargetTextures::CreateLightingTextures() reads the integral count at allocation, and CommandBufferRecordMain.cpp, LightingUniforms.cpp, and LightCombine.comp consume the created container size.
inline Wrapper gSpreadTextureMultiplierStart(0.2f, 0.01f, 0.2f);
inline Wrapper gSpreadTextureMultiplierEnd(0.001f, 0.0f, 0.02f);

// Write - Temporal (mirror of the shadow texel-contraction + temporal-blend tunables)
inline Wrapper gLightingTexelRampMetersPerSecond(1'054.7479f, 10.0f, 2'000.0f);
inline Wrapper gLightingTemporalBlend(0.518085f, 0.05f, 1.0f);
inline Wrapper gLightingUpdateCadence(1.0f, 1.0f, 4.0f, 1.0f);

// Write - Spread Sampling
inline Wrapper gSpreadDirectionality(0.0f, 0.0f, 1.0f);
inline Wrapper gSpreadDirectionalityEnd(0.519811f, 0.0f, 1.0f);
inline Wrapper gSpreadDirectionCount(4.0f, 4.0f, 16.0f, 1.0f); // min load-bearing: must stay at or above LightingSpread.frag's kuiMinRingDirectionCount floor for kRingConstants and keep every EWNS lobe populated to match LightingUniforms.cpp's fDirectionCount / XM_PI ring sum.
inline Wrapper gSpreadDirectionCountEnd(4.0f, 4.0f, 16.0f, 1.0f); // min >= 4.0f load-bearing: see gSpreadDirectionCount — interpolated direction count must also stay >= 4.
inline Wrapper gSpreadDistance(0.0f, 0.0f, 10.0f);
inline Wrapper gSpreadDistanceEnd(14.396197f, 1.0f, 80.0f);
inline Wrapper gSpreadRingCount(6.0f, 2.0f, 16.0f, 1.0f); // min >= 2.0f load-bearing: keeps inner-ring falloff positive at fDistanceFalloff=1.0 so LightingUniforms.cpp's weight-sum reciprocal stays finite.
inline Wrapper gSpreadRingCountEnd(2.0f, 2.0f, 8.0f, 1.0f); // min >= 2.0f load-bearing: see gSpreadRingCount — interpolated ring count must also stay >= 2.
inline Wrapper gSpreadDistanceFalloff(0.427892f, 0.0f, 1.0f);
inline Wrapper gSpreadDistanceFalloffEnd(1.0f, 0.0f, 1.0f);

// Write - Spread Height
inline Wrapper gSpreadHeightMultiplier(0.266244f, 0.0f, 0.4f);
inline Wrapper gSpreadHeightEndHeight(13.678735f, 0.1f, 50.0f);
inline Wrapper gSpreadHeightPower(0.49253f, 0.1f, 2.0f);

// Combine (Uchimura tone curve)
inline Wrapper gCombineMaxBrightness(3.022862f, 0.1f, 8.0f);
inline Wrapper gCombineContrast(1.318325f, 0.1f, 4.0f); // Contrast must stay positive: LightingUniforms.cpp divides by fCombineContrast when computing the tone-curve segment length.
inline Wrapper gCombineLinearStart(0.06377f, 0.01f, 0.2f); // Fraction of gCombineMaxBrightness; paired with gCombineMaxBrightness's minimum and gCombineLinearLength's maximum, bounds keep 0 < m < S1 < P, m >= 0.001f, and P - S1 >= 0.004f.
inline Wrapper gCombineLinearLength(0.01f, 0.01f, 0.8f);
inline Wrapper gCombineBlackTightness(0.0f, 0.0f, 1.0f); // Fraction of resolved linear start m; bounds keep 0 <= b <= m across the entire slider domain.
inline Wrapper gCombineHuePreserve(0.0f, 0.0f, 1.0f);
inline Wrapper gCombineDirectionalEnabled(true);
inline Wrapper gCombineAmbientEnabled(true);
inline CurveData gCombineCurve({ImVec2(0.0f, 0.0f), ImVec2(0.07157895f, 49.056602f), ImVec2(0.14631578f, 36.226414f), ImVec2(0.26473683f, 58.11321f), ImVec2(0.3863158f, 80.754715f), ImVec2(0.4931579f, 284.5283f), ImVec2(0.6036842f, 442.26416f), ImVec2(0.76473683f, 586.4151f), ImVec2(1.0f, 724.5283f)}, 0.0f, 800.0f);

// Read - Terrain Lighting
inline Wrapper gLightingDirectionalIntensity(1.0f, 0.0f, 3.0f);
inline Wrapper gLightingDirectionalPower(0.805426f, 0.25f, 2.0f);
inline Wrapper gLightingDirectionalPowerMode(1.0f, 0.0f, 1.0f);
inline Wrapper gLightingAmbientIntensity(28.284716f, 0.0f, 60.0f);
inline Wrapper gLightingAmbientPower(3.033139f, 0.1f, 5.0f);
inline Wrapper gLightingAmbientPowerMode(1.0f, 0.0f, 1.0f);
inline Wrapper gLightingTerrain(1.509919f, 0.0f, 5.0f);
inline Wrapper gLightingAddTerrain(0.326721f, 0.0f, 0.5f);
inline Wrapper gLightingTerrainBelowBaseMultiplier(0.595099f, 0.0f, 1.0f);
inline Wrapper gLightingTerrainBelowBasePower(0.472812f, 0.1f, 1.0f);
inline Wrapper gLightingObjects(9.820303f, 0.0f, 16.0f);
inline Wrapper gLightingObjectsAdd(0.31202f, 0.0f, 1.0f);
inline Wrapper gLightingDayFinalMultiplier(1.025671f, 0.0f, 2.0f);
inline Wrapper gLightingNightFinalMultiplier(0.605367f, 0.0f, 1.0f);

// Read - Water Lighting
inline Wrapper gLightingWaterEastWestNorthSouthPower(0.545869f, 0.1f, 2.0f);
inline Wrapper gLightingWaterEastWestNorthSouthPowerMode(0.0f, 0.0f, 1.0f);
inline Wrapper gLightingWaterAmbientIntensity(7.065026f, 0.0f, 25.0f);
inline Wrapper gLightingWaterAmbientPower(2.295958f, 0.1f, 5.0f);
inline Wrapper gLightingWaterAmbientPowerMode(0.0f, 0.0f, 1.0f);
inline Wrapper gLightingWaterNormalSoften(0.5f, 0.0f, 1.0f);
inline Wrapper gLightingWaterNormalBlendWave(0.189104f, 0.0f, 0.4f);
inline Wrapper gLightingWaterIntensity(0.003163f, 0.0f, 0.01f);
inline Wrapper gLightingWaterAdd(0.21529f, 0.0f, 1.0f);
inline Wrapper gLightingWaterOne(80.0f, 0.0f, 200.0f);
inline Wrapper gLightingWaterOnePower(1.452549f, 0.5f, 3.0f);
inline Wrapper gLightingWaterTwo(13.251318f, 0.0f, 40.0f);
inline Wrapper gLightingWaterTwoPower(0.672012f, 0.375f, 2.0f);
inline Wrapper gLightingWaterThree(6.827768f, 0.0f, 15.0f);
inline Wrapper gLightingWaterThreePower(0.125f, 0.01f, 0.5f);
inline Wrapper gLightingWaterPowerMode(0.622145f, 0.0f, 1.0f);

// Read - Water Reflected
inline Wrapper gLightingWaterReflectedAmount(0.643234f, 0.0f, 2.0f);
inline Wrapper gLightingWaterReflectedDistortion(12.599304f, 0.0f, 20.0f);
inline Wrapper gLightingWaterReflectedFalloffStart(100.0f, 0.0f, 100.0f);
inline Wrapper gLightingWaterReflectedFalloffPower(0.757998f, 0.1f, 1.0f);
inline Wrapper gLightingWaterReflectedFresnel(0.06942f, 0.0f, 1.0f);

// Non-null isolates a single effect in the visible or lighting deposit renderers without mutating wrapper values.
inline const Wrapper* gpIsolatedVisibleEffect = nullptr;
inline const Wrapper* gpIsolatedLightingDeposit = nullptr;

} // namespace engine

#endif // BT_CLIENT
