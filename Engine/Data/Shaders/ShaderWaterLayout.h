#if defined(BT_ENGINE)
#pragma once
#endif
#if !defined(SHADER_WATER_LAYOUT_H)
#define SHADER_WATER_LAYOUT_H
struct WaterLayout
{
	float fWaterFoamTextureStrength INIT; // Foam strength (gated by gWaterFoamEnabled && !gbGraphicsPinned); gates Water.frag foam
	vec2 f2WaterFoamReducedTextureOrigin INIT;
	float fWaterFoamTextureInverseTileSize INIT; // 1 / tile size; material position and derivatives remain per-fragment
	float fWaterFoamEdgeSoftness INIT;
	float fWaterFoamErosionCurve INIT;
	float fWaterFoamDistanceSoften INIT;
	vec2 f2WaterFoamBreakupReducedTextureOrigin INIT;
	float fWaterFoamBreakupInverseTileSize INIT; // 1 / breakup tile size; material position and derivatives remain per-fragment
	float fWaterFoamBreakupAmount INIT;
	// Visible-area retained foam (PopulateWaterFoam): ping-pong A/B targets sized by WaterExtraAreaDetailTextureSize
	// with world-sized-texel snapping and previous-area reprojection.
	vec4 f4WaterFoamArea INIT;
	AreaToUvLayout waterFoamAreaToUv INIT;
	AreaToUvLayout waterFoamPreviousAreaToUv INIT;
	vec4 f4WaterFoamPreviousVisibleArea INIT; // Prior frame's camera-cell-shifted f4VisibleArea (zeroed on reset/disable) so WaterFoam.comp backfills newly cropped shores
	vec2 f2WaterFoamTextureSizeInverse INIT;
	int iWaterFoamTextureIndex INIT; // Active target index in {0, 1} for Water.frag pFoamTextureSamplers[]
	float fWaterFoamEmissionRate INIT;
	float fWaterFoamJStart INIT;
	float fWaterFoamJInverseRange INIT; // 1 / (Jstart - min(Jfull, Jstart-0.001)), CPU-folded source threshold
	float fWaterFoamDecayRate INIT; // ln(2) / half-life, CPU-folded exact integration
	float fWaterFoamModelDepthInverse INIT; // 1 / gWaterFoamModelDepth, CPU-folded for the ModelFoam.frag underwater fade
	float fWaterFoamDeltaTime INIT;
	float fWaterFoamBackfillDeltaTime INIT; // Backfill step dt for newly exposed/reset WaterFoam.comp texels (0 when step count is 0)
	float fWaterFoamBackfillLowPhaseStep INIT; // gWaterLowTimeScale * fWaterFoamBackfillDeltaTime, CPU-folded for WaterFoam.comp backfill; MainLayout.pf4LowWavesTwo[i].z holds unscaled sqrt(9.81 * k)
	vec4 f4WaterFoamBackfillBeachWavePhaseStep INIT; // Per-component beach temporal rate * fWaterFoamBackfillDeltaTime, CPU-folded for WaterFoam.comp backfill
	float fWaterFoamBackfillBeachSetPhaseStep INIT; // gWaterBeachSetSpeed * fWaterFoamBackfillDeltaTime, CPU-folded for WaterFoam.comp backfill
	int32_t iWaterFoamBackfillStepCount INIT; // CPU-adaptive backfill step count, or 0 when emission rate <= 0
	int iWaterFoamReset INIT;
	int iWaterFoamEnabled INIT;
	// Normal map octaves, ordered band One's octaves One to Three, then band Two's, then band Three's.
	float pfWaterNormalScales[9] INIT; // Octave size multiplier * gLightingSampledNormals<Band>Size; rotated position and derivatives remain per-fragment
	vec2 pf2WaterNormalPhases[9] INIT; // Octave scale * absolute camera position rotated by the band + octave offset + octave speed multiplier * band scroll, reduced modulo 1 in double
	vec4 f4WaterNormalRotationOne INIT;
	vec4 f4WaterNormalRotationTwo INIT;
	vec4 f4WaterNormalRotationThree INIT;

	float fWaterOriginX INIT;
	float fWaterOriginY INIT;
	float fWaterTerrainHeightInverse INIT; // 1 / gWaterTerrainHeight, CPU-folded for the WaterDisplacement.comp shore taper
	float fWaterTerrainFadeInverse INIT; // 1 / gWaterTerrainFade (Water.frag alpha fade); unguarded.
	float fWaterDepthLookupTableFeather INIT;
	float fWaterDepthColorFeather INIT;
	float fWaterDepthColorFloor INIT;
	float fWaterUnderseaCompressionInverse INIT; // 1 / gWaterUnderseaCompression = TerrainElevation.frag undersea depth-curve pow() exponent
	float fWaterDepthReflectionFeatherInverse INIT; // 1 / max(fDayPercent * gWaterDepthReflectionFeather, kfEpsilon); floored so fDayPercent == 0 stays finite
	float fWaterDepthLookupTableSunsetFade INIT;
	float fWaterFresnel INIT;
	float fWaterColorBottom INIT;
	float fWaterColorHeightInverse INIT;
	float fWaterColorNoiseWeightOne INIT; // gWaterColorNoiseWeightOne * gWaterColorNoiseAmount
	float fWaterColorNoiseWeightTwo INIT; // gWaterColorNoiseWeightTwo * gWaterColorNoiseAmount
	float fWaterColorNoiseFrequencyOne INIT; // gWaterColorNoiseMultiplierOne * gWaterColorNoiseFrequency
	float fWaterColorNoiseFrequencyTwo INIT; // gWaterColorNoiseMultiplierTwo * gWaterColorNoiseFrequency
	vec2 f2WaterColorNoiseReducedOriginOne INIT; // fWaterColorNoiseFrequencyOne * absolute camera position, reduced modulo 1 in double
	vec2 f2WaterColorNoiseReducedOriginTwo INIT; // fWaterColorNoiseFrequencyTwo * absolute camera position, reduced modulo 1 in double
	float fWaterDirectional INIT;
	float fWaterBreakEndDepthInverse INIT; // 1 / gWaterBreakEndDepth, CPU-folded for WaterSpecular.h
	float fWaterBreakBlendStart INIT; // min(gWaterBreakStartDepth, gWaterBreakEndDepth), CPU-folded for ComputeBreakWeight (WaterBeach.h)
	float fWaterBreakBlendInverseRange INIT; // 1 / (gWaterBreakEndDepth - fWaterBreakBlendStart) when positive, 0 for the hard step, CPU-folded for ComputeBreakWeight (WaterBeach.h)
	float fWaterBreakBlendCurve INIT; // gWaterBreakBlendCurve exponent for pow(t, exponent); 1 is linear, below 1 introduces low earlier
	float fWaterMediumShoreFadeInverseWidth INIT; // 1 / gWaterMediumShoreSoftness when positive (0 disables), CPU-folded for the WaterDisplacement.comp medium-only shore fade
	float fWaterLowSteepness INIT;
	float fWaterWaveNormalBlend INIT;
	float fWaterLowAmplitude INIT;
	// Randomized patch blend strengths in [0, 1]; 0 keeps the plain read. One lattice per blended texture read, at that
	// read's own frequency.
	float fWaterNormalPatchBlendOne INIT; // Band One's octave One read; octaves Two and Three stay plain
	float fWaterNormalPatchBlendTwo INIT;
	float fWaterNormalPatchBlendThree INIT;
	float fWaterColorNoisePatchBlend INIT; // Covers both color-noise octaves
	float fWaterFoamTexturePatchBlend INIT;
	float fWaterFoamBreakupPatchBlend INIT;
	int32_t iWaterNormalExtraSamplePatchBlend INIT; // Nonzero: Skybox One's extra normal samples blend band octave One reads too
	PatchLatticeLayout pWaterNormalPatchLattices[3] INIT; // Octave One of bands One, Two, Three
	PatchLatticeLayout pWaterColorNoisePatchLattices[2] INIT; // Octaves One, Two
	PatchLatticeLayout waterFoamTexturePatchLattice INIT;
	PatchLatticeLayout waterFoamBreakupPatchLattice INIT;

	// Shore-directed beach waves and surf foam parameters (WaterUniforms.cpp -> TerrainElevation.frag, WaterDisplacement.comp, WaterFoam.comp, Water.frag).
	int32_t iWaterBeachEnabled INIT;
	float fWaterBeachShoreSdfMax INIT;
	float fWaterBeachShoreSdfMaxInverse INIT; // 1 / kfShoreSdfMaxMeters
	float fWaterBeachCropFadeStart INIT; // common::kfShoreDistanceEdgeTaperMeters
	vec2 f2TerrainElevationHalfInverseTexelMeters INIT; // 0.5 / texelMeters, CPU-folded for WaterDisplacement.comp central-difference gradient
	vec2 f2TerrainElevationInverseTexelMetersSquared INIT; // 1 / texelMeters^2, CPU-folded for WaterDisplacement.comp Laplacian curvature
	vec4 f4WaterBeachWavePhases INIT; // Per-component temporal phases, each reduced modulo 2*pi (AdvanceWaterBeachTime)
	float fWaterBeachSetPhase INIT;
	int32_t piWaterBeachNoiseOriginBase[2] INIT; // Cell-anchored integer lattice base in [0, kiWaterBeachNoiseWrapPeriod)
	vec2 f2WaterBeachNoiseOriginFraction INIT; // Cell-anchored fractional lattice offset in [0, 1)
	float fWaterBeachNoiseFrequency INIT;
	float fWaterBeachJitterAmplitude INIT; // Live alongshore phase jitter amplitude (gWaterBeachPhaseJitter).
	float fWaterBeachJitterMaxWavenumber INIT; // fWaterBeachJitterAmplitude * kfBeachNoiseMaxGradientFactor * noiseFrequency: conservative gradient bound of alongshore phase jitter for Nyquist filtering.
	float fWaterBeachWaveAmplitude INIT;
	float fWaterBeachOffshoreFadeEnd INIT;
	float fWaterBeachOffshoreFadeInverseRange INIT; // 1 / max(end - start, kfBeachOffshoreFadeMinimumWidthMeters), CPU-folded for WaterDisplacement.comp and Water.frag (BeachShoreAreaWeight).
	float fWaterBeachReefBoost INIT;
	float fWaterBeachWavenumberOffshore INIT; // 2*pi / gWaterBeachWavelengthOffshore, CPU-folded for EvaluateBeachShoaling.
	float fWaterBeachWavenumberDelta INIT; // kNear - kOff, CPU-folded for EvaluateBeachShoaling
	float fWaterBeachShoalDecayInverse INIT; // 1 / gWaterBeachShoalDecay, CPU-folded for EvaluateBeachShoaling.
	float fWaterBeachPhaseIntegralDecayScale INIT; // (kNear - kOff) * shoalDecay, CPU-folded for EvaluateBeachShoaling
	float fWaterBeachSteepness INIT; // gWaterBeachSteepness.
	vec2 f2WaterBeachBorderSlidePerUv INIT; // (1 - min(steepness, kfBeachBorderSlideSteepnessCap)) * visible-area (width, height), CPU-folded for the EvaluateBeachDisplacement border cap.
	float fWaterBeachCrestSharpness INIT; // Second-harmonic crest sharpening from gWaterBeachCrestSharpness; 0 keeps a sinusoid
	float fWaterBeachBreakerOffshoreEndInverse INIT; // 1 / gWaterBeachBreakerOffshoreEnd, where the WaterFoam.comp surf-zone foam fade ends
	float fWaterBeachSurfFoamEmission INIT; // gWaterBeachSurfFoamEmission * camera-height surf foam fade, CPU-folded so WaterFoam.comp surf compression fades independently of fWaterBeachAmplitudeScale
};

#endif // SHADER_WATER_LAYOUT_H
