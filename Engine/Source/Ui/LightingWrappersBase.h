#pragma once

#if defined(BT_CLIENT)

#include "CurveData.h"
#include "WrapperBase.h"

namespace engine
{

// Write - Pre-Blur
inline Wrapper gLightingBlurSigma(2.382553f, 0.01f, 4.0f);
inline Wrapper gLightingBlurSampleCount(16.0f, 8.0f, 512.0f, 1.0f);
inline Wrapper gLightingBlurEdgeFalloff(0.506663f, 0.01f, 1.0f);

// Write - Deposit
inline Wrapper gLightingDepositTextureMultiplier(0.519261f, 0.1f, 1.0f);
inline Wrapper gLightingDepositCompress(3.296752f, 0.0f, 16.0f);
inline Wrapper gAreaLightAreaMultiplier(1.0f, 0.5f, 4.0f);
inline Wrapper gAreaLightForcedSquare(0.021277f, 0.0f, 1.0f);
inline Wrapper gExplosionLightTexture(0i64, TextureIndices(TextureManager::kiExplosionLightCount));

// Write - Spread
inline Wrapper gSpreadPassCount(62.0f, 1.0f, static_cast<float>(shaders::kiMaxSpreadPasses), 1.0f); // min >= 1.0f load-bearing: keeps std::pow(fPassCount, -gCombineExposurePassScale.mfCurrent) base positive and the 1/fPassCount pass scaling finite (LightingUniforms.cpp). Step 1.0f load-bearing: RenderTargetTextures::CreateLightingTextures() reads the integral count at allocation, and CommandBufferRecordMain.cpp, LightingUniforms.cpp, and LightCombine.comp consume the created container size.
inline Wrapper gSpreadDecay(0.967525f, 0.0f, 1.0f);
inline Wrapper gSpreadDecayEnd(0.081747f, 0.0f, 1.0f);
inline Wrapper gSpreadAccumulationDecay(0.967525f, 0.0f, 1.0f);
inline Wrapper gSpreadAccumulationDecayEnd(0.854423f, 0.0f, 1.0f);
inline Wrapper gSpreadTextureMultiplierStart(0.1f, 0.01f, 0.2f);
inline Wrapper gSpreadTextureMultiplierEnd(0.005f, 0.0025f, 0.02f);

// Write - Temporal (mirror of the shadow texel-contraction + temporal-blend tunables)
inline Wrapper gLightingTexelRampMetersPerSecond(1'023.549805f, 10.0f, 2'000.0f);
inline Wrapper gLightingTemporalBlend(0.38617f, 0.05f, 1.0f);
inline Wrapper gLightingUpdateCadence(1.0f, 1.0f, 4.0f, 1.0f);

// Write - Spread Sampling
inline Wrapper gSpreadDirectionality(0.21037f, 0.0f, 1.0f);
inline Wrapper gSpreadDirectionalityEnd(0.822222f, 0.0f, 1.0f);
inline Wrapper gSpreadDirectionCount(8.0f, 4.0f, 32.0f, 1.0f); // min load-bearing: must stay at or above LightingSpread.frag's kuiMinRingDirectionCount floor for kRingConstants and keep every EWNS lobe populated to match LightingUniforms.cpp's fDirectionCount / XM_PI ring sum.
inline Wrapper gSpreadDirectionCountEnd(4.0f, 4.0f, 16.0f, 1.0f); // min >= 4.0f load-bearing: see gSpreadDirectionCount — interpolated direction count must also stay >= 4.
inline Wrapper gSpreadDistance(0.0f, 0.0f, 10.0f);
inline Wrapper gSpreadDistanceEnd(40.0f, 1.0f, 80.0f);
inline Wrapper gSpreadRingCount(4.0f, 2.0f, 16.0f, 1.0f); // min >= 2.0f load-bearing: keeps inner-ring falloff positive at fDistanceFalloff=1.0 so LightingUniforms.cpp's weight-sum reciprocal stays finite.
inline Wrapper gSpreadRingCountEnd(2.0f, 2.0f, 8.0f, 1.0f); // min >= 2.0f load-bearing: see gSpreadRingCount — interpolated ring count must also stay >= 2.
inline Wrapper gSpreadDistanceFalloff(0.0f, 0.0f, 1.0f);
inline Wrapper gSpreadDistanceFalloffEnd(0.0f, 0.0f, 1.0f);

// Write - Spread Height
inline Wrapper gSpreadHeightMultiplier(0.2f, 0.0f, 0.4f);
inline Wrapper gSpreadHeightEndHeight(30.144001f, 0.1f, 100.0f);
inline Wrapper gSpreadHeightPower(0.579852f, 0.1f, 2.0f);

// Write - Spread Output
inline Wrapper gSpreadOutputCompress(0.106667f, 0.0f, 0.5f);
inline Wrapper gSpreadOutputCompressEnd(2.891852f, 0.0f, 4.0f);

// Combine (Uchimura tone curve)
inline Wrapper gCombineMaxBrightness(0.952585f, 0.1f, 4.0f);
inline Wrapper gCombineContrast(2.0f, 0.1f, 4.0f); // Contrast must stay positive: LightingUniforms.cpp divides by fCombineContrast when computing the tone-curve segment length.
inline Wrapper gCombineLinearStart(0.265553f, 0.01f, 0.8f); // Fraction of gCombineMaxBrightness; paired with gCombineMaxBrightness's minimum and gCombineLinearLength's maximum, bounds keep 0 < m < S1 < P, m >= 0.001f, and P - S1 >= 0.004f.
inline Wrapper gCombineLinearLength(0.226942f, 0.01f, 0.8f);
inline Wrapper gCombineToe(4.292171f, 1.3f, 6.0f);
inline Wrapper gCombineBlackTightness(0.0f, 0.0f, 1.0f); // Fraction of resolved linear start m; bounds keep 0 <= b <= m across the entire slider domain.
inline Wrapper gCombinePassNormalize(0.673413f, 0.0f, 1.0f);
inline Wrapper gCombineExposurePassScale(0.0f, 0.0f, 1.0f); // Paired with gSpreadPassCount min=1.0f: pow(fPassCount, -scale) stays finite (base>=1, exponent in [-1,0]).
inline Wrapper gCombineHuePreserve(0.0f, 0.0f, 1.0f);
inline Wrapper gCombineDirectionalEnabled(true);
inline Wrapper gCombineAmbientEnabled(true);
inline CurveData gCombineCurveOld({ImVec2(0.0000f, 32.0000f), ImVec2(0.3880f, 25.9852f), ImVec2(0.5766f, 0.9778f), ImVec2(1.0000f, 8.4444f)}, 0.0000f, 32.0000f);
inline CurveData gCombineCurveNew({ImVec2(0.0f, 32.0f), ImVec2(0.011052632f, 19.139622f), ImVec2(0.09052631f, 4.6490564f), ImVec2(0.13578947f, 1.0566038f), ImVec2(0.2468421f, 0.0f), ImVec2(0.3573684f, 1.3584906f), ImVec2(0.47210526f, 1.3886793f), ImVec2(0.6157895f, 1.4490566f), ImVec2(0.77789474f, 1.3886793f), ImVec2(1.0f, 3.5018868f)}, 0.0000f, 32.0000f);
inline bool gbUseCombineCurveNew = true;

// Read - Terrain Lighting
inline Wrapper gLightingDirectionalIntensity(0.067678f, 0.0f, 0.25f);
inline Wrapper gLightingDirectionalPower(0.5f, 0.25f, 2.0f);
inline Wrapper gLightingDirectionalPowerMode(1.0f, 0.0f, 1.0f);
inline Wrapper gLightingAmbientIntensity(9.763129f, 0.0f, 20.0f);
inline Wrapper gLightingAmbientPower(2.31902f, 0.1f, 5.0f);
inline Wrapper gLightingAmbientPowerMode(0.763127f, 0.0f, 1.0f);
inline Wrapper gLightingTerrain(2.292882f, 0.0f, 3.0f);
inline Wrapper gLightingAddTerrain(0.378646f, 0.0f, 0.5f);
inline Wrapper gLightingTerrainBelowBaseMultiplier(0.56581f, 0.0f, 1.0f);
inline Wrapper gLightingTerrainBelowBasePower(0.573629f, 0.1f, 1.0f);
inline Wrapper gLightingObjects(8.0f, 0.0f, 16.0f);
inline Wrapper gLightingObjectsAdd(0.202335f, 0.0f, 1.0f);
inline Wrapper gLightingDayFinalMultiplier(1.0f, 0.0f, 2.0f);
inline Wrapper gLightingNightFinalMultiplier(0.696382f, 0.0f, 1.0f);

// Read - Water Lighting
inline Wrapper gLightingWaterEastWestNorthSouthPower(1.31318f, 0.1f, 6.0f);
inline Wrapper gLightingWaterEastWestNorthSouthPowerMode(0.0f, 0.0f, 1.0f);
inline Wrapper gLightingWaterAmbientIntensity(16.801407f, 0.0f, 20.0f);
inline Wrapper gLightingWaterAmbientPower(2.007469f, 0.1f, 5.0f);
inline Wrapper gLightingWaterAmbientPowerMode(0.274165f, 0.0f, 1.0f);
inline Wrapper gLightingWaterNormalSoften(0.658172f, 0.5f, 1.0f);
inline Wrapper gLightingWaterNormalBlendWave(0.0f, 0.0f, 0.4f);
inline Wrapper gLightingWaterIntensity(0.007645f, 0.0f, 0.025f);
inline Wrapper gLightingWaterAdd(0.806854f, 0.0f, 1.0f);
inline Wrapper gLightingWaterOne(40.0f, 0.0f, 80.0f);
inline Wrapper gLightingWaterOnePower(2.391037f, 1.0f, 5.0f);
inline Wrapper gLightingWaterTwo(10.0f, 0.0f, 20.0f);
inline Wrapper gLightingWaterTwoPower(0.75f, 0.375f, 2.0f);
inline Wrapper gLightingWaterThree(8.257471f, 0.0f, 15.0f);
inline Wrapper gLightingWaterThreePower(0.25f, 0.125f, 1.0f);
inline Wrapper gLightingWaterPowerMode(0.640598f, 0.0f, 1.0f);

// Read - Water Reflected
inline Wrapper gLightingWaterReflectedAmount(1.0f, 0.0f, 2.0f);
inline Wrapper gLightingWaterReflectedDistortion(11.966606f, 0.0f, 80.0f);
inline Wrapper gLightingWaterReflectedFalloffStart(0.0f, 0.0f, 100.0f);
inline Wrapper gLightingWaterReflectedFalloffPower(0.896397f, 0.1f, 1.0f);
inline Wrapper gLightingWaterReflectedFresnel(0.0f, 0.0f, 1.0f);

// Non-null isolates a single effect in the visible or lighting deposit renderers without mutating wrapper values.
inline const Wrapper* gpIsolatedVisibleEffect = nullptr;
inline const Wrapper* gpIsolatedLightingDeposit = nullptr;

} // namespace engine

#endif // BT_CLIENT
