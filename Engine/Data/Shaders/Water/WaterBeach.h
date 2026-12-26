#if !defined(WATER_BEACH_H)
#define WATER_BEACH_H

#include "ShaderRandom.h"

// Periodic-lattice hash wrapped modulo kiWaterBeachNoiseWrapPeriod (power of two) so distant camera-cell crossings
// produce identical values at any fixed world point.
float BeachLatticeHash(ivec2 i2Cell, uint uiSeedOffset)
{
	uint uiMask = uint(kiWaterBeachNoiseWrapPeriod - 1);
	uint uiX = uint(i2Cell.x) & uiMask;
	uint uiY = uint(i2Cell.y) & uiMask;
	RandomEngine rng = SeedRandomEngine(uiX * 73856093u ^ uiY * 19349663u ^ uiSeedOffset);
	return Random01(rng);
}

// Wrapped 2D value noise using cell-anchored integer base and fractional offset so distant camera-cell crossings
// stay continuous without float32 origin cancellation.
float BeachWrappedNoise(GlobalLayout globalLayout, vec2 f2WorldPosition, uint uiSeedOffset)
{
	vec2 f2LocalLattice = f2WorldPosition * globalLayout.water.fWaterBeachNoiseFrequency;
	ivec2 i2LocalBase = ivec2(floor(f2LocalLattice));
	vec2 f2FracSum = (f2LocalLattice - vec2(i2LocalBase)) + globalLayout.water.f2WaterBeachNoiseOriginFraction;
	ivec2 i2Carry = ivec2(floor(f2FracSum));
	ivec2 i2Base = ivec2(globalLayout.water.piWaterBeachNoiseOriginBase[0], globalLayout.water.piWaterBeachNoiseOriginBase[1]) + i2LocalBase + i2Carry;
	vec2 f2Frac = f2FracSum - vec2(i2Carry);
	vec2 f2Blend = f2Frac * f2Frac * (3.0f - 2.0f * f2Frac);
	float f00 = BeachLatticeHash(i2Base + ivec2(0, 0), uiSeedOffset);
	float f10 = BeachLatticeHash(i2Base + ivec2(1, 0), uiSeedOffset);
	float f01 = BeachLatticeHash(i2Base + ivec2(0, 1), uiSeedOffset);
	float f11 = BeachLatticeHash(i2Base + ivec2(1, 1), uiSeedOffset);
	float fX0 = mix(f00, f10, f2Blend.x);
	float fX1 = mix(f01, f11, f2Blend.x);
	return mix(fX0, fX1, f2Blend.y);
}

// Per-component wavenumber ratios (ShaderLayoutsBase.h) and amplitude weights. The weights are nonnegative and sum to 1,
// which bounds the summed slide slope sum(k_eff,i * H_i) by fWaterBeachSteepness (EvaluateBeachDisplacement).
const vec4 kf4BeachWavenumberRatios = vec4(kfWaterBeachWavenumberRatioOne, kfWaterBeachWavenumberRatioTwo, kfWaterBeachWavenumberRatioThree, kfWaterBeachWavenumberRatioFour);
const vec4 kf4BeachAmplitudeWeights = vec4(0.22f, 0.26f, 0.28f, 0.24f);

struct BeachShoalingState
{
	float fWavenumber; // Base wavenumber; component i uses kf4BeachWavenumberRatios[i] times it
	vec4 f4Phase;
	float fSetPhase;
	float fSetEnvelope; // Slow wave-set modulation in [0.30, 1.0]
};

// Analytic shoaling profile over offshore fShoreSdf in [0, fWaterBeachShoreSdfMax]: wavenumber rises or stays constant
// toward shore as kOff + (kNear - kOff) * exp(-s / gWaterBeachShoalDecay), and fPhaseIntegral is its exact integral.
// Every component shares the one alongshore jitter sample unscaled.
BeachShoalingState EvaluateBeachShoaling(GlobalLayout globalLayout, float fShoreSdf, vec2 f2WorldPosition)
{
	BeachShoalingState state;
	float fExpTerm = exp(-fShoreSdf * globalLayout.water.fWaterBeachShoalDecayInverse);
	state.fWavenumber = globalLayout.water.fWaterBeachWavenumberOffshore + globalLayout.water.fWaterBeachWavenumberDelta * fExpTerm;
	float fPhaseIntegral = globalLayout.water.fWaterBeachWavenumberOffshore * fShoreSdf + globalLayout.water.fWaterBeachPhaseIntegralDecayScale * (1.0f - fExpTerm);
	float fAlongshoreJitter = globalLayout.water.fWaterBeachJitterAmplitude * (BeachWrappedNoise(globalLayout, f2WorldPosition, 0x2468ace1u) - 0.5f);
	state.f4Phase = kf4BeachWavenumberRatios * fPhaseIntegral + globalLayout.water.f4WaterBeachWavePhases + vec4(fAlongshoreJitter);
	float fSetNoise = BeachWrappedNoise(globalLayout, f2WorldPosition, 0x13579bdfu);
	state.fSetPhase = globalLayout.water.fWaterBeachSetPhase + 2.0f * kfPi * fSetNoise;
	state.fSetEnvelope = 0.65f + 0.35f * sin(state.fSetPhase);
	return state;
}

// Smooth beach-wave offshore fade: zero from fWaterBeachOffshoreFadeEnd outward, rising to one toward shore.
float BeachOffshoreFade(GlobalLayout globalLayout, float fCropShoreSdf)
{
	float fOffshoreT = clamp((globalLayout.water.fWaterBeachOffshoreFadeEnd - fCropShoreSdf) * globalLayout.water.fWaterBeachOffshoreFadeInverseRange, 0.0f, 1.0f);
	return fOffshoreT * fOffshoreT * (3.0f - 2.0f * fOffshoreT);
}

// Beach-wave shore area weight from composite elevation B/A: the offshore fade times the crop weight, so it is zero in
// open ocean, where A clears to zero. The low-wave break weight and skybox-lobe reductions apply only inside it.
float BeachShoreAreaWeight(GlobalLayout globalLayout, vec4 f4ElevationSdf)
{
	return BeachOffshoreFade(globalLayout, -f4ElevationSdf.z) * f4ElevationSdf.w;
}

float ComputeBreakWeight(GlobalLayout globalLayout, float fDepth, float fInverseRange)
{
	if (fInverseRange > 0.0f)
	{
		float fBreakBlend = clamp((fDepth - globalLayout.water.fWaterBreakBlendStart) * fInverseRange, 0.0f, 1.0f);
		return pow(fBreakBlend, globalLayout.water.fWaterBreakBlendCurve);
	}
	return step(globalLayout.water.fWaterBreakBlendStart, fDepth);
}

// Low-frequency Gerstner band weight at one elevation-crop sample, shared by its displacement and its foam compression:
// zero on land, and the break attenuates low waves only inside the beach-wave shore area; elsewhere they stay at full
// weight.
float ComputeLowWaveWeight(GlobalLayout globalLayout, vec4 f4ElevationSdf)
{
	float fTerrainElevation = f4ElevationSdf.x;
	if (fTerrainElevation >= 0.0f)
	{
		return 0.0f;
	}
	float fDepth = max(-fTerrainElevation, 0.0f);
	return mix(1.0f, ComputeBreakWeight(globalLayout, fDepth, globalLayout.water.fWaterBreakBlendInverseRange), BeachShoreAreaWeight(globalLayout, f4ElevationSdf));
}

bool HasBeachTapSupport(GlobalLayout globalLayout, vec4 f4ElevationSdf)
{
	float fCropShoreSdf = -f4ElevationSdf.z;
	if (f4ElevationSdf.w <= 0.0f || fCropShoreSdf <= 0.0f || fCropShoreSdf >= globalLayout.water.fWaterBeachShoreSdfMax - 1.0e-3f)
	{
		return false;
	}
	return fCropShoreSdf < globalLayout.water.fWaterBeachOffshoreFadeEnd || globalLayout.water.fWaterBeachReefBoost > 0.0f;
}

// Reef response fades from full at zero depth to none at this composite (undersea-compressed) depth.
const float kfBeachReefDepthMeters = 3.0f;

struct BeachCrest
{
	BeachShoalingState shoal; // Unset when the beach envelope is zero; f4BaseComponentWeight and f4ComponentWeight are then all zero
	vec2 f2OffshoreDir;
	float fCurvature;
	vec4 f4EffectiveWavenumber;
	vec4 f4BaseComponentWeight; // Component weights without the time-varying set envelope (for WaterFoam.comp backfill)
	vec4 f4ComponentWeight; // All zero when the point has no beach wave contribution
	vec4 f4Sharpness; // Second-harmonic crest sharpness, Nyquist-filtered when fNyquistWavenumber > 0 (for WaterFoam.comp backfill)
	vec4 f4Profile;
	float fSurfCrest; // Positive crest, zero when the beach wave amplitude is zero
};

// Beach component weights, crest profile, and unflattened surf crest at one elevation-crop point that has tap support
// (HasBeachTapSupport). fNyquistWavenumber is 2*pi over the caller's sample spacing (<= 0 bypasses Nyquist filtering),
// and fAmplitudeScale multiplies every component weight.
BeachCrest EvaluateBeachCrest(GlobalLayout globalLayout, sampler2D elevationSampler, vec2 f2Texcoord, vec2 f2WorldPosition, vec4 f4ElevationSdf, float fNyquistWavenumber, float fAmplitudeScale)
{
	BeachCrest crest;
	crest.f2OffshoreDir = vec2(0.0f);
	crest.fCurvature = 0.0f;
	crest.f4EffectiveWavenumber = vec4(1.0f);
	crest.f4BaseComponentWeight = vec4(0.0f);
	crest.f4ComponentWeight = vec4(0.0f);
	crest.f4Sharpness = vec4(0.0f);
	crest.f4Profile = vec4(0.0f);
	crest.fSurfCrest = 0.0f;

	float fTerrainZ = f4ElevationSdf.x;
	float fCropShoreSdf = -f4ElevationSdf.z;
	float fCropWeight = f4ElevationSdf.w;

	float fNormDist = clamp(fCropShoreSdf * globalLayout.water.fWaterBeachShoreSdfMaxInverse, 0.0f, 1.0f);
	float fShoreRangeT = clamp((fNormDist - 0.55f) * (1.0f / 0.45f), 0.0f, 1.0f);
	float fShoreRangeFade = 1.0f - fShoreRangeT * fShoreRangeT * (3.0f - 2.0f * fShoreRangeT);
	float fWaterlineT = clamp(fCropShoreSdf * 0.4f, 0.0f, 1.0f);
	float fWaterlineFade = fWaterlineT * fWaterlineT * (3.0f - 2.0f * fWaterlineT);
	float fShoreRangeEnvelope = fShoreRangeFade * fWaterlineFade;

	float fWaveEnvelope = BeachOffshoreFade(globalLayout, fCropShoreSdf) * fWaterlineFade;
	float fReefEnvelope = 0.0f;
	if (globalLayout.water.fWaterBeachReefBoost > 0.0f)
	{
		float fTapDepth = max(-fTerrainZ, 0.0f);
		float fShallowSignal = 1.0f - smoothstep(0.0f, kfBeachReefDepthMeters, fTapDepth);
		fReefEnvelope = fShallowSignal * globalLayout.water.fWaterBeachReefBoost * fShoreRangeEnvelope;
	}
	float fEnvelope = min(fWaveEnvelope + fReefEnvelope, fWaterlineFade);
	if (fEnvelope <= 0.0f)
	{
		return crest;
	}
	crest.shoal = EvaluateBeachShoaling(globalLayout, fCropShoreSdf, f2WorldPosition);

	float fSdfPosX = -textureLodOffset(elevationSampler, f2Texcoord, 0.0f, ivec2(1, 0)).z;
	float fSdfNegX = -textureLodOffset(elevationSampler, f2Texcoord, 0.0f, ivec2(-1, 0)).z;
	float fSdfPosY = -textureLodOffset(elevationSampler, f2Texcoord, 0.0f, ivec2(0, 1)).z;
	float fSdfNegY = -textureLodOffset(elevationSampler, f2Texcoord, 0.0f, ivec2(0, -1)).z;
	// VisibleArea UV +Y maps to world -Y (VisibleAreaToWorld).
	vec2 f2GradSdf = vec2((fSdfPosX - fSdfNegX) * globalLayout.water.f2TerrainElevationHalfInverseTexelMeters.x, -(fSdfPosY - fSdfNegY) * globalLayout.water.f2TerrainElevationHalfInverseTexelMeters.y);
	float fGradLen = length(f2GradSdf);
	float fGradWeight = smoothstep(0.05f, 0.5f, fGradLen);
	if (fGradWeight <= 0.0f)
	{
		return crest;
	}

	crest.f2OffshoreDir = f2GradSdf / fGradLen;
	// Converging coves have negative shore-SDF Laplacian; negate so positive curvature damps only converging coves.
	crest.fCurvature = (2.0f * fCropShoreSdf - fSdfPosX - fSdfNegX) * globalLayout.water.f2TerrainElevationInverseTexelMetersSquared.x
	                 + (2.0f * fCropShoreSdf - fSdfPosY - fSdfNegY) * globalLayout.water.f2TerrainElevationInverseTexelMetersSquared.y;

	// Component i: k_eff,i = r_i * k(s) * max(|grad s|, 1) plus the unscaled jitter bound, with its own Nyquist weight
	// and a second-harmonic Nyquist weight at half its wavelength when fNyquistWavenumber > 0.
	float fEffectiveGradScale = max(fGradLen, 1.0f);
	crest.f4EffectiveWavenumber = kf4BeachWavenumberRatios * (crest.shoal.fWavenumber * fEffectiveGradScale) + globalLayout.water.fWaterBeachJitterMaxWavenumber;
	vec4 f4NyquistWeight = vec4(1.0f);
	vec4 f4HarmonicNyquistWeight = vec4(1.0f);
	if (fNyquistWavenumber > 0.0f)
	{
		vec4 f4EffectiveSamples = fNyquistWavenumber / crest.f4EffectiveWavenumber;
		f4NyquistWeight = smoothstep(vec4(2.0f), vec4(4.0f), f4EffectiveSamples);
		f4HarmonicNyquistWeight = smoothstep(vec4(2.0f), vec4(4.0f), 0.5f * f4EffectiveSamples);
	}
	// w_i * g_i: amplitude weight times the envelope, Nyquist, gradient, crop, and amplitude-scale weights;
	// f4ComponentWeight additionally folds in the time-varying set envelope.
	crest.f4BaseComponentWeight = kf4BeachAmplitudeWeights * f4NyquistWeight * (fEnvelope * fGradWeight * fCropWeight * fAmplitudeScale);
	crest.f4ComponentWeight = crest.f4BaseComponentWeight * crest.shoal.fSetEnvelope;

	// sin(phi) - 0.25 * c * cos(2 * phi), written through sin(phi) alone; c <= 1 keeps one crest and one trough per period.
	vec4 f4Sin = sin(crest.shoal.f4Phase);
	crest.f4Sharpness = globalLayout.water.fWaterBeachCrestSharpness * f4HarmonicNyquistWeight;
	crest.f4Profile = f4Sin + 0.25f * crest.f4Sharpness * (2.0f * f4Sin * f4Sin - 1.0f);
	crest.fSurfCrest = globalLayout.water.fWaterBeachWaveAmplitude > 0.0f ? max(dot(crest.f4ComponentWeight, crest.f4Profile), 0.0f) : 0.0f;
	return crest;
}

// Re-evaluates the unflattened beach surf crest at a past time offset using the spatial state already resolved by
// EvaluateBeachCrest (zero extra texture or noise reads). Beach phases advance positively with time, so rewinding to
// t - tau subtracts the positive phase offsets.
float EvaluateBeachSurfCrestAtPastTime(BeachCrest crest, vec4 f4WavePhaseOffset, float fSetPhaseOffset)
{
	float fSetEnvelope = 0.65f + 0.35f * sin(crest.shoal.fSetPhase - fSetPhaseOffset);
	vec4 f4Sin = sin(crest.shoal.f4Phase - f4WavePhaseOffset);
	vec4 f4Profile = f4Sin + 0.25f * crest.f4Sharpness * (2.0f * f4Sin * f4Sin - 1.0f);
	return fSetEnvelope * max(dot(crest.f4BaseComponentWeight, f4Profile), 0.0f);
}

#endif // WATER_BEACH_H
