#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/MenuUtils.h"
#include "Ui/WaterWrappersBase.h"

namespace engine
{

void RenderWaterSection(TweaksScreen& rScreen)
{
	rScreen.WrapperSeparatorText("Isolation");
	WrapperToggle("Water Disable Low Waves", &gWaterDisableLowWaves);
	WrapperToggle("Water Disable Medium Waves", &gWaterDisableMediumWaves);
	WrapperToggle("Water Disable Beach Waves", &gWaterDisableBeachWaves);
	WrapperToggle("Water Disable Normal Textures", &gWaterDisableNormalTextures);
	rScreen.WrapperSlider("Water Medium Normal Blend", gWaterMediumNormalBlend);

	if (ImGui::BeginTabBar("WaterTabs"))
	{
		if (rScreen.BeginSubtab("Specular", 0))
		{
			if (ImGui::BeginTable("WaterSpecularColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Normals");
				rScreen.ChevronIndexSelector("Water Normal Index One", gWaterNormalIndexOne, TextureManager::kpWaterNormalNames);
				rScreen.WrapperSlider("Lighting Sampled Normals One Size", gLightingSampledNormalsOneSize, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight One Minimum", gLightingSampledNormalsWeightOneMinimum, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight One Maximum", gLightingSampledNormalsWeightOneMaximum, 1.0f);
				rScreen.WrapperSlider("Water Normal Rotation One", gWaterNormalRotationOne, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed One Minimum", gLightingSampledNormalsSpeedOneMinimum, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed One Maximum", gLightingSampledNormalsSpeedOneMaximum, 1.0f);
				rScreen.WrapperSlider("Water Normal Speed Direction One", gWaterNormalSpeedDirectionOne, 1.0f);
				rScreen.WrapperSlider("Water Normal Patch Blend One", gWaterNormalPatchBlendOne, 1.0f);

				rScreen.ChevronIndexSelector("Water Normal Index Two", gWaterNormalIndexTwo, TextureManager::kpWaterNormalNames);
				rScreen.WrapperSlider("Lighting Sampled Normals Two Size", gLightingSampledNormalsTwoSize, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Two Minimum", gLightingSampledNormalsWeightTwoMinimum, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Two Maximum", gLightingSampledNormalsWeightTwoMaximum, 1.0f);
				rScreen.WrapperSlider("Water Normal Rotation Two", gWaterNormalRotationTwo, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Two Minimum", gLightingSampledNormalsSpeedTwoMinimum, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Two Maximum", gLightingSampledNormalsSpeedTwoMaximum, 1.0f);
				rScreen.WrapperSlider("Water Normal Speed Direction Two", gWaterNormalSpeedDirectionTwo, 1.0f);
				rScreen.WrapperSlider("Water Normal Patch Blend Two", gWaterNormalPatchBlendTwo, 1.0f);

				rScreen.ChevronIndexSelector("Water Normal Index Three", gWaterNormalIndexThree, TextureManager::kpWaterNormalNames);
				rScreen.WrapperSlider("Lighting Sampled Normals Three Size", gLightingSampledNormalsThreeSize, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Three Minimum", gLightingSampledNormalsWeightThreeMinimum, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Three Maximum", gLightingSampledNormalsWeightThreeMaximum, 1.0f);
				rScreen.WrapperSlider("Water Normal Rotation Three", gWaterNormalRotationThree, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Three Minimum", gLightingSampledNormalsSpeedThreeMinimum, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Three Maximum", gLightingSampledNormalsSpeedThreeMaximum, 1.0f);
				rScreen.WrapperSlider("Water Normal Speed Direction Three", gWaterNormalSpeedDirectionThree, 1.0f);
				rScreen.WrapperSlider("Water Normal Patch Blend Three", gWaterNormalPatchBlendThree, 1.0f);

				rScreen.WrapperSlider("Water Depth Reflection Feather", gWaterDepthReflectionFeather, 1.0f);
				rScreen.WrapperSlider("Water Wave Normal Blend", gWaterWaveNormalBlend, 1.0f);

				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Skybox");
				rScreen.ChevronIndexSelector("Water Skybox Texture", gWaterSkyboxTexture, TextureManager::kCubemapEnvironmentNames);
				rScreen.WrapperSlider("Lighting Water Skybox Sun Bias Sunrise", gLightingWaterSkyboxSunBiasSunrise, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Sun Bias Noon", gLightingWaterSkyboxSunBiasNoon, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Normal Blend Wave", gLightingWaterSkyboxNormalBlendWave, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Intensity", gLightingWaterSkyboxIntensity, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Add", gLightingWaterSkyboxAdd, 1.0f);
				rScreen.WrapperSlider("Water Ambient Floor", gWaterAmbientFloor, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox One", gLightingWaterSkyboxOne, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Sunrise", gLightingWaterSkyboxOneSunrise, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Night", gLightingWaterSkyboxOneNight, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Power", gLightingWaterSkyboxOnePower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Normal Soften Sunrise", gLightingWaterSkyboxOneNormalSoftenSunrise, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Normal Soften Noon", gLightingWaterSkyboxOneNormalSoftenNoon, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox Two", gLightingWaterSkyboxTwo, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Sunrise", gLightingWaterSkyboxTwoSunrise, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Night", gLightingWaterSkyboxTwoNight, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Power", gLightingWaterSkyboxTwoPower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Normal Soften Sunrise", gLightingWaterSkyboxTwoNormalSoftenSunrise, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Normal Soften Noon", gLightingWaterSkyboxTwoNormalSoftenNoon, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox Three", gLightingWaterSkyboxThree, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Sunrise", gLightingWaterSkyboxThreeSunrise, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Night", gLightingWaterSkyboxThreeNight, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Power", gLightingWaterSkyboxThreePower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Normal Soften Sunrise", gLightingWaterSkyboxThreeNormalSoftenSunrise, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Normal Soften Noon", gLightingWaterSkyboxThreeNormalSoftenNoon, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox Level Of Detail", gLightingWaterSkyboxLevelOfDetail, 1.0f);

				rScreen.WrapperSeparatorText("Skybox One Sampling");
				rScreen.WrapperSlider("Water Skybox One Sample Count", gWaterSkyboxOneSampleCount, 1.0f);
				rScreen.WrapperSlider("Water Skybox One Sample Radius", gWaterSkyboxOneSampleRadius, 1.0f);
				rScreen.WrapperSlider("Water Skybox One Sample Blend", gWaterSkyboxOneSampleBlend, 1.0f);

				rScreen.WrapperSeparatorText("Height Darken");
				rScreen.WrapperSlider("Water Height Darken Top", gWaterHeightDarkenTop, 1.0f);
				rScreen.WrapperSlider("Water Height Darken Bottom", gWaterHeightDarkenBottom, 1.0f);
				rScreen.WrapperSlider("Water Height Darken Target", gWaterHeightDarkenTarget, 1.0f);
				rScreen.WrapperSlider("Water Height Darken Lighting", gWaterHeightDarkenLighting, 1.0f);

				ImGui::EndTable();
			}
			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Low", 1))
		{
			rScreen.WrapperSlider("Water Low Count", gWaterLowCount);

			rScreen.WrapperSeparatorText("Wave");
			rScreen.WrapperSlider("Water Low Direction Degrees", gWaterLowDirectionDegrees);
			rScreen.WrapperSlider("Water Low Spread Degrees", gWaterLowSpreadDegrees);
			rScreen.WrapperSlider("Water Low Wavelength Shortest", gWaterLowWavelengthShortest);
			rScreen.WrapperSlider("Water Low Wavelength Longest", gWaterLowWavelengthLongest);
			rScreen.WrapperSlider("Water Low Slope", gWaterLowSlope);
			rScreen.WrapperSlider("Water Low Choppiness", gWaterLowChoppiness);
			rScreen.WrapperSlider("Water Low Time Scale", gWaterLowTimeScale);

			rScreen.WrapperSeparatorText("Camera Fade");
			rScreen.WrapperSlider("Water Low Amplitude Fade Start", gWaterLowAmplitudeFadeStart);
			rScreen.WrapperSlider("Water Low Amplitude Fade End", gWaterLowAmplitudeFadeEnd);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Medium", 2))
		{
			rScreen.WrapperSeparatorText("Spectrum");
			rScreen.WrapperSlider("Water Medium Wind Speed", gWaterMediumWindSpeed);
			rScreen.WrapperSlider("Water Medium Wind Direction Degrees", gWaterMediumWindDirectionDegrees);
			rScreen.WrapperSlider("Water Medium Fetch", gWaterMediumFetch);
			rScreen.WrapperSlider("Water Medium Water Depth", gWaterMediumWaterDepth);
			rScreen.WrapperSlider("Water Medium Swell", gWaterMediumSwell);
			rScreen.WrapperSlider("Water Medium Directional Spread", gWaterMediumDirectionalSpread);
			rScreen.WrapperSlider("Water Medium Short Wave Damping", gWaterMediumShortWaveDamping);

			rScreen.WrapperSeparatorText("Wave");
			rScreen.WrapperSlider("Water Medium Time Scale", gWaterMediumTimeScale);
			rScreen.WrapperSlider("Water Medium Choppiness", gWaterMediumChoppiness);
			rScreen.WrapperSlider("Water Medium Asymmetry Skew", gWaterMediumAsymmetrySkew);
			rScreen.WrapperSlider("Water Medium Amplitude Scale", gWaterMediumAmplitudeScale);

			rScreen.WrapperSeparatorText("Cascades");
			WrapperToggle("Water Medium Cascade Two Enabled", &gWaterMediumCascadeTwoEnabled);
			rScreen.WrapperSlider("Water Medium Cascade Zero Resolution", gWaterMediumCascadeZeroResolution);
			rScreen.WrapperSlider("Water Medium Cascade One Resolution", gWaterMediumCascadeOneResolution);
			rScreen.WrapperSlider("Water Medium Cascade Two Resolution", gWaterMediumCascadeTwoResolution);
			rScreen.WrapperSlider("Water Medium Cascade Zero Size", gWaterMediumCascadeZeroSize);
			rScreen.WrapperSlider("Water Medium Cascade One Size", gWaterMediumCascadeOneSize);
			rScreen.WrapperSlider("Water Medium Cascade Two Size", gWaterMediumCascadeTwoSize);
			rScreen.WrapperSlider("Water Medium Cascade Zero Weight", gWaterMediumCascadeZeroWeight);
			rScreen.WrapperSlider("Water Medium Cascade One Weight", gWaterMediumCascadeOneWeight);
			rScreen.WrapperSlider("Water Medium Cascade Two Weight", gWaterMediumCascadeTwoWeight);

			rScreen.WrapperSeparatorText("Camera Fade");
			rScreen.WrapperSlider("Water Medium Amplitude Fade Start", gWaterMediumAmplitudeFadeStart);
			rScreen.WrapperSlider("Water Medium Amplitude Fade End", gWaterMediumAmplitudeFadeEnd);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Depth", 3))
		{
			rScreen.WrapperSeparatorText("Terrain Fade");
			rScreen.WrapperSlider("Water Terrain Height##Depth", gWaterTerrainHeight);
			rScreen.WrapperSlider("Water Terrain Fade", gWaterTerrainFade);

			rScreen.WrapperSeparatorText("Depth Color");
			rScreen.ChevronIndexSelector("Water Depth Lookup Table Texture", gWaterDepthLookupTableTexture, TextureManager::kpWaterDepthLutNames);
			rScreen.WrapperSlider("Water Depth Lookup Table Feather", gWaterDepthLookupTableFeather);
			rScreen.WrapperSlider("Water Depth Lookup Table Sunset Fade Power", gWaterDepthLookupTableSunsetFadePower);
			rScreen.WrapperSlider("Water Depth Lookup Table Sunset Fade Intensity", gWaterDepthLookupTableSunsetFadeIntensity);
			rScreen.WrapperSlider("Water Depth Color Feather", gWaterDepthColorFeather);
			rScreen.WrapperSlider("Water Depth Color Floor", gWaterDepthColorFloor);
			rScreen.WrapperSlider("Water Undersea Compression", gWaterUnderseaCompression);
			rScreen.WrapperSlider("Water Color Bottom", gWaterColorBottom);
			rScreen.WrapperSlider("Water Color Height", gWaterColorHeight);

			rScreen.WrapperSeparatorText("Fresnel");
			rScreen.WrapperSlider("Water Fresnel", gWaterFresnel);

			rScreen.WrapperSeparatorText("Color Noise");
			rScreen.ChevronIndexSelector("Water Color Noise Texture", gWaterColorNoiseTexture, TextureManager::kpNoiseTextureNames);
			rScreen.WrapperSlider("Water Color Noise Frequency", gWaterColorNoiseFrequency);
			rScreen.WrapperSlider("Water Color Noise Amount", gWaterColorNoiseAmount);
			rScreen.WrapperSlider("Water Color Noise Weight One", gWaterColorNoiseWeightOne);
			rScreen.WrapperSlider("Water Color Noise Multiplier One", gWaterColorNoiseMultiplierOne);
			rScreen.WrapperSlider("Water Color Noise Weight Two", gWaterColorNoiseWeightTwo);
			rScreen.WrapperSlider("Water Color Noise Multiplier Two", gWaterColorNoiseMultiplierTwo);
			rScreen.WrapperSlider("Water Color Noise Patch Blend", gWaterColorNoisePatchBlend);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Beach", 4))
		{
			rScreen.WrapperSeparatorText("Breaking");
			rScreen.WrapperSlider("Water Break Start Depth", gWaterBreakStartDepth);
			rScreen.WrapperSlider("Water Break End Depth", gWaterBreakEndDepth);
			rScreen.WrapperSlider("Water Break Blend Curve", gWaterBreakBlendCurve);
			rScreen.WrapperSlider("Water Medium Shore Softness", gWaterMediumShoreSoftness);

			rScreen.WrapperSeparatorText("Skybox Lobe Reduction");
			rScreen.WrapperSlider("Lighting Water Skybox One Beach Reduction", gLightingWaterSkyboxOneBeachReduction);
			rScreen.WrapperSlider("Lighting Water Skybox Two Beach Reduction", gLightingWaterSkyboxTwoBeachReduction);
			rScreen.WrapperSlider("Lighting Water Skybox Three Beach Reduction", gLightingWaterSkyboxThreeBeachReduction);

			rScreen.WrapperSeparatorText("Shore Waves");
			rScreen.WrapperSlider("Water Beach Wave Amplitude", gWaterBeachWaveAmplitude);
			rScreen.WrapperSlider("Water Terrain Height##Beach", gWaterTerrainHeight);
			rScreen.WrapperSlider("Water Beach Wavelength Offshore", gWaterBeachWavelengthOffshore);
			rScreen.WrapperSlider("Water Beach Wavelength Nearshore", gWaterBeachWavelengthNearshore);
			rScreen.WrapperSlider("Water Beach Shoal Decay", gWaterBeachShoalDecay);
			rScreen.WrapperSlider("Water Beach Offshore Fade Start", gWaterBeachOffshoreFadeStart);
			rScreen.WrapperSlider("Water Beach Offshore Fade End", gWaterBeachOffshoreFadeEnd);
			rScreen.WrapperSlider("Water Beach Steepness", gWaterBeachSteepness);
			rScreen.WrapperSlider("Water Beach Crest Sharpness", gWaterBeachCrestSharpness);
			rScreen.WrapperSlider("Water Beach Wave Speed", gWaterBeachWaveSpeed);
			rScreen.WrapperSlider("Water Beach Set Speed", gWaterBeachSetSpeed);
			rScreen.WrapperSlider("Water Beach Noise Frequency", gWaterBeachNoiseFrequency);
			rScreen.WrapperSlider("Water Beach Phase Jitter", gWaterBeachPhaseJitter);
			rScreen.WrapperSlider("Water Beach Reef Boost", gWaterBeachReefBoost);

			rScreen.WrapperSeparatorText("Surf Foam");
			rScreen.WrapperSlider("Water Beach Breaker Offshore End", gWaterBeachBreakerOffshoreEnd);
			rScreen.WrapperSlider("Water Beach Surf Foam Emission", gWaterBeachSurfFoamEmission);
			rScreen.WrapperSlider("Water Beach Surf Foam Fade Start", gWaterBeachSurfFoamFadeStart);
			rScreen.WrapperSlider("Water Beach Surf Foam Fade End", gWaterBeachSurfFoamFadeEnd);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Foam", 5))
		{
			WrapperToggle("Water Foam Enabled", &gWaterFoamEnabled);
			rScreen.WrapperSlider("Water Foam Texture Multiplier", gWaterFoamTextureMultiplier);
			rScreen.WrapperSlider("Water Foam Emission Rate", gWaterFoamEmissionRate);
			rScreen.WrapperSlider("Water Foam J Start", gWaterFoamJStart);
			rScreen.WrapperSlider("Water Foam J Full", gWaterFoamJFull);
			rScreen.WrapperSlider("Water Foam Half Life", gWaterFoamHalfLife);
			rScreen.WrapperSlider("Water Foam Model Depth", gWaterFoamModelDepth);
			rScreen.ChevronIndexSelector("Water Foam Texture Index", gWaterFoamTextureIndex, TextureManager::kpWaterFoamNames);
			rScreen.WrapperSlider("Water Foam Texture Tile Size", gWaterFoamTextureTileSize);
			rScreen.WrapperSlider("Water Foam Texture Strength", gWaterFoamTextureStrength);
			rScreen.WrapperSlider("Water Foam Texture Patch Blend", gWaterFoamTexturePatchBlend);
			rScreen.WrapperSlider("Water Foam Edge Softness", gWaterFoamEdgeSoftness);
			rScreen.WrapperSlider("Water Foam Erosion Curve", gWaterFoamErosionCurve);
			rScreen.WrapperSlider("Water Foam Distance Soften", gWaterFoamDistanceSoften);
			rScreen.ChevronIndexSelector("Water Foam Breakup Texture Index", gWaterFoamBreakupTextureIndex, TextureManager::kpNoiseTextureNames);
			rScreen.WrapperSlider("Water Foam Breakup Tile Size", gWaterFoamBreakupTileSize);
			rScreen.WrapperSlider("Water Foam Breakup Amount", gWaterFoamBreakupAmount);
			rScreen.WrapperSlider("Water Foam Breakup Patch Blend", gWaterFoamBreakupPatchBlend);
			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Break Repetition", 6))
		{
			rScreen.WrapperSlider("Patch Weight Threshold", gPatchWeightThreshold);
			WrapperToggle("Water Normal Patch Blend One Enabled", &gWaterNormalPatchBlendOneEnabled);
			WrapperToggle("Water Normal Patch Blend Two Enabled", &gWaterNormalPatchBlendTwoEnabled);
			WrapperToggle("Water Normal Patch Blend Three Enabled", &gWaterNormalPatchBlendThreeEnabled);
			WrapperToggle("Water Color Noise Patch Blend Enabled", &gWaterColorNoisePatchBlendEnabled);
			WrapperToggle("Water Foam Texture Patch Blend Enabled", &gWaterFoamTexturePatchBlendEnabled);
			WrapperToggle("Water Foam Breakup Patch Blend Enabled", &gWaterFoamBreakupPatchBlendEnabled);
			WrapperToggle("Water Normal Extra Sample Patch Blend Enabled", &gWaterNormalExtraSamplePatchBlendEnabled);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace engine

#endif // BT_CLIENT
