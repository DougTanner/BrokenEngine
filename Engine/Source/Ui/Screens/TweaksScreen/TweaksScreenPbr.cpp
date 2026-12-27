#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/PbrWrappersBase.h"

namespace engine
{

void RenderPhysicallyBasedRenderingSection(TweaksScreen& rScreen)
{
	if (ImGui::BeginTabBar("PbrTabs"))
	{
		if (rScreen.BeginSubtab("Model", 0))
		{
			if (ImGui::BeginTable("PbrColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Engine Variables");
				rScreen.WrapperSlider("Pbr Sun", gPbrSun, 1.0f);
				rScreen.WrapperSlider("Pbr Day Brightness", gPbrDayBrightness, 1.0f);

				rScreen.WrapperSeparatorText("BRDF");
				rScreen.WrapperSlider("Pbr Brdf Diffuse", gPbrBrdfDiffuse, 1.0f);
				rScreen.WrapperSlider("Pbr Brdf Diffuse Power", gPbrBrdfDiffusePower, 1.0f);
				rScreen.WrapperSlider("Pbr Brdf Specular", gPbrBrdfSpecular, 1.0f);
				rScreen.WrapperSlider("Pbr Brdf Specular Power", gPbrBrdfSpecularPower, 1.0f);

				rScreen.WrapperSeparatorText("Post Lighting");
				rScreen.WrapperSlider("Pbr Lighting Specular", gPbrLightingSpecular, 1.0f);
				rScreen.WrapperSlider("Pbr Lighting Specular Power", gPbrLightingSpecularPower, 1.0f);
				rScreen.WrapperSlider("Pbr Lighting", gPbrLighting, 1.0f);
				rScreen.WrapperSlider("Pbr Lighting Power", gPbrLightingPower, 1.0f);

				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("IBL");
				rScreen.ChevronIndexSelector("Pbr Ibl Prefiltered Texture", gPbrIblPrefilteredTexture, TextureManager::kCubemapEnvironmentNames);
				rScreen.ChevronIndexSelector("Pbr Ibl Irradiance Texture", gPbrIblIrradianceTexture, TextureManager::kCubemapEnvironmentNames);
				rScreen.WrapperSlider("Pbr Ibl Ambient", gPbrIblAmbient, 1.0f);
				rScreen.WrapperSlider("Pbr Ibl Diffuse", gPbrIblDiffuse, 1.0f);
				rScreen.WrapperSlider("Pbr Ibl Diffuse Power", gPbrIblDiffusePower, 1.0f);
				rScreen.WrapperSlider("Pbr Ibl Specular", gPbrIblSpecular, 1.0f);
				rScreen.WrapperSlider("Pbr Ibl Specular Power", gPbrIblSpecularPower, 1.0f);
				rScreen.WrapperSlider("Pbr Ibl Shadow Blend", gPbrIblShadowBlend, 1.0f);
				rScreen.WrapperSlider("Pbr Cubemap Lod Power", gPbrCubemapLodPower, 1.0f);
				rScreen.WrapperSlider("Pbr Cubemap Lod Offset", gPbrCubemapLodOffset, 1.0f);
				rScreen.WrapperSlider("Pbr Shadow Floor", gPbrShadowFloor, 1.0f);

				rScreen.WrapperSeparatorText("Smoke");
				rScreen.WrapperSlider("Pbr Smoke", gPbrSmoke, 1.0f);

				rScreen.WrapperSeparatorText("Emissive");
				rScreen.WrapperSlider("Pbr Emissive", gPbrEmissive, 1.0f);

				ImGui::EndTable();
			}

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Post Processing", 1))
		{
			rScreen.WrapperSeparatorText("Tone Mapping");
			rScreen.WrapperSlider("Pbr Exposure", gPbrExposure);
			rScreen.WrapperSlider("Pbr Gamma", gPbrGamma);

			rScreen.WrapperSeparatorText("Color Grading");
			rScreen.WrapperSlider("Color Grading Saturation", gColorGradingSaturation);
			rScreen.WrapperSlider("Color Grading Contrast", gColorGradingContrast);
			rScreen.WrapperSlider("Color Grading Temperature", gColorGradingTemperature);

			rScreen.WrapperSeparatorText("Bloom");
			rScreen.WrapperSlider("Bloom Strength", gBloomStrength);
			rScreen.WrapperSlider("Bloom Threshold", gBloomThreshold);
			rScreen.WrapperSlider("Bloom Soft Knee", gBloomSoftKnee);
			rScreen.WrapperSlider("Bloom Max Luminance", gBloomMaxLuminance);
			rScreen.WrapperSlider("Bloom Scatter", gBloomScatter);
			rScreen.WrapperSlider("Bloom Filter Radius", gBloomFilterRadius);
			rScreen.WrapperSlider("Visible Light Intensity", gVisibleLightIntensity);

			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace engine

#endif // BT_CLIENT
