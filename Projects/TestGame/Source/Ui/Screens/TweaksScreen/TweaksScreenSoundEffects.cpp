#include "Tweaks.h"

#include "Ui/SoundWrappers.h"

#if defined(BT_CLIENT)

namespace game
{

void RenderSoundEffects(engine::TweaksScreen& rScreen)
{
	if (ImGui::BeginTable("SoundEffectsColumns", 2))
	{
		ImGui::TableNextColumn();

		rScreen.WrapperSeparatorText("Blasters - Omni");
		rScreen.WrapperSlider("Omni Blaster Volume", gOmniBlasterVolume, 1.0f);

		rScreen.WrapperSeparatorText("Blasters - Fighter");
		rScreen.WrapperSlider("Fighter Blaster Volume", gFighterBlasterVolume, 1.0f);

		rScreen.WrapperSeparatorText("Blasters - Terrain Impact");
		rScreen.WrapperSlider("Terrain Impact Volume", gTerrainImpactVolume, 1.0f);

		rScreen.WrapperSeparatorText("Missiles");
		rScreen.WrapperSlider("Missile Launch Volume", gMissileLaunchVolume, 1.0f);
		rScreen.WrapperSlider("Missile Loop Volume", gMissileLoopVolume, 1.0f);

		rScreen.WrapperSeparatorText("Explosions");
		rScreen.WrapperSlider("Explosion Volume", gExplosionVolume, 1.0f);

		rScreen.WrapperSeparatorText("Omnis - Shield");
		rScreen.WrapperSlider("Shield Hit Volume Base", gShieldHitVolumeBase, 1.0f);
		rScreen.WrapperSlider("Shield Hit Volume Scale", gShieldHitVolumeScale, 1.0f);
		rScreen.WrapperSlider("Shield Down Volume", gShieldDownVolume, 1.0f);

		rScreen.WrapperSeparatorText("Omnis - Armor");
		rScreen.WrapperSlider("Armor Hit Volume Base", gArmorHitVolumeBase, 1.0f);
		rScreen.WrapperSlider("Armor Hit Volume Scale", gArmorHitVolumeScale, 1.0f);

		rScreen.WrapperSeparatorText("Fighters");
		rScreen.WrapperSlider("Fighter Death Volume", gFighterDeathVolume, 1.0f);
		rScreen.WrapperSlider("Fighter Hit Volume", gFighterHitVolume, 1.0f);

		ImGui::TableNextColumn();

		rScreen.WrapperSeparatorText("Blasters - Omni");
		rScreen.WrapperSlider("Omni Blaster Pitch Minimum", gOmniBlasterPitchMinimum, 1.0f);
		rScreen.WrapperSlider("Omni Blaster Pitch Random", gOmniBlasterPitchRandom, 1.0f);

		rScreen.WrapperSeparatorText("Blasters - Fighter");
		rScreen.WrapperSlider("Fighter Blaster Pitch Minimum", gFighterBlasterPitchMinimum, 1.0f);
		rScreen.WrapperSlider("Fighter Blaster Pitch Random", gFighterBlasterPitchRandom, 1.0f);

		rScreen.WrapperSeparatorText("Missiles");
		rScreen.WrapperSlider("Missile Pitch Min", gMissilePitchMin, 1.0f);
		rScreen.WrapperSlider("Missile Pitch Random", gMissilePitchRandom, 1.0f);

		rScreen.WrapperSeparatorText("Fighters");
		rScreen.WrapperSlider("Fighter Death Pitch Minimum", gFighterDeathPitchMinimum, 1.0f);
		rScreen.WrapperSlider("Fighter Death Pitch Random", gFighterDeathPitchRandom, 1.0f);

		ImGui::EndTable();
	}
}

} // namespace game

#endif // BT_CLIENT
