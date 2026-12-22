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

// fScale is the published float the shaders multiply by, so the reduced origin and the shader's scaled
// camera-relative position stay in step.
inline float ReduceWaterOrigin(float fScale, double fPosition, double fPeriod)
{
	return static_cast<float>(std::fmod(static_cast<double>(fScale) * fPosition, fPeriod));
}

BeachShoalingBounds ComputeBeachShoalingBounds();
float ComputeGerstnerBandSteepness(float fSlope, float fChoppiness);
void PopulateWaterFoam(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime);

} // namespace engine

#endif // defined(BT_CLIENT)
