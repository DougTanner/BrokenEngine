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
	vec4 f4WaterFoamArea INIT;
	vec4 f4WaterFoamPreviousArea INIT;
	vec2 f2WaterFoamAreaSize INIT; // (right-left, top-bottom), CPU-folded texel-center mapping
	vec2 f2WaterFoamAreaInverseSize INIT; // 1 / current area size, CPU-folded fragment mapping
	vec2 f2WaterFoamPreviousAreaInverseSize INIT; // 1 / previous area size, CPU-folded history reprojection
	float fWaterFoamHistoryMip INIT; // log2(current / previous nominal footprint width) when nominal footprint width grows, 0 on reset or otherwise; CPU-folded for hardware trilinear mip sampling
	float fWaterFoamEmissionRate INIT;
	float fWaterFoamJStart INIT;
	float fWaterFoamJInverseRange INIT; // 1 / (Jstart - min(Jfull, Jstart-0.001)), CPU-folded source threshold
	float fWaterFoamDecayRate INIT; // ln(2) / half-life, CPU-folded exact integration
	float fWaterFoamDeltaTime INIT;
	int iWaterFoamReset INIT;
	int iWaterFoamEnabled INIT;
	float fWaterReducedNormalOriginX INIT;
	float fWaterReducedNormalOriginY INIT;
	float fWaterReducedNormalOriginTwoX INIT;
	float fWaterReducedNormalOriginTwoY INIT;
	float fWaterReducedNormalOriginThreeX INIT;
	float fWaterReducedNormalOriginThreeY INIT;
	vec4 f4WaterNormalRotationOne INIT;
	vec4 f4WaterNormalRotationTwo INIT;
	vec4 f4WaterNormalRotationThree INIT;

	float fWaterOriginX INIT;
	float fWaterOriginY INIT;
	float fWaterTerrainHeight INIT;
	float fWaterTerrainFadeInverse INIT; // 1 / gWaterTerrainFade (Water.frag alpha fade); unguarded.
	float fWaterDepthLookupTableFeather INIT;
	float fWaterDepthColorFeather INIT;
	float fWaterDepthColorFloor INIT;
	float fWaterUnderseaCompressionInverse INIT; // 1 / gWaterUnderseaCompression = TerrainElevation.frag undersea depth-curve pow() exponent
	float fWaterDepthReflectionFeatherInverse INIT; // 1 / max(fDayPercent * gWaterDepthReflectionFeather, kfEpsilon); floored so fDayPercent == 0 stays finite
	float fWaterColorNoiseFrequency INIT;
	float fWaterDepthLookupTableSunsetFade INIT;
	float fWaterFresnel INIT;
	float fWaterColorBottom INIT;
	float fWaterColorHeightInverse INIT;
	float fWaterColorNoiseAmount INIT;
	float fWaterColorNoiseWeightOne INIT;
	float fWaterColorNoiseWeightTwo INIT;
	float fWaterColorNoiseMultiplierOne INIT;
	float fWaterColorNoiseMultiplierTwo INIT;
	float fWaterDirectional INIT;
	float fWaterBreakEndDepthInverse INIT; // 1 / gWaterBreakEndDepth, CPU-folded for WaterSpecular.h
	float fWaterBreakBlendStart INIT; // min(gWaterBreakStartDepth, gWaterBreakEndDepth), CPU-folded for WaterDisplacement.comp
	float fWaterBreakBlendInverseRange INIT; // 1 / (gWaterBreakEndDepth - fWaterBreakBlendStart) when positive, 0 for the hard step, CPU-folded for WaterDisplacement.comp
	float fWaterBreakBlendCurve INIT; // gWaterBreakBlendCurve exponent for pow(t, exponent); 1 is linear, below 1 introduces low earlier
	float fWaterMediumShoreFadeInverseWidth INIT; // 1 / gWaterMediumShoreSoftness when positive (0 disables), CPU-folded for the WaterDisplacement.comp medium-only shore fade
	float fWaterLowSteepness INIT;
	float fWaterWaveNormalBlend INIT;
	float fWaterLowAmplitude INIT;
	float fWaterReducedNormalTimeX INIT;
	float fWaterReducedNormalTimeY INIT;
	float fWaterReducedNormalTimeTwoX INIT;
	float fWaterReducedNormalTimeTwoY INIT;
	float fWaterReducedNormalTimeThreeX INIT;
	float fWaterReducedNormalTimeThreeY INIT;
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

	// Shore-directed beach waves, swash, and surf foam parameters (WaterUniforms.cpp, WaterFoamUniforms.cpp -> TerrainElevation.frag, WaterDisplacement.comp, WaterFoam.comp, Water.frag, Water.vert).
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
	float fWaterBeachBreakerOffshoreEndInverse INIT; // 1 / gWaterBeachBreakerOffshoreEnd, where the WaterDisplacement.comp surf-zone foam fade ends
	float fWaterBeachSurfFoamEmission INIT; // gWaterBeachSurfFoamEmission * camera-height surf foam fade, CPU-folded so WaterDisplacement.comp surf compression fades independently of fWaterBeachAmplitudeScale
	float fWaterBeachSwashRunupHeight INIT;
	float fWaterBeachSwashWetnessMarginInverse INIT; // 1 / max(0.15 * gWaterBeachSwashRunupHeight, 0.05), CPU-folded for WaterDisplacement.comp swash wetness ramp
	float fWaterBeachSwashSheetThickness INIT;
	float fWaterBeachSwashMaxInland INIT;
	float fWaterBeachSwashMaxInlandInverse INIT; // 1 / gWaterBeachSwashMaxInland, CPU-folded for WaterDisplacement.comp and WaterFoam.comp inland fade
	float fWaterBeachSwashFoamInlandDecayRate INIT; // fDecayRate * inlandDecayScale, CPU-folded; WaterFoam.comp gates reads
};

#endif // SHADER_WATER_LAYOUT_H
