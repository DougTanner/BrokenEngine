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

// Slow wave-set modulation in [0.30, 1.0].
float BeachWaveSetEnvelope(GlobalLayout globalLayout, vec2 f2WorldPosition)
{
	float fNoise = BeachWrappedNoise(globalLayout, f2WorldPosition, 0x13579bdfu);
	return 0.65f + 0.35f * sin(globalLayout.water.fWaterBeachSetPhase + 2.0f * kfPi * fNoise);
}

// Per-component wavenumber ratios (ShaderLayoutsBase.h) and amplitude weights. The weights are nonnegative and sum to 1,
// which bounds the summed slide slope sum(k_eff,i * H_i) by fWaterBeachSteepness (EvaluateBeachDisplacement).
const vec4 kf4BeachWavenumberRatios = vec4(kfWaterBeachWavenumberRatioOne, kfWaterBeachWavenumberRatioTwo, kfWaterBeachWavenumberRatioThree, kfWaterBeachWavenumberRatioFour);
const vec4 kf4BeachAmplitudeWeights = vec4(0.22f, 0.26f, 0.28f, 0.24f);

struct BeachShoalingState
{
	float fEnvelope;
	float fWaterlineFade;
	float fWavenumber; // Base wavenumber; component i uses kf4BeachWavenumberRatios[i] times it
	vec4 f4Phase;
	float fSetEnvelope;
};

// Analytic shoaling profile over offshore fShoreSdf in [0, fWaterBeachShoreSdfMax] with a C1-continuous linear
// extension onto inland fShoreSdf < 0 at wavenumber kNear: offshore wavenumber rises or stays constant toward shore
// as kOff + (kNear - kOff) * exp(-s / gWaterBeachShoalDecay), and fPhaseIntegral is its exact integral. Every
// component shares the one alongshore jitter sample unscaled.
BeachShoalingState EvaluateBeachShoaling(GlobalLayout globalLayout, float fShoreSdf, vec2 f2WorldPosition)
{
	BeachShoalingState state;
	float fNormDist = clamp(fShoreSdf * globalLayout.water.fWaterBeachShoreSdfMaxInverse, 0.0f, 1.0f);
	float fOffshoreT = clamp((fNormDist - 0.55f) * (1.0f / 0.45f), 0.0f, 1.0f);
	float fOffshoreFade = 1.0f - fOffshoreT * fOffshoreT * (3.0f - 2.0f * fOffshoreT);
	float fWaterlineT = clamp(fShoreSdf * 0.4f, 0.0f, 1.0f);
	float fWaterlineFade = fWaterlineT * fWaterlineT * (3.0f - 2.0f * fWaterlineT);
	state.fEnvelope = fOffshoreFade * fWaterlineFade;
	state.fWaterlineFade = fWaterlineFade;

	float fPhaseIntegral;
	if (fShoreSdf >= 0.0f)
	{
		float fExpTerm = exp(-fShoreSdf * globalLayout.water.fWaterBeachShoalDecayInverse);
		state.fWavenumber = globalLayout.water.fWaterBeachWavenumberOffshore + globalLayout.water.fWaterBeachWavenumberDelta * fExpTerm;
		fPhaseIntegral = globalLayout.water.fWaterBeachWavenumberOffshore * fShoreSdf + globalLayout.water.fWaterBeachPhaseIntegralDecayScale * (1.0f - fExpTerm);
	}
	else
	{
		state.fWavenumber = globalLayout.water.fWaterBeachWavenumberOffshore + globalLayout.water.fWaterBeachWavenumberDelta;
		fPhaseIntegral = state.fWavenumber * fShoreSdf;
	}
	float fAlongshoreJitter = globalLayout.water.fWaterBeachJitterAmplitude * (BeachWrappedNoise(globalLayout, f2WorldPosition, 0x2468ace1u) - 0.5f);
	state.f4Phase = kf4BeachWavenumberRatios * fPhaseIntegral + globalLayout.water.f4WaterBeachWavePhases + vec4(fAlongshoreJitter);
	state.fSetEnvelope = BeachWaveSetEnvelope(globalLayout, f2WorldPosition);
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

#endif // WATER_BEACH_H
