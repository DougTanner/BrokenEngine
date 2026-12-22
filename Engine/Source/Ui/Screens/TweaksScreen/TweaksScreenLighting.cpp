#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/CurveWidget.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/MenuUtils.h"

namespace engine
{

void RenderLightingSection(TweaksScreen& rScreen)
{
	if (ImGui::BeginTabBar("LightingTabs"))
	{
		if (rScreen.BeginSubtab("Write", 0))
		{
			if (ImGui::BeginTable("LightingWriteColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("1. Pre-Blur");
				rScreen.WrapperSlider("Lighting Blur Sigma", gLightingBlurSigma, 1.0f);
				rScreen.WrapperSlider("Lighting Blur Sample Count", gLightingBlurSampleCount, 1.0f);
				rScreen.WrapperSlider("Lighting Blur Edge Falloff", gLightingBlurEdgeFalloff, 1.0f);

				rScreen.WrapperSeparatorText("2. Deposit");
				rScreen.WrapperSlider("Lighting Deposit Texture Multiplier", gLightingDepositTextureMultiplier, 1.0f);
				rScreen.WrapperSlider("Lighting Deposit Compress", gLightingDepositCompress, 1.0f);
				rScreen.WrapperSlider("Area Light Area Multiplier", gAreaLightAreaMultiplier, 1.0f);
				rScreen.WrapperSlider("Area Light Forced Square", gAreaLightForcedSquare, 1.0f);
				rScreen.ChevronIndexSelector("Explosion Light Texture", gExplosionLightTexture, TextureManager::kpExplosionLightNames);

				rScreen.WrapperSeparatorText("3a. Spread");
				rScreen.WrapperSlider("Spread Pass Count", gSpreadPassCount, 1.0f);
				rScreen.WrapperSlider("Spread Decay", gSpreadDecay, 1.0f);
				rScreen.WrapperSlider("Spread Decay End", gSpreadDecayEnd, 1.0f);
				rScreen.WrapperSlider("Spread Accumulation Decay", gSpreadAccumulationDecay, 1.0f);
				rScreen.WrapperSlider("Spread Accumulation Decay End", gSpreadAccumulationDecayEnd, 1.0f);
				rScreen.WrapperSlider("Spread Texture Multiplier Start", gSpreadTextureMultiplierStart, 1.0f);
				rScreen.WrapperSlider("Spread Texture Multiplier End", gSpreadTextureMultiplierEnd, 1.0f);

				rScreen.WrapperSeparatorText("4. Temporal");
				rScreen.WrapperSlider("Lighting Texel Ramp Meters Per Second", gLightingTexelRampMetersPerSecond, 1.0f);
				rScreen.WrapperSlider("Lighting Temporal Blend", gLightingTemporalBlend, 1.0f);
				rScreen.WrapperSlider("Lighting Update Cadence", gLightingUpdateCadence, 1.0f);

				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("3b. Spread Sampling");
				rScreen.WrapperSlider("Spread Directionality", gSpreadDirectionality, 1.0f);
				rScreen.WrapperSlider("Spread Directionality End", gSpreadDirectionalityEnd, 1.0f);
				rScreen.WrapperSlider("Spread Direction Count", gSpreadDirectionCount, 1.0f);
				rScreen.WrapperSlider("Spread Direction Count End", gSpreadDirectionCountEnd, 1.0f);
				rScreen.WrapperSlider("Spread Distance", gSpreadDistance, 1.0f);
				rScreen.WrapperSlider("Spread Distance End", gSpreadDistanceEnd, 1.0f);
				rScreen.WrapperSlider("Spread Ring Count", gSpreadRingCount, 1.0f);
				rScreen.WrapperSlider("Spread Ring Count End", gSpreadRingCountEnd, 1.0f);
				rScreen.WrapperSlider("Spread Distance Falloff", gSpreadDistanceFalloff, 1.0f);
				rScreen.WrapperSlider("Spread Distance Falloff End", gSpreadDistanceFalloffEnd, 1.0f);

				rScreen.WrapperSeparatorText("3c. Spread Height");
				rScreen.WrapperSlider("Spread Height Multiplier", gSpreadHeightMultiplier, 1.0f);
				rScreen.WrapperSlider("Spread Height End Height", gSpreadHeightEndHeight, 1.0f);
				rScreen.WrapperSlider("Spread Height Power", gSpreadHeightPower, 1.0f);

				rScreen.WrapperSeparatorText("3d. Spread Output");
				rScreen.WrapperSlider("Spread Output Compress", gSpreadOutputCompress, 1.0f);
				rScreen.WrapperSlider("Spread Output Compress End", gSpreadOutputCompressEnd, 1.0f);

				ImGui::EndTable();
			}
			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Combine", 1))
		{
			if (ImGui::BeginTable("LightingCombineColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Tone Curve");
				rScreen.WrapperSlider("Combine Max Brightness", gCombineMaxBrightness, 1.0f);
				rScreen.WrapperSlider("Combine Contrast", gCombineContrast, 1.0f);
				rScreen.WrapperSlider("Combine Linear Start", gCombineLinearStart, 1.0f);
				rScreen.WrapperSlider("Combine Linear Length", gCombineLinearLength, 1.0f);
				rScreen.WrapperSlider("Combine Toe", gCombineToe, 1.0f);
				rScreen.WrapperSlider("Combine Black Tightness", gCombineBlackTightness, 1.0f);
				rScreen.WrapperSlider("Combine Pass Normalize", gCombinePassNormalize, 1.0f);
				rScreen.WrapperSlider("Combine Exposure Pass Scale", gCombineExposurePassScale, 1.0f);
				rScreen.WrapperSlider("Combine Hue Preserve", gCombineHuePreserve, 1.0f);
				WrapperToggle("Combine Directional Enabled", &gCombineDirectionalEnabled);
				WrapperToggle("Combine Ambient Enabled", &gCombineAmbientEnabled);

				ImGui::TableNextColumn();

				if (ImGui::Button(gbUseCombineCurveNew ? "Using: New Curve" : "Using: Old Curve"))
				{
					gbUseCombineCurveNew = !gbUseCombineCurveNew;
				}

				CurveData& rActiveCurve = gbUseCombineCurveNew ? gCombineCurveNew : gCombineCurveOld;
				if (CurveWidget("Pass Contribution Curve", rActiveCurve) && ImGui::GetIO().MouseDown[0])
				{
					rScreen.mActiveSlider = "Combine Curve";
				}

				if (ImGui::Button("Copy Curve To Clipboard"))
				{
					// Heap: the clipboard text is a std::string built on one button click.
					ScopedSuppressAllocationTracking suppress;
					const char* pcName = gbUseCombineCurveNew ? "gCombineCurveNew" : "gCombineCurveOld";
					std::string curveText = std::format("CurveData {}({{", pcName);
					for (int64_t i = 0; i < std::ssize(rActiveCurve.mPoints); ++i)
					{
						const ImVec2& rPoint = rActiveCurve.mPoints.at(i);
						curveText += std::format("{}ImVec2({:#}f, {:#}f)", i == 0 ? "" : ", ", rPoint.x, rPoint.y);
					}
					curveText += std::format("}}, {:.4f}f, {:.4f}f);", rActiveCurve.mfYMinimum, rActiveCurve.mfYMaximum);
					ImGui::SetClipboardText(curveText.c_str());
					LOG(kGraphics, kInfo, "{}", curveText.c_str());
				}

				ImGui::EndTable();
			}

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Read", 2))
		{
			if (ImGui::BeginTable("LightingReadColumns", 2))
			{
				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Terrain Lighting");
				rScreen.WrapperSlider("Lighting Directional Intensity", gLightingDirectionalIntensity, 1.0f);
				rScreen.WrapperSlider("Lighting Directional Power", gLightingDirectionalPower, 1.0f);
				rScreen.WrapperSlider("Lighting Directional Power Mode", gLightingDirectionalPowerMode, 1.0f);
				rScreen.WrapperSlider("Lighting Ambient Intensity", gLightingAmbientIntensity, 1.0f);
				rScreen.WrapperSlider("Lighting Ambient Power", gLightingAmbientPower, 1.0f);
				rScreen.WrapperSlider("Lighting Ambient Power Mode", gLightingAmbientPowerMode, 1.0f);
				rScreen.WrapperSlider("Lighting Terrain", gLightingTerrain, 1.0f);
				rScreen.WrapperSlider("Lighting Add Terrain", gLightingAddTerrain, 1.0f);
				rScreen.WrapperSlider("Lighting Terrain Below Base Multiplier", gLightingTerrainBelowBaseMultiplier, 1.0f);
				rScreen.WrapperSlider("Lighting Terrain Below Base Power", gLightingTerrainBelowBasePower, 1.0f);
				rScreen.WrapperSlider("Lighting Objects", gLightingObjects, 1.0f);
				rScreen.WrapperSlider("Lighting Objects Add", gLightingObjectsAdd, 1.0f);
				rScreen.WrapperSlider("Lighting Day Final Multiplier", gLightingDayFinalMultiplier, 1.0f);
				rScreen.WrapperSlider("Lighting Night Final Multiplier", gLightingNightFinalMultiplier, 1.0f);

				ImGui::TableNextColumn();

				rScreen.WrapperSeparatorText("Water Lighting");
				rScreen.WrapperSlider("Lighting Water East West North South Power", gLightingWaterEastWestNorthSouthPower, 1.0f);
				rScreen.WrapperSlider("Lighting Water East West North South Power Mode", gLightingWaterEastWestNorthSouthPowerMode, 1.0f);
				rScreen.WrapperSlider("Lighting Water Ambient Intensity", gLightingWaterAmbientIntensity, 1.0f);
				rScreen.WrapperSlider("Lighting Water Ambient Power", gLightingWaterAmbientPower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Ambient Power Mode", gLightingWaterAmbientPowerMode, 1.0f);
				rScreen.WrapperSlider("Lighting Water Normal Soften", gLightingWaterNormalSoften, 1.0f);
				rScreen.WrapperSlider("Lighting Water Normal Blend Wave", gLightingWaterNormalBlendWave, 1.0f);
				rScreen.WrapperSlider("Lighting Water Intensity", gLightingWaterIntensity, 1.0f);
				rScreen.WrapperSlider("Lighting Water Add", gLightingWaterAdd, 1.0f);
				rScreen.WrapperSlider("Lighting Water One", gLightingWaterOne, 1.0f);
				rScreen.WrapperSlider("Lighting Water One Power", gLightingWaterOnePower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Two", gLightingWaterTwo, 1.0f);
				rScreen.WrapperSlider("Lighting Water Two Power", gLightingWaterTwoPower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Three", gLightingWaterThree, 1.0f);
				rScreen.WrapperSlider("Lighting Water Three Power", gLightingWaterThreePower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Power Mode", gLightingWaterPowerMode, 1.0f);

				rScreen.WrapperSeparatorText("Water Reflected");
				rScreen.WrapperSlider("Lighting Water Reflected Amount", gLightingWaterReflectedAmount, 1.0f);
				rScreen.WrapperSlider("Lighting Water Reflected Distortion", gLightingWaterReflectedDistortion, 1.0f);
				rScreen.WrapperSlider("Lighting Water Reflected Falloff Start", gLightingWaterReflectedFalloffStart, 1.0f);
				rScreen.WrapperSlider("Lighting Water Reflected Falloff Power", gLightingWaterReflectedFalloffPower, 1.0f);
				rScreen.WrapperSlider("Lighting Water Reflected Fresnel", gLightingWaterReflectedFresnel, 1.0f);

				ImGui::EndTable();
			}

			ImGui::EndTabItem();
		}
		game::RenderLightingTweakExtensions(rScreen, 3);
		ImGui::EndTabBar();
	}
}

} // namespace engine

#endif // defined(BT_CLIENT)
