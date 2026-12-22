#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/WindWrappersBase.h"

namespace engine
{

void RenderWindSection(TweaksScreen& rScreen)
{
	if (ImGui::BeginTabBar("WindTabs"))
	{
		if (rScreen.BeginSubtab("Wind", 0))
		{
			rScreen.WrapperSeparatorText("Time & Global");
			rScreen.WrapperSlider("Wind Time Scale", gWindTimeScale);
			rScreen.WrapperSlider("Wind Threshold Low", gWindThresholdLow);
			rScreen.WrapperSlider("Wind Threshold High", gWindThresholdHigh);

			rScreen.WrapperSeparatorText("Propagation");
			if (ImGui::BeginTable("WindPropagation", 2))
			{
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Advection Scale Low", gWindAdvectionScaleLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Advection Scale High", gWindAdvectionScaleHigh, 1.0f);

				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Swirl Scale Low", gWindSwirlScaleLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Swirl Scale High", gWindSwirlScaleHigh, 1.0f);

				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Swirl Amount Low", gWindSwirlAmountLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Swirl Amount High", gWindSwirlAmountHigh, 1.0f);

				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Swirl Speed Low", gWindSwirlSpeedLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Swirl Speed High", gWindSwirlSpeedHigh, 1.0f);

				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Vorticity Confinement Low", gWindVorticityConfinementLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Vorticity Confinement High", gWindVorticityConfinementHigh, 1.0f);

				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Decay Low", gWindDecayLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Decay High", gWindDecayHigh, 1.0f);

				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Momentum Low", gWindMomentumLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Momentum High", gWindMomentumHigh, 1.0f);

				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Diffusion Low", gWindDiffusionLow, 1.0f);
				ImGui::TableNextColumn(); rScreen.WrapperSlider("Wind Diffusion High", gWindDiffusionHigh, 1.0f);

				ImGui::EndTable();
			}

			rScreen.WrapperSeparatorText("Textures");
			rScreen.ChevronIndexSelector("Wind Spread Noise Texture", gWindSpreadNoiseTexture, TextureManager::kpNoiseTextureNames);
			rScreen.ChevronIndexSelector("Wind Trail Texture", gWindTrailTexture, TextureManager::kpWindTrailNames);
			rScreen.ChevronIndexSelector("Wind Radial Texture", gWindRadialTexture, TextureManager::kpWindRadialNames);

			ImGui::EndTabItem();
		}
		game::RenderWindTweakExtensions(rScreen, 1);
		ImGui::EndTabBar();
	}
}

} // namespace engine

#endif // BT_CLIENT
