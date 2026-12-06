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
float BeachWrappedNoise(GlobalLayout globalLayout, vec2 f2WorldPosition, int iHarmonic, uint uiSeedOffset)
{
	float fHarmonic = float(iHarmonic);
	float fFreq = globalLayout.fWaterBeachNoiseFrequency * fHarmonic;
	vec2 f2LocalLattice = f2WorldPosition * fFreq;
	ivec2 i2LocalBase = ivec2(floor(f2LocalLattice));
	vec2 f2FracSum = (f2LocalLattice - vec2(i2LocalBase)) + globalLayout.f2WaterBeachNoiseOriginFraction * fHarmonic;
	ivec2 i2Carry = ivec2(floor(f2FracSum));
	ivec2 i2Base = ivec2(globalLayout.piWaterBeachNoiseOriginBase[0], globalLayout.piWaterBeachNoiseOriginBase[1]) * iHarmonic + i2LocalBase + i2Carry;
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
	float fNoise = BeachWrappedNoise(globalLayout, f2WorldPosition, 1, 0x13579bdfu);
	return 0.65f + 0.35f * sin(globalLayout.fWaterBeachSetPhase + 2.0f * kfPi * fNoise);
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

// Analytic shoaling profile over offshore fShoreSdf in [0, fWaterBeachShoreSdfMax]: wavenumber rises or stays constant
// toward shore as kOff + (kNear - kOff) * exp(-s / gWaterBeachShoalDecay), and fPhaseIntegral is its exact integral.
// Every component shares the one alongshore jitter sample unscaled.
BeachShoalingState EvaluateBeachShoaling(GlobalLayout globalLayout, float fShoreSdf, vec2 f2WorldPosition)
{
	BeachShoalingState state;
	float fNormDist = clamp(fShoreSdf * globalLayout.fWaterBeachShoreSdfMaxInverse, 0.0f, 1.0f);
	float fOffshoreT = clamp((fNormDist - 0.55f) * (1.0f / 0.45f), 0.0f, 1.0f);
	float fOffshoreFade = 1.0f - fOffshoreT * fOffshoreT * (3.0f - 2.0f * fOffshoreT);
	float fWaterlineT = clamp(fShoreSdf * 0.4f, 0.0f, 1.0f);
	float fWaterlineFade = fWaterlineT * fWaterlineT * (3.0f - 2.0f * fWaterlineT);
	state.fEnvelope = fOffshoreFade * fWaterlineFade;
	state.fWaterlineFade = fWaterlineFade;

	float fClampedShoreSdf = max(fShoreSdf, 0.0f);
	float fExpTerm = exp(-fClampedShoreSdf * globalLayout.fWaterBeachShoalDecayInverse);
	state.fWavenumber = globalLayout.fWaterBeachWavenumberOffshore + globalLayout.fWaterBeachWavenumberDelta * fExpTerm;
	float fPhaseIntegral = globalLayout.fWaterBeachWavenumberOffshore * fClampedShoreSdf + globalLayout.fWaterBeachPhaseIntegralDecayScale * (1.0f - fExpTerm);
	float fAlongshoreJitter = globalLayout.fWaterBeachJitterAmplitude * (BeachWrappedNoise(globalLayout, f2WorldPosition, 1, 0x2468ace1u) - 0.5f);
	state.f4Phase = kf4BeachWavenumberRatios * fPhaseIntegral + globalLayout.f4WaterBeachWavePhases + vec4(fAlongshoreJitter);
	state.fSetEnvelope = BeachWaveSetEnvelope(globalLayout, f2WorldPosition);
	return state;
}

// Combined crest signal in [-1, 1] that breaker foam and surf emission follow.
float BeachCrestSignal(BeachShoalingState state)
{
	return dot(kf4BeachAmplitudeWeights, sin(state.f4Phase));
}

// Offshore breaker crest coverage in [0, 1], ending smoothly at fWaterBeachBreakerOffshoreEnd (<= kfShoreSdfMaxMeters).
// The caller skips it while fWaterBeachBreakerFoamStrength is not positive.
float BeachBreakerFoamCoverage(GlobalLayout globalLayout, float fShoreSdf, vec2 f2WorldPosition)
{
	if (fShoreSdf <= 0.0f || fShoreSdf >= globalLayout.fWaterBeachBreakerOffshoreEnd)
	{
		return 0.0f;
	}
	float fNorm = clamp(fShoreSdf * globalLayout.fWaterBeachBreakerOffshoreEndInverse, 0.0f, 1.0f);
	float fZoneWeight = smoothstep(0.0f, 0.15f, fNorm) * (1.0f - smoothstep(0.55f, 1.0f, fNorm));
	if (fZoneWeight <= 0.0f)
	{
		return 0.0f;
	}
	BeachShoalingState shoal = EvaluateBeachShoaling(globalLayout, fShoreSdf, f2WorldPosition);
	float fCrest = smoothstep(0.30f, 0.92f, BeachCrestSignal(shoal));
	float fBreakup = 0.55f + 0.45f * BeachWrappedNoise(globalLayout, f2WorldPosition, 2, 0x51a7e31du);
	return clamp(fZoneWeight * fCrest * shoal.fSetEnvelope * fBreakup * globalLayout.fWaterBeachBreakerFoamStrength, 0.0f, 1.0f);
}

#endif // WATER_BEACH_H
