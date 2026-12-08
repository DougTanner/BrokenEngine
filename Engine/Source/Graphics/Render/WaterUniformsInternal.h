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

BeachShoalingBounds ComputeBeachShoalingBounds();
float ComputeGerstnerBandSteepness(float fSlope, float fChoppiness);
float ComputeWaterFoamAltitudeBlend(float fCameraFraming);
float ComputeWaterFoamEmissionRate(float fCameraFraming);
void PopulateWaterFoam(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime);

} // namespace engine

#endif // defined(BT_CLIENT)
