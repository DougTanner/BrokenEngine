#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Ui/SoundSettingsWrappersBase.h"

namespace engine
{

void RenderSoundSection(TweaksScreen& rScreen)
{
	if (ImGui::BeginTabBar("SoundTabs"))
	{
		if (rScreen.BeginSubtab("Volumes", 0))
		{
			// Engine settings rendered inline (no outer table) so the game's RenderSoundTweakExtensions, called by name below, can own its own 2-column table at full sub-tab width.
			rScreen.WrapperSeparatorText("Settings");
			rScreen.WrapperSlider("Master Volume", gMasterVolume, 1.0f);
			rScreen.WrapperSlider("Music Volume", gMusicVolume, 1.0f);
			rScreen.WrapperSlider("Sound Volume", gSoundVolume, 1.0f);

			game::RenderSoundTweakExtensions(rScreen);

			ImGui::EndTabItem();
		}
		if (rScreen.BeginSubtab("Tweaks", 1))
		{
			rScreen.WrapperSeparatorText("Listener Distance Start");
			rScreen.WrapperSlider("Listener Distance Start Start Height", gListenerDistanceStart.startHeight);
			rScreen.WrapperSlider("Listener Distance Start End Height", gListenerDistanceStart.endHeight);
			rScreen.WrapperSlider("Listener Distance Start Low", gListenerDistanceStart.low);
			rScreen.WrapperSlider("Listener Distance Start High", gListenerDistanceStart.high);

			rScreen.WrapperSeparatorText("Listener Distance End");
			rScreen.WrapperSlider("Listener Distance End Start Height", gListenerDistanceEnd.startHeight);
			rScreen.WrapperSlider("Listener Distance End End Height", gListenerDistanceEnd.endHeight);
			rScreen.WrapperSlider("Listener Distance End Low", gListenerDistanceEnd.low);
			rScreen.WrapperSlider("Listener Distance End High", gListenerDistanceEnd.high);

			rScreen.WrapperSeparatorText("Listener Curve");
			rScreen.WrapperSlider("Listener Curve Start Height", gListenerCurve.startHeight);
			rScreen.WrapperSlider("Listener Curve End Height", gListenerCurve.endHeight);
			rScreen.WrapperSlider("Listener Curve Low", gListenerCurve.low);
			rScreen.WrapperSlider("Listener Curve High", gListenerCurve.high);

			rScreen.WrapperSeparatorText("Listener Audible Floor");
			rScreen.WrapperSlider("Listener Audible Floor Start Height", gListenerAudibleFloor.startHeight);
			rScreen.WrapperSlider("Listener Audible Floor End Height", gListenerAudibleFloor.endHeight);
			rScreen.WrapperSlider("Listener Audible Floor Low", gListenerAudibleFloor.low);
			rScreen.WrapperSlider("Listener Audible Floor High", gListenerAudibleFloor.high);

			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace engine

#endif // BT_CLIENT
