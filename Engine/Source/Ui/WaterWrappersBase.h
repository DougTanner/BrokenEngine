#pragma once

#if defined(BT_CLIENT)

#include "WrapperBase.h"

namespace engine
{

// Isolation
inline Wrapper gWaterDisableLowWaves(false);
inline Wrapper gWaterDisableMediumWaves(false);
inline Wrapper gWaterDisableBeachWaves(false);
inline Wrapper gWaterDisableNormalTextures(false);
inline Wrapper gWaterMediumNormalBlend(0.8f, 0.0f, 1.0f);

// Specular - Normals (per-sample row layout: chevron | size | weight-min | weight-max | rotation | speed-min | speed-max | speed-direction | patch-blend)
// Water normal map atlas: 3 weighted samples each indexed into TextureManager::kpWaterNormalCrcs.
inline Wrapper gWaterNormalIndexOne(12i64, TextureIndices(shaders::kiWaterNormalCount));
inline Wrapper gLightingSampledNormalsOneSize(0.2f, 0.05f, 1.0f);
inline Wrapper gLightingSampledNormalsWeightOneMinimum(4.0f, 0.0f, 4.0f);
inline Wrapper gLightingSampledNormalsWeightOneMaximum(4.0f, 0.0f, 4.0f);
inline Wrapper gWaterNormalRotationOne(0.16f, -XM_PI, XM_PI);
inline Wrapper gLightingSampledNormalsSpeedOneMinimum(0.015f, 0.0f, 0.1f);
inline Wrapper gLightingSampledNormalsSpeedOneMaximum(0.07f, 0.0f, 0.2f);
inline Wrapper gWaterNormalSpeedDirectionOne(-2.73f, -XM_PI, XM_PI);
inline Wrapper gWaterNormalPatchBlendOne(1.0f, 0.0f, 1.0f);
inline Wrapper gWaterNormalIndexTwo(15i64, TextureIndices(shaders::kiWaterNormalCount));
inline Wrapper gLightingSampledNormalsTwoSize(0.05f, 0.025f, 0.1f);
inline Wrapper gLightingSampledNormalsWeightTwoMinimum(0.7f, 0.0f, 4.0f);
inline Wrapper gLightingSampledNormalsWeightTwoMaximum(0.75f, 0.0f, 4.0f);
inline Wrapper gWaterNormalRotationTwo(0.75f, -XM_PI, XM_PI);
inline Wrapper gLightingSampledNormalsSpeedTwoMinimum(0.02f, 0.0f, 0.2f);
inline Wrapper gLightingSampledNormalsSpeedTwoMaximum(0.1f, 0.0f, 0.2f);
inline Wrapper gWaterNormalSpeedDirectionTwo(-1.0f, -XM_PI, XM_PI);
inline Wrapper gWaterNormalPatchBlendTwo(1.0f, 0.0f, 1.0f);
inline Wrapper gWaterNormalIndexThree(4i64, TextureIndices(shaders::kiWaterNormalCount));
inline Wrapper gLightingSampledNormalsThreeSize(0.02f, 0.02f, 0.1f);
inline Wrapper gLightingSampledNormalsWeightThreeMinimum(0.0f, 0.0f, 4.0f);
inline Wrapper gLightingSampledNormalsWeightThreeMaximum(0.0f, 0.0f, 4.0f);
inline Wrapper gWaterNormalRotationThree(-2.0f, -XM_PI, XM_PI);
inline Wrapper gLightingSampledNormalsSpeedThreeMinimum(0.1f, 0.0f, 0.2f);
inline Wrapper gLightingSampledNormalsSpeedThreeMaximum(0.15f, 0.0f, 1.0f);
inline Wrapper gWaterNormalSpeedDirectionThree(-1.7f, -XM_PI, XM_PI);
inline Wrapper gWaterNormalPatchBlendThree(1.0f, 0.0f, 1.0f);
inline Wrapper gWaterDepthReflectionFeather(0.05f, 0.001f, 0.1f);
inline Wrapper gWaterWaveNormalBlend(0.8f, 0.0f, 1.0f);

// Specular - Skybox
inline Wrapper gWaterSkyboxTexture(1i64, TextureIndices(TextureManager::kiCubemapEnvironmentCount));
inline Wrapper gLightingWaterSkyboxSunBiasSunrise(1.5f, 0.0f, 4.0f);
inline Wrapper gLightingWaterSkyboxSunBiasNoon(2.0f, 0.0f, 4.0f);
inline Wrapper gLightingWaterSkyboxNormalBlendWave(0.1f, 0.0f, 1.0f);
inline Wrapper gLightingWaterSkyboxIntensity(0.000220f, 0.0001f, 0.0005f);
inline Wrapper gLightingWaterSkyboxAdd(1.0f, 0.0f, 4.0f);

inline Wrapper gLightingWaterSkyboxOne(4'000.0f, 0.0f, 10'000.0f);
inline Wrapper gLightingWaterSkyboxOneSunrise(5'000.0f, 0.0f, 10'000.0f);
inline Wrapper gLightingWaterSkyboxOneNight(550.0f, 0.0f, 10'000.0f);
inline Wrapper gLightingWaterSkyboxOnePower(200.0f, 50.0f, 400.0f);
inline Wrapper gLightingWaterSkyboxOneNormalSoftenSunrise(0.55f, 0.0f, 1.0f);
inline Wrapper gLightingWaterSkyboxOneNormalSoftenNoon(0.55f, 0.0f, 1.0f);

inline Wrapper gLightingWaterSkyboxTwo(900.0f, 0.0f, 5'000.0f);
inline Wrapper gLightingWaterSkyboxTwoSunrise(2'000.0f, 0.0f, 5'000.0f);
inline Wrapper gLightingWaterSkyboxTwoNight(500.0f, 0.0f, 5'000.0f);
inline Wrapper gLightingWaterSkyboxTwoPower(40.0f, 1.0f, 100.0f);
inline Wrapper gLightingWaterSkyboxTwoNormalSoftenSunrise(0.5f, 0.0f, 1.0f);
inline Wrapper gLightingWaterSkyboxTwoNormalSoftenNoon(1.0f, 0.0f, 1.0f);

inline Wrapper gLightingWaterSkyboxThree(400.0f, 1.0f, 800.0f);
inline Wrapper gLightingWaterSkyboxThreeSunrise(1'000.0f, 1.0f, 1'600.0f);
inline Wrapper gLightingWaterSkyboxThreeNight(1'600.0f, 1.0f, 1'600.0f);
inline Wrapper gLightingWaterSkyboxThreePower(2.0f, 0.6f, 2.0f);
inline Wrapper gLightingWaterSkyboxThreeNormalSoftenSunrise(0.4f, 0.0f, 1.0f);
inline Wrapper gLightingWaterSkyboxThreeNormalSoftenNoon(0.5f, 0.0f, 1.0f);
inline Wrapper gLightingWaterSkyboxLevelOfDetail(3.0f, 0.0f, 10.0f);

// Specular - Skybox One Sampling
inline Wrapper gWaterSkyboxOneSampleCount(2, std::ranges::to<std::vector<int32_t>>(std::views::iota(1, shaders::kiMaxWaterSkyboxOneSampleOffsets + 2)));
inline Wrapper gWaterSkyboxOneSampleRadius(0.5f, 0.0f, 1.0f);
inline Wrapper gWaterSkyboxOneSampleBlend(1.0f, 0.0f, 1.0f);

// Specular - Height Darken
inline Wrapper gWaterHeightDarkenTop(0.05f, -0.1f, 0.05f);
inline Wrapper gWaterHeightDarkenBottom(-0.1f, -0.5f, 0.0f);
inline Wrapper gWaterHeightDarkenTarget(1.0f, 0.0f, 2.0f);
inline Wrapper gWaterHeightDarkenLighting(0.0f, 0.0f, 1.0f);

// Low frequency waves
inline Wrapper gWaterLowCount(31i64, std::vector<int64_t> {15, 31, 63, 127, 255});

inline Wrapper gWaterLowDirectionDegrees(99.0f, 0.0f, 360.0f);
inline Wrapper gWaterLowSpreadDegrees(7.0f, 0.0f, 45.0f);
inline Wrapper gWaterLowWavelengthShortest(0.6f, 0.1f, 2.0f);
inline Wrapper gWaterLowWavelengthLongest(3.5f, 1.0f, 8.0f);
inline Wrapper gWaterLowSlope(0.02f, 0.0f, 0.1f);
inline Wrapper gWaterLowChoppiness(0.4f, 0.0f, 0.8f);
inline Wrapper gWaterLowTimeScale(0.15f, 0.0f, 0.5f);

// Camera-height fade for low-frequency wave amplitudes: 1.0 at or below Start, 0.0 at or above End, and linear between.
inline Wrapper gWaterLowAmplitudeFadeStart(100.0f, 0.0f, 1'200.0f);
inline Wrapper gWaterLowAmplitudeFadeEnd(800.0f, 0.0f, 1'200.0f);

// Medium frequency waves (3-cascade GPU FFT)
inline Wrapper gWaterMediumWindSpeed(10.0f, 0.0f, 16.0f);
inline Wrapper gWaterMediumWindDirectionDegrees(0.0f, 0.0f, 360.0f);
inline Wrapper gWaterMediumFetch(128'000.0f, 1.0f, 128'000.0f);
inline Wrapper gWaterMediumWaterDepth(500.0f, 1.0f, 2'000.0f);
inline Wrapper gWaterMediumSwell(1.0f, 0.0f, 2.0f);
inline Wrapper gWaterMediumDirectionalSpread(0.7f, 0.0f, 1.0f); // Normalized blend to isotropic in WaterFftSpectrum.comp; >1 produces negative energy.
inline Wrapper gWaterMediumShortWaveDamping(0.0f, 0.0f, 0.25f);

inline Wrapper gWaterMediumTimeScale(0.11f, 0.0f, 0.25f);
inline Wrapper gWaterMediumChoppiness(16.0f, 0.0f, 32.0f);
inline Wrapper gWaterMediumAsymmetrySkew(16.0f, 0.0f, 32.0f);
inline Wrapper gWaterMediumAmplitudeScale(0.3f, 0.0f, 1.0f);

inline Wrapper gWaterMediumCascadeTwoEnabled(true);
inline Wrapper gWaterMediumCascadeZeroResolution(256i64, std::vector<int64_t> {32, 64, 128, 256,});
inline Wrapper gWaterMediumCascadeOneResolution(128i64, std::vector<int64_t> {32, 64, 128, 256});
inline Wrapper gWaterMediumCascadeTwoResolution(64i64, std::vector<int64_t> {32, 64, 128, 256});
inline Wrapper gWaterMediumCascadeZeroSize(4.0f, 1.0f, 10.0f);
inline Wrapper gWaterMediumCascadeOneSize(20.0f, 7.0f, 20.0f);
inline Wrapper gWaterMediumCascadeTwoSize(15.0f, 10.0f, 30.0f);
inline Wrapper gWaterMediumCascadeZeroWeight(0.35f, 0.0f, 0.5f);
inline Wrapper gWaterMediumCascadeOneWeight(0.25f, 0.0f, 0.5f);
inline Wrapper gWaterMediumCascadeTwoWeight(0.2f, 0.0f, 0.5f);

// Camera-height fade for medium-frequency wave amplitudes (independent of low). Same start/end convention as low.
inline Wrapper gWaterMediumAmplitudeFadeStart(100.0f, 0.0f, 600.0f);
inline Wrapper gWaterMediumAmplitudeFadeEnd(1000.0f, 0.0f, 1'500.0f);

// Depth
inline Wrapper gWaterTerrainHeight(3.5f, 1.0f, 8.0f);
inline Wrapper gWaterTerrainFade(0.3f, 0.1f, 5.0f);
inline Wrapper gWaterDepthLookupTableTexture(0i64, TextureIndices(TextureManager::kiWaterDepthLutCount));
inline Wrapper gWaterDepthLookupTableFeather(0.1f, 0.01f, 0.2f);
inline Wrapper gWaterDepthLookupTableSunsetFadePower(10.0f, 0.1f, 10.0f);
inline Wrapper gWaterDepthLookupTableSunsetFadeIntensity(0.3f, 0.0f, 1.0f);
inline Wrapper gWaterDepthColorFeather(0.3f, 0.01f, 0.4f);
inline Wrapper gWaterDepthColorFloor(0.2f, 0.0f, 1.0f);
inline Wrapper gWaterUnderseaCompression(0.8f, 0.1f, 1.0f);
inline Wrapper gWaterColorBottom(0.08f, -2.0f, 2.0f);
inline Wrapper gWaterColorHeight(1.86f, 0.0f, 4.0f);
inline Wrapper gWaterFresnel(0.07f, 0.0f, 0.2f);
inline Wrapper gWaterColorNoiseTexture(0i64, TextureIndices(TextureManager::kiNoiseTextureCount));
inline Wrapper gWaterColorNoiseFrequency(0.0013f, 0.0f, 0.01f);
inline Wrapper gWaterColorNoiseAmount(0.1f, 0.0f, 0.2f);
inline Wrapper gWaterColorNoiseWeightOne(-1.5f, -2.0f, 2.0f);
// Step 0.1 keeps mult*10 integer for the Water.frag fract()-wrap precision contract (see Water.frag color-noise UV block).
inline Wrapper gWaterColorNoiseMultiplierOne(0.2f, 0.0f, 1.0f, 0.1f);
inline Wrapper gWaterColorNoiseWeightTwo(0.5f, -2.0f, 2.0f);
inline Wrapper gWaterColorNoiseMultiplierTwo(1.0f, 0.0f, 4.0f, 0.1f);
inline Wrapper gWaterColorNoisePatchBlend(1.0f, 0.0f, 1.0f);

// Beach
inline Wrapper gWaterBreakStartDepth(0.0f, 0.0f, 1.25f);
inline Wrapper gWaterBreakEndDepth(5.189303f, 0.1f, 50.0f);
inline Wrapper gWaterBreakBlendCurve(1.0f, 0.05f, 1.0f);
inline Wrapper gWaterMediumShoreSoftness(0.0f, 0.0f, 0.25f);
inline Wrapper gLightingWaterSkyboxOneBeachReduction(0.506219f, 0.0f, 1.0f);
inline Wrapper gLightingWaterSkyboxTwoBeachReduction(0.319652f, 0.0f, 1.0f);
inline Wrapper gLightingWaterSkyboxThreeBeachReduction(0.0f, 0.0f, 1.0f);
inline Wrapper gWaterBeachWaveAmplitude(0.051306f, 0.0f, 0.375f);
// The wavelength sliders set the shortest beach component; the other three are longer.
inline Wrapper gWaterBeachWavelengthOffshore(2.0f, 2.0f, 20.0f);
inline Wrapper gWaterBeachWavelengthNearshore(1.0f, 1.0f, 10.0f);
inline Wrapper gWaterBeachShoalDecay(2.0f, 2.0f, common::kfShoreSdfMaxMeters * 0.25f);
inline Wrapper gWaterBeachOffshoreFadeStart(2.0f, 2.0f, common::kfShoreSdfMaxMeters * 0.25f);
inline Wrapper gWaterBeachOffshoreFadeEnd(8.039801f, 4.0f, common::kfShoreSdfMaxMeters);
inline Wrapper gWaterBeachSteepness(1.3f, 0.0f, 1.3f); // Bounds only the phase-gradient part of the beach slide's summed slope; the position-varying component weights add slope it does not bound.
inline Wrapper gWaterBeachCrestSharpness(2.0f, 0.0f, 2.0f); // Above 1 the crest profile gains an extra crest and trough per period where the mesh resolves the second harmonic.
inline Wrapper gWaterBeachWaveSpeed(0.975124f, 0.0f, 4.0f);
inline Wrapper gWaterBeachSetSpeed(1.800996f, 0.0f, 4.0f);
inline Wrapper gWaterBeachNoiseFrequency(0.514894f, 0.005f, 0.6f);
inline Wrapper gWaterBeachPhaseJitter(4.095012f, 0.0f, 2.0f * XM_2PI);
inline Wrapper gWaterBeachReefBoost(0.300994f, 0.0f, 1.0f);
inline Wrapper gWaterBeachAmplitudeFadeStart(101.49254f, 0.0f, 300.0f);
inline Wrapper gWaterBeachAmplitudeFadeEnd(2'400.0f, 0.0f, 2'400.0f);
inline Wrapper gWaterBeachBreakerOffshoreEnd(9.557214f, 2.0f, common::kfShoreSdfMaxMeters * 0.25f);
inline Wrapper gWaterBeachSurfFoamEmission(3.0f, 0.0f, 3.0f);
inline Wrapper gWaterBeachSwashRunupHeight(0.95f, 0.0f, 2.0f);
inline Wrapper gWaterBeachSwashSheetThickness(0.05f, 0.01f, 0.25f); // Positive floor lifts wet swash above terrain to avoid z-fighting.
inline Wrapper gWaterBeachSwashMaxInland(0.97f, 0.05f, -common::kfShoreSdfMinInlandMeters); // Positive floor keeps reciprocal finite; capped by baked inland SDF range.
inline Wrapper gWaterBeachSwashFoamInlandDecayScale(1.0f, 0.1f, 1.0f); // Positive floor ensures stranded inland foam always decays.

// Foam
inline Wrapper gWaterFoamEnabled(true); // checkbox, not slider-mapped
inline Wrapper gWaterFoamTextureSize(2'048i64, std::vector<int64_t> {256, 512, 1'024, 2'048, 4'096});
inline Wrapper gWaterFoamSpawnNoiseTexture(1i64, TextureIndices(TextureManager::kiNoiseTextureCount));
inline Wrapper gWaterFoamAltitudeBlendStart(100.0f, 0.0f, 1'200.0f);
inline Wrapper gWaterFoamAltitudeBlendEnd(700.0f, 0.0f, 1'200.0f);
// Camera-height fade for foam generation (independent of wave amplitudes): 0.0 at or above End (End takes precedence when Start >= End), 1.0 at or below Start.
inline Wrapper gWaterFoamGenerationFadeStart(100.0f, 0.0f, 1'200.0f);
inline Wrapper gWaterFoamGenerationFadeEnd(1'200.0f, 0.0f, 1'200.0f);

// Foam - Low-Level
inline Wrapper gWaterFoamLowEmissionRate(200.0f, 0.0f, 800.0f);
inline Wrapper gWaterFoamLowJStart(0.75f, 0.7f, 0.9f);
inline Wrapper gWaterFoamLowJFull(-2.0f, -4.0f, 0.99f);
inline Wrapper gWaterFoamLowHalfLife(2.0f, 0.1f, 4.0f);
inline Wrapper gWaterFoamLowTextureIndex(5i64, TextureIndices(shaders::kiWaterFoamTextureCount));
inline Wrapper gWaterFoamLowTextureTileSize(16.0f, 1.0f, 32.0f);
inline Wrapper gWaterFoamLowTextureStrength(1.8f, 0.0f, 2.0f);
inline Wrapper gWaterFoamLowTexturePatchBlend(0.75f, 0.0f, 1.0f);
inline Wrapper gWaterFoamLowEdgeSoftness(0.6f, 0.1f, 1.0f); // Positive lower bound keeps Water.frag smoothstep edges strictly ordered.
inline Wrapper gWaterFoamLowErosionCurve(0.3f, 0.3f, 1.0f); // Positive lower bound keeps Water.frag pow(fCoverage, ...) defined at zero.
inline Wrapper gWaterFoamLowDistanceSoften(1.009950f, 0.0f, 4.0f);
inline Wrapper gWaterFoamLowBreakupTextureIndex(0i64, TextureIndices(shaders::kiWaterFoamBreakupTextureCount));
inline Wrapper gWaterFoamLowBreakupTileSize(7.0f, 1.0f, 32.0f);
inline Wrapper gWaterFoamLowBreakupAmount(0.65f, 0.0f, 1.0f);
inline Wrapper gWaterFoamLowBreakupPatchBlend(0.7f, 0.0f, 1.0f);
inline Wrapper gWaterFoamLowSpawnNoiseAmount(0.0f, 0.0f, 1.0f);
inline Wrapper gWaterFoamLowSpawnNoiseTileSize(158.130615f, 1.0f, 256.0f);
inline Wrapper gWaterFoamLowSpawnNoisePatchBlend(0.706468f, 0.0f, 1.0f);

// Foam - High-Level
inline Wrapper gWaterFoamHighEmissionRate(381.262726f, 0.0f, 800.0f);
inline Wrapper gWaterFoamHighJStart(0.7f, 0.7f, 0.9f);
inline Wrapper gWaterFoamHighJFull(-1.004034f, -4.0f, 0.99f);
inline Wrapper gWaterFoamHighHalfLife(3.0167f, 0.1f, 4.0f);
inline Wrapper gWaterFoamHighTextureIndex(1i64, TextureIndices(shaders::kiWaterFoamTextureCount));
inline Wrapper gWaterFoamHighTextureTileSize(65.55806f, 1.0f, 256.0f);
inline Wrapper gWaterFoamHighTextureStrength(0.248473f, 0.0f, 2.0f);
inline Wrapper gWaterFoamHighTexturePatchBlend(0.554481f, 0.0f, 1.0f);
inline Wrapper gWaterFoamHighEdgeSoftness(0.51334f, 0.1f, 1.0f); // Positive lower bound keeps Water.frag smoothstep edges strictly ordered.
inline Wrapper gWaterFoamHighErosionCurve(0.3f, 0.3f, 1.0f); // Positive lower bound keeps Water.frag pow(fCoverage, ...) defined at zero.
inline Wrapper gWaterFoamHighDistanceSoften(1.00995f, 0.0f, 4.0f);
inline Wrapper gWaterFoamHighBreakupTextureIndex(0i64, TextureIndices(shaders::kiWaterFoamBreakupTextureCount));
inline Wrapper gWaterFoamHighBreakupTileSize(129.637482f, 1.0f, 256.0f);
inline Wrapper gWaterFoamHighBreakupAmount(0.575662f, 0.0f, 1.0f);
inline Wrapper gWaterFoamHighBreakupPatchBlend(0.619552f, 0.0f, 1.0f);
inline Wrapper gWaterFoamHighSpawnNoiseAmount(0.0f, 0.0f, 1.0f);
inline Wrapper gWaterFoamHighSpawnNoiseTileSize(122.295586f, 1.0f, 256.0f);
inline Wrapper gWaterFoamHighSpawnNoisePatchBlend(0.697303f, 0.0f, 1.0f);
inline Wrapper gWaterFoamHighStreakStrength(0.226069f, 0.0f, 1.0f);
inline Wrapper gWaterFoamHighStreakStretch(5.766802f, 1.0f, 12.0f); // >= 1.0 prevents division by zero in along-wind UV scaling.
inline Wrapper gWaterFoamHighStreakBreakup(0.632383f, 0.0f, 1.0f);

// Break Repetition
inline Wrapper gPatchWeightThreshold(0.5f, 0.0f, 1.0f); // MakePatchTriangle caps the subtracted threshold below the largest normalized cube, so the excess sum stays positive.
inline Wrapper gWaterNormalPatchBlendOneEnabled(true);
inline Wrapper gWaterNormalPatchBlendTwoEnabled(false);
inline Wrapper gWaterNormalPatchBlendThreeEnabled(false);
inline Wrapper gWaterColorNoisePatchBlendEnabled(false);
inline Wrapper gWaterFoamTexturePatchBlendEnabled(true);
inline Wrapper gWaterFoamBreakupPatchBlendEnabled(true);
inline Wrapper gWaterFoamSpawnNoisePatchBlendEnabled(false);
inline Wrapper gWaterNormalExtraSamplePatchBlendEnabled(false);

} // namespace engine

#endif // BT_CLIENT
