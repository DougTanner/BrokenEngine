#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/SmokeWrappersBase.h"

namespace engine
{

void RenderSmokeSection(TweaksScreen& rScreen)
{
	if (ImGui::BeginTabBar("SmokeTabs"))
	{
		if (rScreen.BeginSubtab("Smoke", 0))
		{
			if (ImGui::BeginTable("SmokeColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Decay");
				rScreen.WrapperSlider("Smoke Maximum", gSmokeMaximum, 1.0f);
				rScreen.WrapperSlider("Smoke Power", gSmokePower, 1.0f);
				rScreen.WrapperSlider("Smoke Decay", gSmokeDecay, 1.0f);
				rScreen.WrapperSlider("Smoke Edge Decay Distance", gSmokeEdgeDecayDistance, 1.0f);
				rScreen.WrapperSlider("Smoke Update Cadence", gSmokeUpdateCadence, 1.0f);

				rScreen.WrapperSeparatorText("Color");
				rScreen.WrapperSlider("Smoke Color Minimum", gSmokeColorMinimum, 1.0f);
				rScreen.WrapperSlider("Smoke Color Multiplier", gSmokeColorMultiplier, 1.0f);
				rScreen.WrapperSlider("Smoke Lighting Multiplier", gSmokeLightingMultiplier, 1.0f);

				rScreen.WrapperSeparatorText("Noise");
				rScreen.ChevronIndexSelector("Smoke Spread Noise One Texture", gSmokeSpreadNoiseOneTexture, TextureManager::kpNoiseTextureNames);
				rScreen.ChevronIndexSelector("Smoke Spread Noise Two Texture", gSmokeSpreadNoiseTwoTexture, TextureManager::kpNoiseTextureNames);
				rScreen.WrapperSlider("Smoke Noise Scale One", gSmokeNoiseScaleOne, 1.0f);
				rScreen.WrapperSlider("Smoke Noise Scale Two", gSmokeNoiseScaleTwo, 1.0f);
				rScreen.WrapperSlider("Smoke Wind Noise Scale", gSmokeWindNoiseScale, 1.0f);
				rScreen.WrapperSlider("Smoke Noise Quantity", gSmokeNoiseQuantity, 1.0f);
				rScreen.WrapperSlider("Smoke Wind Noise Quantity", gSmokeWindNoiseQuantity, 1.0f);
				rScreen.WrapperSlider("Smoke Curl Strength Low", gSmokeCurlStrengthLow, 1.0f);
				rScreen.WrapperSlider("Smoke Curl Strength High", gSmokeCurlStrengthHigh, 1.0f);
				rScreen.WrapperSlider("Smoke Curl Scale", gSmokeCurlScale, 1.0f);
				rScreen.WrapperSlider("Smoke Curl Speed", gSmokeCurlSpeed, 1.0f);

				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Wind Displacement");
				rScreen.WrapperSlider("Wind To Smoke Strength", gWindToSmokeStrength, 1.0f);
				rScreen.WrapperSlider("Wind To Smoke Power", gWindToSmokePower, 1.0f);
				rScreen.WrapperSlider("Wind Displacement Noise Scale", gWindDisplacementNoiseScale, 1.0f);
				rScreen.WrapperSlider("Wind Smoke Retention", gWindSmokeRetention, 1.0f);
				rScreen.WrapperSlider("Wind Smoke Advection", gWindSmokeAdvection, 1.0f);

				rScreen.WrapperSeparatorText("Object");
				rScreen.WrapperSlider("Smoke Object Height", gSmokeObjectHeight, 1.0f);
				rScreen.WrapperSlider("Smoke Object Height Power", gSmokeObjectHeightPower, 1.0f);

				rScreen.WrapperSeparatorText("Puff");
				rScreen.ChevronIndexSelector("Smoke Puff Texture", gSmokePuffTexture, TextureManager::kpSmokePuffNames);

				ImGui::EndTable();
			}

			ImGui::EndTabItem();
		}
		game::RenderSmokeTweakExtensions(rScreen, 1);
		ImGui::EndTabBar();
	}
}

} // namespace engine

#endif // BT_CLIENT
