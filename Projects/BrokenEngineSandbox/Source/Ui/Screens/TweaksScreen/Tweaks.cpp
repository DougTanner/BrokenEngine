#include "Tweaks.h"

#if defined(BT_CLIENT)

namespace game
{

void RegisterGameTweakSections()
{
	engine::TweaksScreen::RegisterSection(
	{
		.displayName = "Particles", .stableKey = "Particles",
		.pRender = RenderParticlesSection,
	});
	engine::TweaksScreen::RegisterSection(
	{
		.displayName = "Map", .stableKey = "Map",
		.pRender = RenderMapSection,
	});
}

void RenderLightingTweakExtensions(engine::TweaksScreen& rScreen, int64_t iFirstSubtab)
{
	if (rScreen.BeginSubtab("Effects", iFirstSubtab))
	{
		RenderLightingEffectsTab(rScreen);
		ImGui::EndTabItem();
	}
}

void RenderSmokeTweakExtensions(engine::TweaksScreen& rScreen, int64_t iFirstSubtab)
{
	if (rScreen.BeginSubtab("Deposits", iFirstSubtab))
	{
		RenderSmokeDepositsTab(rScreen);
		ImGui::EndTabItem();
	}
}

void RenderWindTweakExtensions(engine::TweaksScreen& rScreen, int64_t iFirstSubtab)
{
	if (rScreen.BeginSubtab("Deposits", iFirstSubtab))
	{
		RenderWindDepositsTab(rScreen);
		ImGui::EndTabItem();
	}
}

void RenderSoundTweakExtensions(engine::TweaksScreen& rScreen)
{
	RenderSoundEffects(rScreen);
}

} // namespace game

#endif // BT_CLIENT
