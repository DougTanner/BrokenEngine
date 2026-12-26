#pragma once

#if defined(BT_CLIENT)

namespace engine
{

struct BeachShoalingBounds
{
	float fWavenumberOffshore = 0.0f;
	float fWavenumberDelta = 0.0f;
	float fShoalDecay = 0.0f;
	float fJitterAmplitude = 0.0f;
	float fJitterMaxWavenumber = 0.0f;
	float fMaxEffectiveWavelength = 0.0f;
};

// Beach component temporal rates relative to gWaterBeachWaveSpeed, near the square root of each wavenumber ratio
// (deep-water dispersion), so longer components travel faster.
inline constexpr double kpfBeachWaveRateRatios[] = {1.0, 0.911, 0.819, 0.735};
static_assert(std::size(kpfBeachWaveRateRatios) == std::extent_v<decltype(BeachContinuityReport::pfWavePhases)>);

// fScale is the published float the shaders multiply by, so the reduced origin and the shader's scaled
// camera-relative position stay in step.
inline float ReduceWaterOrigin(float fScale, double fPosition, double fPeriod)
{
	return static_cast<float>(std::fmod(static_cast<double>(fScale) * fPosition, fPeriod));
}

BeachShoalingBounds ComputeBeachShoalingBounds();
float ComputeGerstnerBandSteepness(float fSlope, float fChoppiness);
void PopulateWaterFoam(int64_t iCommandBuffer, shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime);

} // namespace engine

#endif // defined(BT_CLIENT)
