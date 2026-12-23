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
	// Foam tiles (PopulateWaterFoam): the kept rectangle's minimum-corner tile is the reference; tiles are addressed by
	// their offset from it, and a tile's storage layer is slot.x + pool.x * slot.y.
	vec2 f2WaterFoamReferenceOrigin INIT; // Reference tile's minimum corner relative to fWaterOriginX/Y, reduced from its int64 lattice key in double
	uint32_t puiWaterFoamReferenceSlot[2] INIT; // Reference tile's slot per axis: its lattice key modulo puiWaterFoamPool, reduced on the CPU in int64
	uint32_t puiWaterFoamPool[2] INIT; // Allocated storage tile counts per axis
	uint32_t puiWaterFoamKeptTiles[2] INIT; // Current kept rectangle tile counts; WaterFoam.comp runs one workgroup layer per tile, row-major
	int32_t piWaterFoamPreviousTiles[4] INIT; // Previous kept rectangle clipped to the current one, inclusive tile offsets (min x, min y, max x, max y) from the current reference; empty on reset
	float fWaterFoamTileSize INIT; // Tile world size in meters
	float fWaterFoamTileInverseSize INIT;
	float fWaterFoamTexelSpacing INIT; // 1 / tile texel density, in meters
	float fWaterFoamTexelWavenumber INIT; // 2*pi / fWaterFoamTexelSpacing, CPU-folded Nyquist reference for the WaterFoam.comp surf crest
	uint32_t uiWaterFoamTileBorder INIT; // Simulated border texels on each layer side (std::bit_floor of the density), so per-layer mips stay inside the layer
	float fWaterFoamLayerBorderUv INIT; // Border texels / layer side, CPU-folded presentation layer UV
	float fWaterFoamLayerInteriorUv INIT; // Interior texels / layer side, CPU-folded presentation layer UV
	float fWaterFoamLayerUvPerMeter INIT; // 1 / (layer side * texel spacing), CPU-folded presentation gradients
	float fWaterFoamPresentationWeight INIT; // 1 at gameplay framing; above its ceiling, clamp(smallest visible-area margin inside the kept rectangle / tile size, 0, 1)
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
