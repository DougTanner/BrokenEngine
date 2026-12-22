#include "Tweaks.h"

#include "Ui/SmokeWrappersBase.h"

#include "Ui/SmokeWrappers.h"

#if defined(BT_CLIENT)

namespace game
{

void RenderSmokeDepositsTab(engine::TweaksScreen& rScreen)
{
	if (ImGui::BeginTable("SmokeDepositsColumns", 3))
	{
		ImGui::TableNextColumn();

		rScreen.WrapperSeparatorText("Explosions - Primary Puff");
		rScreen.WrapperSlider("Explosion Primary Puff Area One", gExplosionPrimaryPuffAreaOne, 1.0f);
		rScreen.WrapperSlider("Explosion Primary Puff Area Two", gExplosionPrimaryPuffAreaTwo, 1.0f);
		rScreen.WrapperSlider("Explosion Primary Puff Intensity One", gExplosionPrimaryPuffIntensityOne, 1.0f);
		rScreen.WrapperSlider("Explosion Primary Puff Intensity Two", gExplosionPrimaryPuffIntensityTwo, 1.0f);

		rScreen.WrapperSeparatorText("Explosions - Secondary Puff");
		rScreen.WrapperSlider("Explosion Secondary Puff Area One", gExplosionSecondaryPuffAreaOne, 1.0f);
		rScreen.WrapperSlider("Explosion Secondary Puff Area Two", gExplosionSecondaryPuffAreaTwo, 1.0f);
		rScreen.WrapperSlider("Explosion Secondary Puff Intensity One", gExplosionSecondaryPuffIntensityOne, 1.0f);
		rScreen.WrapperSlider("Explosion Secondary Puff Intensity Two", gExplosionSecondaryPuffIntensityTwo, 1.0f);

		rScreen.WrapperSeparatorText("Explosions - Primary Trail");
		rScreen.WrapperSlider("Explosion Primary Trail Intensity", gExplosionPrimaryTrailIntensity, 1.0f);
		rScreen.WrapperSlider("Explosion Primary Trail Length", gExplosionPrimaryTrailLength, 1.0f);
		rScreen.WrapperSlider("Explosion Primary Trail Duration", gExplosionPrimaryTrailDuration, 1.0f);

		rScreen.WrapperSeparatorText("Explosions - Secondary Trail");
		rScreen.WrapperSlider("Explosion Secondary Trail Intensity", gExplosionSecondaryTrailIntensity, 1.0f);
		rScreen.WrapperSlider("Explosion Secondary Trail Length", gExplosionSecondaryTrailLength, 1.0f);
		rScreen.WrapperSlider("Explosion Secondary Trail Duration", gExplosionSecondaryTrailDuration, 1.0f);

		ImGui::TableNextColumn();

		rScreen.WrapperSeparatorText("Blasters - Terrain Puff");
		rScreen.WrapperSlider("Blaster Puff Area Start", gBlasterPuffAreaStart, 1.0f);
		rScreen.WrapperSlider("Blaster Puff Area End", gBlasterPuffAreaEnd, 1.0f);
		rScreen.WrapperSlider("Blaster Puff Intensity Start", gBlasterPuffIntensityStart, 1.0f);
		rScreen.WrapperSlider("Blaster Puff Intensity End", gBlasterPuffIntensityEnd, 1.0f);

		rScreen.WrapperSeparatorText("Omnis - Impact Puff");
		rScreen.WrapperSlider("Omni Impact Puff Area One", gOmniImpactPuffAreaOne, 1.0f);
		rScreen.WrapperSlider("Omni Impact Puff Area Two", gOmniImpactPuffAreaTwo, 1.0f);
		rScreen.WrapperSlider("Omni Impact Puff Intensity One", gOmniImpactPuffIntensityOne, 1.0f);
		rScreen.WrapperSlider("Omni Impact Puff Intensity Two", gOmniImpactPuffIntensityTwo, 1.0f);

		rScreen.WrapperSeparatorText("Missiles - Trail");
		rScreen.WrapperSlider("Missile Trail Intensity", gMissileTrailIntensity, 1.0f);

		// Column 3: Engine smoke trail rendering params
		ImGui::TableNextColumn();

		rScreen.WrapperSeparatorText("Trails");
		rScreen.WrapperSlider("Smoke Trails Quantity", engine::gSmokeTrailsQuantity, 1.0f);
		rScreen.WrapperSlider("Smoke Trails Width Current", engine::gSmokeTrailsWidthCurrent, 1.0f);
		rScreen.WrapperSlider("Smoke Trails Width Previous", engine::gSmokeTrailsWidthPrevious, 1.0f);
		rScreen.WrapperSlider("Smoke Trails Length", engine::gSmokeTrailsLength, 1.0f);
		rScreen.WrapperSlider("Smoke Trails Length Jitter", engine::gSmokeTrailsLengthJitter, 1.0f);
		rScreen.WrapperSlider("Smoke Trails Side Jitter", engine::gSmokeTrailsSideJitter, 1.0f);
		rScreen.WrapperSlider("Smoke Intensity Falloff", engine::gSmokeIntensityFalloff, 1.0f);

		ImGui::EndTable();
	}
}

} // namespace game

#endif // BT_CLIENT
