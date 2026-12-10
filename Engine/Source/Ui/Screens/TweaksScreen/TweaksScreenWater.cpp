#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/MenuUtils.h"
#include "Ui/WaterWrappersBase.h"

namespace engine
{

void RenderWaterSection(TweaksScreen& rScreen)
{
	int64_t iSection = giTweakSectionWater;

	rScreen.WrapperSeparatorText("Isolation");
	WrapperToggle("Water Disable Low Waves", &gWaterDisableLowWaves);
	WrapperToggle("Water Disable Medium Waves", &gWaterDisableMediumWaves);
	WrapperToggle("Water Disable Beach Waves", &gWaterDisableBeachWaves);
	WrapperToggle("Water Disable Normal Textures", &gWaterDisableNormalTextures);
	rScreen.WrapperSlider("Water Medium Normal Blend", gWaterMediumNormalBlend, iSection);

	if (ImGui::BeginTabBar("WaterTabs"))
	{
		if (rScreen.BeginSubtab("Specular", iSection, 0))
		{
			if (ImGui::BeginTable("WaterSpecularColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Normals");
				rScreen.ChevronIndexSelector("Water Normal Index One", gWaterNormalIndexOne, TextureManager::kpWaterNormalNames);
				rScreen.WrapperSlider("Lighting Sampled Normals One Size", gLightingSampledNormalsOneSize, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight One Minimum", gLightingSampledNormalsWeightOneMinimum, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight One Maximum", gLightingSampledNormalsWeightOneMaximum, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Rotation One", gWaterNormalRotationOne, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed One Minimum", gLightingSampledNormalsSpeedOneMinimum, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed One Maximum", gLightingSampledNormalsSpeedOneMaximum, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Speed Direction One", gWaterNormalSpeedDirectionOne, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Patch Blend One", gWaterNormalPatchBlendOne, iSection, 1.0f);

				rScreen.ChevronIndexSelector("Water Normal Index Two", gWaterNormalIndexTwo, TextureManager::kpWaterNormalNames);
				rScreen.WrapperSlider("Lighting Sampled Normals Two Size", gLightingSampledNormalsTwoSize, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Two Minimum", gLightingSampledNormalsWeightTwoMinimum, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Two Maximum", gLightingSampledNormalsWeightTwoMaximum, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Rotation Two", gWaterNormalRotationTwo, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Two Minimum", gLightingSampledNormalsSpeedTwoMinimum, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Two Maximum", gLightingSampledNormalsSpeedTwoMaximum, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Speed Direction Two", gWaterNormalSpeedDirectionTwo, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Patch Blend Two", gWaterNormalPatchBlendTwo, iSection, 1.0f);

				rScreen.ChevronIndexSelector("Water Normal Index Three", gWaterNormalIndexThree, TextureManager::kpWaterNormalNames);
				rScreen.WrapperSlider("Lighting Sampled Normals Three Size", gLightingSampledNormalsThreeSize, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Three Minimum", gLightingSampledNormalsWeightThreeMinimum, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Weight Three Maximum", gLightingSampledNormalsWeightThreeMaximum, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Rotation Three", gWaterNormalRotationThree, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Three Minimum", gLightingSampledNormalsSpeedThreeMinimum, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Sampled Normals Speed Three Maximum", gLightingSampledNormalsSpeedThreeMaximum, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Speed Direction Three", gWaterNormalSpeedDirectionThree, iSection, 1.0f);
				rScreen.WrapperSlider("Water Normal Patch Blend Three", gWaterNormalPatchBlendThree, iSection, 1.0f);

				rScreen.WrapperSlider("Water Depth Reflection Feather", gWaterDepthReflectionFeather, iSection, 1.0f);
				rScreen.WrapperSlider("Water Wave Normal Blend", gWaterWaveNormalBlend, iSection, 1.0f);

				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Skybox");
				rScreen.ChevronIndexSelector("Water Skybox Texture", gWaterSkyboxTexture, TextureManager::kpPrefilteredCubemapNames);
				rScreen.WrapperSlider("Lighting Water Skybox Sun Bias Sunrise", gLightingWaterSkyboxSunBiasSunrise, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Sun Bias Noon", gLightingWaterSkyboxSunBiasNoon, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Normal Blend Wave", gLightingWaterSkyboxNormalBlendWave, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Intensity", gLightingWaterSkyboxIntensity, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Add", gLightingWaterSkyboxAdd, iSection, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox One", gLightingWaterSkyboxOne, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Sunrise", gLightingWaterSkyboxOneSunrise, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Night", gLightingWaterSkyboxOneNight, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Power", gLightingWaterSkyboxOnePower, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Normal Soften Sunrise", gLightingWaterSkyboxOneNormalSoftenSunrise, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox One Normal Soften Noon", gLightingWaterSkyboxOneNormalSoftenNoon, iSection, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox Two", gLightingWaterSkyboxTwo, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Sunrise", gLightingWaterSkyboxTwoSunrise, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Night", gLightingWaterSkyboxTwoNight, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Power", gLightingWaterSkyboxTwoPower, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Normal Soften Sunrise", gLightingWaterSkyboxTwoNormalSoftenSunrise, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Two Normal Soften Noon", gLightingWaterSkyboxTwoNormalSoftenNoon, iSection, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox Three", gLightingWaterSkyboxThree, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Sunrise", gLightingWaterSkyboxThreeSunrise, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Night", gLightingWaterSkyboxThreeNight, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Power", gLightingWaterSkyboxThreePower, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Normal Soften Sunrise", gLightingWaterSkyboxThreeNormalSoftenSunrise, iSection, 1.0f);
				rScreen.WrapperSlider("Lighting Water Skybox Three Normal Soften Noon", gLightingWaterSkyboxThreeNormalSoftenNoon, iSection, 1.0f);

				ImGui::Spacing();
				rScreen.WrapperSlider("Lighting Water Skybox Level Of Detail", gLightingWaterSkyboxLevelOfDetail, iSection, 1.0f);

				rScreen.WrapperSeparatorText("Skybox One Sampling");
				rScreen.WrapperSlider("Water Skybox One Sample Count", gWaterSkyboxOneSampleCount, iSection, 1.0f);
				rScreen.WrapperSlider("Water Skybox One Sample Radius", gWaterSkyboxOneSampleRadius, iSection, 1.0f);
				rScreen.WrapperSlider("Water Skybox One Sample Blend", gWaterSkyboxOneSampleBlend, iSection, 1.0f);

				rScreen.WrapperSeparatorText("Height Darken");
				rScreen.WrapperSlider("Water Height Darken Top", gWaterHeightDarkenTop, iSection, 1.0f);
				rScreen.WrapperSlider("Water Height Darken Bottom", gWaterHeightDarkenBottom, iSection, 1.0f);
				rScreen.WrapperSlider("Water Height Darken Target", gWaterHeightDarkenTarget, iSection, 1.0f);
				rScreen.WrapperSlider("Water Height Darken Lighting", gWaterHeightDarkenLighting, iSection, 1.0f);

				ImGui::EndTable();
			}
			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Low", iSection, 1))
		{
			rScreen.WrapperSlider("Water Low Count", gWaterLowCount, iSection);

			rScreen.WrapperSeparatorText("Wave");
			rScreen.WrapperSlider("Water Low Direction Degrees", gWaterLowDirectionDegrees, iSection);
			rScreen.WrapperSlider("Water Low Spread Degrees", gWaterLowSpreadDegrees, iSection);
			rScreen.WrapperSlider("Water Low Wavelength Shortest", gWaterLowWavelengthShortest, iSection);
			rScreen.WrapperSlider("Water Low Wavelength Longest", gWaterLowWavelengthLongest, iSection);
			rScreen.WrapperSlider("Water Low Slope", gWaterLowSlope, iSection);
			rScreen.WrapperSlider("Water Low Choppiness", gWaterLowChoppiness, iSection);
			rScreen.WrapperSlider("Water Low Time Scale", gWaterLowTimeScale, iSection);

			rScreen.WrapperSeparatorText("Camera Fade");
			rScreen.WrapperSlider("Water Low Amplitude Fade Start", gWaterLowAmplitudeFadeStart, iSection);
			rScreen.WrapperSlider("Water Low Amplitude Fade End", gWaterLowAmplitudeFadeEnd, iSection);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Medium", iSection, 2))
		{
			rScreen.WrapperSeparatorText("Spectrum");
			rScreen.WrapperSlider("Water Medium Wind Speed", gWaterMediumWindSpeed, iSection);
			rScreen.WrapperSlider("Water Medium Wind Direction Degrees", gWaterMediumWindDirectionDegrees, iSection);
			rScreen.WrapperSlider("Water Medium Fetch", gWaterMediumFetch, iSection);
			rScreen.WrapperSlider("Water Medium Water Depth", gWaterMediumWaterDepth, iSection);
			rScreen.WrapperSlider("Water Medium Swell", gWaterMediumSwell, iSection);
			rScreen.WrapperSlider("Water Medium Directional Spread", gWaterMediumDirectionalSpread, iSection);
			rScreen.WrapperSlider("Water Medium Short Wave Damping", gWaterMediumShortWaveDamping, iSection);

			rScreen.WrapperSeparatorText("Wave");
			rScreen.WrapperSlider("Water Medium Time Scale", gWaterMediumTimeScale, iSection);
			rScreen.WrapperSlider("Water Medium Choppiness", gWaterMediumChoppiness, iSection);
			rScreen.WrapperSlider("Water Medium Asymmetry Skew", gWaterMediumAsymmetrySkew, iSection);
			rScreen.WrapperSlider("Water Medium Amplitude Scale", gWaterMediumAmplitudeScale, iSection);

			rScreen.WrapperSeparatorText("Cascades");
			WrapperToggle("Water Medium Cascade Two Enabled", &gWaterMediumCascadeTwoEnabled);
			rScreen.WrapperSlider("Water Medium Cascade Zero Resolution", gWaterMediumCascadeZeroResolution, iSection);
			rScreen.WrapperSlider("Water Medium Cascade One Resolution", gWaterMediumCascadeOneResolution, iSection);
			rScreen.WrapperSlider("Water Medium Cascade Two Resolution", gWaterMediumCascadeTwoResolution, iSection);
			rScreen.WrapperSlider("Water Medium Cascade Zero Size", gWaterMediumCascadeZeroSize, iSection);
			rScreen.WrapperSlider("Water Medium Cascade One Size", gWaterMediumCascadeOneSize, iSection);
			rScreen.WrapperSlider("Water Medium Cascade Two Size", gWaterMediumCascadeTwoSize, iSection);
			rScreen.WrapperSlider("Water Medium Cascade Zero Weight", gWaterMediumCascadeZeroWeight, iSection);
			rScreen.WrapperSlider("Water Medium Cascade One Weight", gWaterMediumCascadeOneWeight, iSection);
			rScreen.WrapperSlider("Water Medium Cascade Two Weight", gWaterMediumCascadeTwoWeight, iSection);

			rScreen.WrapperSeparatorText("Camera Fade");
			rScreen.WrapperSlider("Water Medium Amplitude Fade Start", gWaterMediumAmplitudeFadeStart, iSection);
			rScreen.WrapperSlider("Water Medium Amplitude Fade End", gWaterMediumAmplitudeFadeEnd, iSection);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Depth", iSection, 3))
		{
			rScreen.WrapperSeparatorText("Terrain Fade");
			rScreen.WrapperSlider("Water Terrain Height", gWaterTerrainHeight, iSection);
			rScreen.WrapperSlider("Water Terrain Fade", gWaterTerrainFade, iSection);

			rScreen.WrapperSeparatorText("Depth Color");
			rScreen.ChevronIndexSelector("Water Depth Lookup Table Texture", gWaterDepthLookupTableTexture, TextureManager::kpWaterDepthLutNames);
			rScreen.WrapperSlider("Water Depth Lookup Table Feather", gWaterDepthLookupTableFeather, iSection);
			rScreen.WrapperSlider("Water Depth Lookup Table Sunset Fade Power", gWaterDepthLookupTableSunsetFadePower, iSection);
			rScreen.WrapperSlider("Water Depth Lookup Table Sunset Fade Intensity", gWaterDepthLookupTableSunsetFadeIntensity, iSection);
			rScreen.WrapperSlider("Water Depth Color Feather", gWaterDepthColorFeather, iSection);
			rScreen.WrapperSlider("Water Depth Color Floor", gWaterDepthColorFloor, iSection);
			rScreen.WrapperSlider("Water Undersea Compression", gWaterUnderseaCompression, iSection);
			rScreen.WrapperSlider("Water Color Bottom", gWaterColorBottom, iSection);
			rScreen.WrapperSlider("Water Color Height", gWaterColorHeight, iSection);

			rScreen.WrapperSeparatorText("Fresnel");
			rScreen.WrapperSlider("Water Fresnel", gWaterFresnel, iSection);

			rScreen.WrapperSeparatorText("Color Noise");
			rScreen.ChevronIndexSelector("Water Color Noise Texture", gWaterColorNoiseTexture, TextureManager::kpNoiseTextureNames);
			rScreen.WrapperSlider("Water Color Noise Frequency", gWaterColorNoiseFrequency, iSection);
			rScreen.WrapperSlider("Water Color Noise Amount", gWaterColorNoiseAmount, iSection);
			rScreen.WrapperSlider("Water Color Noise Weight One", gWaterColorNoiseWeightOne, iSection);
			rScreen.WrapperSlider("Water Color Noise Multiplier One", gWaterColorNoiseMultiplierOne, iSection);
			rScreen.WrapperSlider("Water Color Noise Weight Two", gWaterColorNoiseWeightTwo, iSection);
			rScreen.WrapperSlider("Water Color Noise Multiplier Two", gWaterColorNoiseMultiplierTwo, iSection);
			rScreen.WrapperSlider("Water Color Noise Patch Blend", gWaterColorNoisePatchBlend, iSection);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Beach", iSection, 4))
		{
			rScreen.WrapperSeparatorText("Breaking");
			rScreen.WrapperSlider("Water Break Start Depth", gWaterBreakStartDepth, iSection);
			rScreen.WrapperSlider("Water Break End Depth", gWaterBreakEndDepth, iSection);
			rScreen.WrapperSlider("Water Break Blend Curve", gWaterBreakBlendCurve, iSection);
			rScreen.WrapperSlider("Water Medium Shore Softness", gWaterMediumShoreSoftness, iSection);

			rScreen.WrapperSeparatorText("Skybox Lobe Reduction");
			rScreen.WrapperSlider("Lighting Water Skybox One Beach Reduction", gLightingWaterSkyboxOneBeachReduction, iSection);
			rScreen.WrapperSlider("Lighting Water Skybox Two Beach Reduction", gLightingWaterSkyboxTwoBeachReduction, iSection);
			rScreen.WrapperSlider("Lighting Water Skybox Three Beach Reduction", gLightingWaterSkyboxThreeBeachReduction, iSection);

			rScreen.WrapperSeparatorText("Shore Waves");
			rScreen.WrapperSlider("Water Beach Wave Amplitude", gWaterBeachWaveAmplitude, iSection);
			rScreen.WrapperSlider("Water Beach Wavelength Offshore", gWaterBeachWavelengthOffshore, iSection);
			rScreen.WrapperSlider("Water Beach Wavelength Nearshore", gWaterBeachWavelengthNearshore, iSection);
			rScreen.WrapperSlider("Water Beach Shoal Decay", gWaterBeachShoalDecay, iSection);
			rScreen.WrapperSlider("Water Beach Offshore Fade Start", gWaterBeachOffshoreFadeStart, iSection);
			rScreen.WrapperSlider("Water Beach Offshore Fade End", gWaterBeachOffshoreFadeEnd, iSection);
			rScreen.WrapperSlider("Water Beach Steepness", gWaterBeachSteepness, iSection);
			rScreen.WrapperSlider("Water Beach Crest Sharpness", gWaterBeachCrestSharpness, iSection);
			rScreen.WrapperSlider("Water Beach Wave Speed", gWaterBeachWaveSpeed, iSection);
			rScreen.WrapperSlider("Water Beach Set Speed", gWaterBeachSetSpeed, iSection);
			rScreen.WrapperSlider("Water Beach Noise Frequency", gWaterBeachNoiseFrequency, iSection);
			rScreen.WrapperSlider("Water Beach Phase Jitter", gWaterBeachPhaseJitter, iSection);
			rScreen.WrapperSlider("Water Beach Reef Boost", gWaterBeachReefBoost, iSection);
			rScreen.WrapperSlider("Water Beach Amplitude Fade Start", gWaterBeachAmplitudeFadeStart, iSection);
			rScreen.WrapperSlider("Water Beach Amplitude Fade End", gWaterBeachAmplitudeFadeEnd, iSection);

			rScreen.WrapperSeparatorText("Surf Foam");
			rScreen.WrapperSlider("Water Beach Breaker Offshore End", gWaterBeachBreakerOffshoreEnd, iSection);
			rScreen.WrapperSlider("Water Beach Surf Foam Emission", gWaterBeachSurfFoamEmission, iSection);

			rScreen.WrapperSeparatorText("Swash");
			rScreen.WrapperSlider("Water Beach Swash Runup Height", gWaterBeachSwashRunupHeight, iSection);
			rScreen.WrapperSlider("Water Beach Swash Sheet Thickness", gWaterBeachSwashSheetThickness, iSection);
			rScreen.WrapperSlider("Water Beach Swash Max Inland", gWaterBeachSwashMaxInland, iSection);
			rScreen.WrapperSlider("Water Beach Swash Foam Inland Decay Scale", gWaterBeachSwashFoamInlandDecayScale, iSection);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Foam", iSection, 5))
		{
			WrapperToggle("Water Foam Enabled", &gWaterFoamEnabled);
			rScreen.WrapperSlider("Water Foam Texture Size", gWaterFoamTextureSize, iSection);
			rScreen.ChevronIndexSelector("Water Foam Spawn Noise Texture", gWaterFoamSpawnNoiseTexture, TextureManager::kpNoiseTextureNames);
			rScreen.WrapperSlider("Water Foam Altitude Blend Start", gWaterFoamAltitudeBlendStart, iSection);
			rScreen.WrapperSlider("Water Foam Altitude Blend End", gWaterFoamAltitudeBlendEnd, iSection);

			rScreen.WrapperSeparatorText("Camera Fade");
			rScreen.WrapperSlider("Water Foam Generation Fade Start", gWaterFoamGenerationFadeStart, iSection);
			rScreen.WrapperSlider("Water Foam Generation Fade End", gWaterFoamGenerationFadeEnd, iSection);

			if (ImGui::BeginTable("WaterFoamColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Low-Level");
				rScreen.WrapperSlider("Water Foam Low Emission Rate", gWaterFoamLowEmissionRate, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low J Start", gWaterFoamLowJStart, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low J Full", gWaterFoamLowJFull, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Half Life", gWaterFoamLowHalfLife, iSection, 1.0f);
				rScreen.ChevronIndexSelector("Water Foam Low Texture Index", gWaterFoamLowTextureIndex, TextureManager::kpWaterFoamNames);
				rScreen.WrapperSlider("Water Foam Low Texture Tile Size", gWaterFoamLowTextureTileSize, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Texture Strength", gWaterFoamLowTextureStrength, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Texture Patch Blend", gWaterFoamLowTexturePatchBlend, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Edge Softness", gWaterFoamLowEdgeSoftness, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Erosion Curve", gWaterFoamLowErosionCurve, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Distance Soften", gWaterFoamLowDistanceSoften, iSection, 1.0f);
				rScreen.ChevronIndexSelector("Water Foam Low Breakup Texture Index", gWaterFoamLowBreakupTextureIndex, TextureManager::kpWaterFoamBreakupNames);
				rScreen.WrapperSlider("Water Foam Low Breakup Tile Size", gWaterFoamLowBreakupTileSize, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Breakup Amount", gWaterFoamLowBreakupAmount, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Breakup Patch Blend", gWaterFoamLowBreakupPatchBlend, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Spawn Noise Amount", gWaterFoamLowSpawnNoiseAmount, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Spawn Noise Tile Size", gWaterFoamLowSpawnNoiseTileSize, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam Low Spawn Noise Patch Blend", gWaterFoamLowSpawnNoisePatchBlend, iSection, 1.0f);

				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("High-Level");
				rScreen.WrapperSlider("Water Foam High Emission Rate", gWaterFoamHighEmissionRate, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High J Start", gWaterFoamHighJStart, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High J Full", gWaterFoamHighJFull, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Half Life", gWaterFoamHighHalfLife, iSection, 1.0f);
				rScreen.ChevronIndexSelector("Water Foam High Texture Index", gWaterFoamHighTextureIndex, TextureManager::kpWaterFoamNames);
				rScreen.WrapperSlider("Water Foam High Texture Tile Size", gWaterFoamHighTextureTileSize, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Texture Strength", gWaterFoamHighTextureStrength, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Texture Patch Blend", gWaterFoamHighTexturePatchBlend, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Edge Softness", gWaterFoamHighEdgeSoftness, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Erosion Curve", gWaterFoamHighErosionCurve, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Distance Soften", gWaterFoamHighDistanceSoften, iSection, 1.0f);
				rScreen.ChevronIndexSelector("Water Foam High Breakup Texture Index", gWaterFoamHighBreakupTextureIndex, TextureManager::kpWaterFoamBreakupNames);
				rScreen.WrapperSlider("Water Foam High Breakup Tile Size", gWaterFoamHighBreakupTileSize, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Breakup Amount", gWaterFoamHighBreakupAmount, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Breakup Patch Blend", gWaterFoamHighBreakupPatchBlend, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Spawn Noise Amount", gWaterFoamHighSpawnNoiseAmount, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Spawn Noise Tile Size", gWaterFoamHighSpawnNoiseTileSize, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Spawn Noise Patch Blend", gWaterFoamHighSpawnNoisePatchBlend, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Streak Strength", gWaterFoamHighStreakStrength, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Streak Stretch", gWaterFoamHighStreakStretch, iSection, 1.0f);
				rScreen.WrapperSlider("Water Foam High Streak Breakup", gWaterFoamHighStreakBreakup, iSection, 1.0f);

				ImGui::EndTable();
			}
			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Break Repetition", iSection, 6))
		{
			rScreen.WrapperSlider("Patch Weight Threshold", gPatchWeightThreshold, iSection);
			WrapperToggle("Water Normal Patch Blend One Enabled", &gWaterNormalPatchBlendOneEnabled);
			WrapperToggle("Water Normal Patch Blend Two Enabled", &gWaterNormalPatchBlendTwoEnabled);
			WrapperToggle("Water Normal Patch Blend Three Enabled", &gWaterNormalPatchBlendThreeEnabled);
			WrapperToggle("Water Color Noise Patch Blend Enabled", &gWaterColorNoisePatchBlendEnabled);
			WrapperToggle("Water Foam Texture Patch Blend Enabled", &gWaterFoamTexturePatchBlendEnabled);
			WrapperToggle("Water Foam Breakup Patch Blend Enabled", &gWaterFoamBreakupPatchBlendEnabled);
			WrapperToggle("Water Foam Spawn Noise Patch Blend Enabled", &gWaterFoamSpawnNoisePatchBlendEnabled);
			WrapperToggle("Water Normal Extra Sample Patch Blend Enabled", &gWaterNormalExtraSamplePatchBlendEnabled);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace engine

#endif // BT_CLIENT
