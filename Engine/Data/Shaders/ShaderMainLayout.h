#if defined(BT_ENGINE)
#pragma once
#endif

#if !defined(SHADER_MAIN_LAYOUT_H)
#define SHADER_MAIN_LAYOUT_H
struct MainLayout
{
	int32_t iFrameNumber INIT;
	int32_t iRenderNumber INIT;

	vec4 f4x4ViewProjection[4] INIT;

	vec4 f4EyePosition INIT;
	// The eye framing straight above the look-at; the water eye vector reads it so it does not change with field of view
	// or projection mode.
	vec4 f4WaterEyePosition INIT;
	// w is 1 under orthographic projection, where eye lines follow xyz (ToEyeLine); 0 otherwise.
	vec4 f4ToEyeNormal INIT;
	// MainUniforms.cpp derives right/up from f4ToEyeNormal using +Z when |z| < 0.999 and +X otherwise.
	// DebugRenderBillboard.vert uses f4ToEyeNormal as forward; basis w components are unused.
	vec4 f4BillboardRight INIT;
	vec4 f4BillboardUp INIT;
	// Main-pass models use these; hosts drawing world models publish the world camera values.
	vec4 f4x4ModelViewProjection[4] INIT;
	vec4 f4ModelEyePosition INIT;

	vec4 pf4LowWavesOne[256] INIT;
	vec4 pf4LowWavesTwo[256] INIT;

	int32_t iWaterLowCount INIT;
	int32_t iWaterActiveQuadX INIT;
	int32_t iWaterActiveQuadY INIT;
	// Framing amplitude-fade scales for visual displacement/normals in WaterDisplacement.comp and Water.frag; zeroed
	// when a band has no visual contribution (disabled, Low quality, full framing fade, zero slope, or full Nyquist
	// attenuation) so Water.vert gates its displacement fetch on all three scales and Water.frag gates its per-pixel FFT
	// normal reconstruction on the medium scale. pf4LowWavesTwo.y carries mesh-quad Nyquist-filtered visual amplitudes;
	// pf4LowWavesOne.z caches raw base amplitudes on the CPU; pf4LowWavesOne.w carries the CPU-precomputed foam
	// compression coefficient (steepness * wavenumber * raw amplitude) that WaterFoam.comp sums, independent of the
	// mesh quad and the framing fade.
	float fWaterLowAmplitudeScale INIT;
	float fWaterMediumAmplitudeScale INIT;
	float fWaterBeachAmplitudeScale INIT; // Framing/quality/Nyquist amplitude scale for beach waves (WaterDisplacement.comp, Water.vert)
	float fWaterBeachSurfFoamScale INIT; // 1 while beach waves are enabled, without the mesh Nyquist gate, else 0, scaling the WaterFoam.comp surf crest; the camera-height fade is in fWaterBeachSurfFoamEmission
	float fWaterActiveQuadWavenumber INIT; // 2*pi / max(dx, dy) for WaterDisplacement.comp beach Nyquist filtering (0 when inactive)
	vec2 f2WaterBeachNormalHalfStepUv INIT; // (0.5 / iWaterActiveQuadX, 0.5 / iWaterActiveQuadY): half of a 1-quad UV span for WaterDisplacement.comp beach finite differences
	vec2 f2WaterBeachNormalSpanInverse INIT; // (1 / dx, 1 / dy): reciprocal 1-quad world span for WaterDisplacement.comp beach normal derivatives
	float fWaterMediumNormalBlend INIT; // 0 = normal textures, 1 = medium FFT wave normals (Water.frag, WaterSpecular.h)

	// 3-cascade GPU FFT medium-wave parameters (WaterFft*.comp, WaterDisplacement.comp, Water.frag).
	// CPU folds wind direction, JONSWAP alpha*g^2 and peak-omega, sqrt(depth/g), swell scale, Hasselmann tail slope,
	// reciprocal patch lengths, wavenumber spacing, amplitude-scaled cascade merge weights, mesh-footprint
	// displacement mip levels, and double-precision cell-reduced cascade UV origins.
	vec2 pf2WaterFftCascadeOriginUv[kiWaterFftCascadeCount] INIT;
	float pfWaterFftCascadeInverseLength[kiWaterFftCascadeCount] INIT;
	float pfWaterFftCascadeDeltaK[kiWaterFftCascadeCount] INIT;
	int32_t piWaterFftCascadeBinSquaredMin[kiWaterFftCascadeCount] INIT; // Inclusive iM^2 + iN^2 cutoff derived from unrounded cascade split
	int32_t piWaterFftCascadeBinSquaredMax[kiWaterFftCascadeCount] INIT; // Exclusive iM^2 + iN^2 cutoff derived from unrounded cascade split
	float pfWaterFftCascadeWeight[kiWaterFftCascadeCount] INIT; // gWaterMediumAmplitudeScale * cascadeWeight (0 for inactive cascades); gates WaterDisplacement.comp/Water.frag sampling and scales WaterFftMerge.comp
	float pfWaterFftDisplacementLod[kiWaterFftCascadeCount] INIT;
	vec2 f2WaterFftWindDirection INIT;
	float fWaterFftDepth INIT;
	float fWaterFftDepthOverGravitySquareRoot INIT; // sqrt(depth / g), CPU-folded for TMA Kitaigorodskii attenuation
	float fWaterFftSwellScale INIT; // 16 * swell^2, CPU-folded for Horvath swell spreading
	float fWaterFftDirectionalSpread INIT;
	float fWaterFftShortWaveDampingSquared INIT; // l_damp^2, CPU-folded for exp(-k^2 * l_damp^2)
	float fWaterFftAlphaGravitySquared INIT; // alpha * g^2, CPU-folded for JONSWAP spectrum
	float fWaterFftPeakOmega INIT; // JONSWAP peak angular frequency = 22 * (g^2 / (U * F))^(1/3)
	float fWaterFftHasselmannTailSlope INIT; // -2.33 - 1.45 * (U * omega_p / g - 1.17), CPU-folded
	float fWaterFftTime INIT;
	float fWaterFftChoppiness INIT;
	float fWaterFftAsymmetrySkew INIT;

	// Lighting — water normal maps (3 weighted samples)
	float fWaterNormalWeightOne INIT;
	float fWaterNormalWeightTwo INIT;
	float fWaterNormalWeightThree INIT;
	float fWaterHeightDarkenBottom INIT;
	float fWaterHeightDarkenRangeInverse INIT; // 1 / (gWaterHeightDarkenTop - fWaterHeightDarkenBottom) (Water.frag height darken); magnitude floored at kfEpsilon, sign kept
	float fWaterHeightDarkenTarget INIT;
	float fWaterHeightDarkenLighting INIT;

	float fLightingWaterSkyboxNormalBlendWave INIT;
	float fLightingWaterSkyboxIntensity INIT;
	float fLightingWaterSkyboxAdd INIT;
	float fLightingWaterSkyboxOnePower INIT;
	int32_t iLightingWaterSkyboxOneSampleCount INIT;
	// CPU folds clock angles and pixel radius into offsets and the effective total into its reciprocal;
	// position and geometry-normal derivatives remain raw per fragment, with full-pixel texture gradients.
	vec2 pf2LightingWaterSkyboxOneSampleOffsets[kiMaxWaterSkyboxOneSampleOffsets] INIT;
	float fLightingWaterSkyboxOneSampleCountInverse INIT;
	float fLightingWaterSkyboxOneSampleBlend INIT;
	float fLightingWaterSkyboxTwo INIT;
	float fLightingWaterSkyboxTwoPower INIT;
	float fLightingWaterSkyboxThree INIT;
	float fLightingWaterSkyboxThreePower INIT;
	float fLightingWaterSkyboxOneBeachReduction INIT; // 0 = identity, 1 = remove at the shoreline (WaterSpecular.h)
	float fLightingWaterSkyboxTwoBeachReduction INIT;
	float fLightingWaterSkyboxThreeBeachReduction INIT;
	float fLightingWaterSkyboxLevelOfDetail INIT;

	float fLightingWaterReflectedDistortion INIT;
	float fLightingWaterReflectedFalloffStart INIT;
	float fLightingWaterReflectedFalloffPower INIT;
	float fLightingWaterReflectedFresnel INIT;

	float fLightingWaterNormalSoften INIT;
	float fLightingWaterNormalBlendWave INIT;
	float fLightingWaterAdd INIT;
	float fLightingWaterOne INIT;
	float fLightingWaterOnePower INIT;
	float fLightingWaterTwo INIT;
	float fLightingWaterTwoPower INIT;
	float fLightingWaterThree INIT;
	float fLightingWaterThreePower INIT;
	float fLightingWaterPowerMode INIT;

	float fLightingDirectionalIntensity INIT;
	float fLightingDirectionalPower INIT;
	float fLightingDirectionalPowerMode INIT;
	float fLightingWaterEastWestNorthSouthPower INIT;
	float fLightingWaterEastWestNorthSouthPowerMode INIT;
	float fLightingTerrainBelowBaseMultiplier INIT;
	float fLightingTerrainBelowBasePower INIT;

	float fPbrExposure INIT;
	float fPbrGammaInverse INIT; // 1 / gamma, applied in HdrResolve.frag
	float fColorGradingSaturation INIT;
	float fColorGradingContrast INIT;
	float fColorGradingTemperature INIT;

	// HDR bloom (BloomDownsample.comp, BloomUpsample.comp, HdrResolve.frag).
	// CPU folds soft-knee terms, normalized pfBloomMipWeights, unified per-level reciprocal extents (index 0 = HDR,
	// index i + 1 = bloom mip i), and filter-radius-scaled upsample coarse steps; fBloomThreshold stays raw because
	// BloomDownsample.comp evaluates fBrightness - fBloomThreshold per texel.
	float fBloomStrength INIT; // 0 when bloom is not recorded for the active command buffer
	float fBloomThreshold INIT;
	float fBloomThresholdMinusKnee INIT;
	float fBloomKneeDouble INIT;
	float fBloomKneeScaleInverse INIT;
	float fBloomMaxLuminance INIT;
	float pfBloomMipWeights[kiMaxBloomMipCount] INIT;
	vec2 pf2BloomSizeInverse[kiMaxBloomMipCount + 1] INIT;
	vec2 pf2BloomUpsampleCoarseStep[kiMaxBloomMipCount] INIT;

	float fPbrMipmapCount INIT;
	float fPbrSmoke INIT;

	float fPbrBrdfDiffuse INIT;
	float fPbrBrdfDiffusePower INIT;
	float fPbrBrdfSpecular INIT;
	float fPbrBrdfSpecularPower INIT;
	float fPbrIblDiffusePower INIT;
	float fPbrIblSpecularPower INIT;
	float fPbrLightingPower INIT;
	float fPbrLightingSpecular INIT;
	float fPbrLightingSpecularPower INIT;
	float fPbrEmissive INIT;
	float fPbrIblShadowBlend INIT;
	float fPbrShadowFloor INIT;
	float fPbrCubemapLodPower INIT;
	float fPbrCubemapLodOffset INIT;

	float fSmokeShadowIntensity INIT;

	float fHexShieldGrow INIT;
	float fHexShieldEdgeDistance INIT;
	float fHexShieldEdgeMultiplier INIT;

	float fHexShieldWaveMultiplier INIT;
	float fHexShieldWaveDotMultiplier INIT;
	float fHexShieldWaveIntensityMultiplier INIT;
	float fHexShieldWaveIntensityPower INIT;
	float fHexShieldWaveFalloffPower INIT;

	float fHexShieldDirectionFalloffPower INIT;
	float fHexShieldDirectionMultiplier INIT;
};

#endif // SHADER_MAIN_LAYOUT_H
