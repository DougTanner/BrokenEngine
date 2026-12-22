#pragma once

#if defined(BT_CLIENT)

#include "Ui/Screens/TweaksScreen/TweaksScreen.h"

namespace game
{

void RenderParticlesSection(engine::TweaksScreen& rScreen);
void RenderMapSection(engine::TweaksScreen& rScreen);
void RenderSmokeDepositsTab(engine::TweaksScreen& rScreen);
void RenderWindDepositsTab(engine::TweaksScreen& rScreen);
void RenderLightingEffectsTab(engine::TweaksScreen& rScreen);
void RenderSoundEffects(engine::TweaksScreen& rScreen);

// Registers the game's tweaks sections. Called from Main.cpp immediately after engine::RegisterEngineTweakSections(),
// before the Graphics ctor builds ImGuiManager -> TweaksScreen.
void RegisterGameTweakSections();

} // namespace game

#endif // BT_CLIENT
