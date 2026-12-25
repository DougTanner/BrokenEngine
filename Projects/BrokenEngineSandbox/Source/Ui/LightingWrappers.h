#pragma once

#if defined(BT_CLIENT)

#include "Ui/WrapperBase.h"

namespace game
{

// Lighting wrappers control scene-light contributions; Visible wrappers control visual area and intensity.

// Blasters - Terrain crater
inline engine::Wrapper gCraterVisibleAreaOne(0.35f, 0.0f, 2.0f);
inline engine::Wrapper gCraterVisibleAreaTwo(0.35f, 0.0f, 2.0f);
inline engine::Wrapper gCraterVisibleAreaThree(0.25f, 0.0f, 1.5f);
inline engine::Wrapper gCraterVisibleAreaFour(0.0f, 0.0f, 1.5f);
inline engine::Wrapper gCraterVisibleIntensityOne(2.0f, 0.0f, 10.0f);
inline engine::Wrapper gCraterVisibleIntensityTwo(2.0f, 0.0f, 10.0f);
inline engine::Wrapper gCraterVisibleIntensityThree(1.0f, 0.0f, 5.0f);
inline engine::Wrapper gCraterVisibleIntensityFour(0.0f, 0.0f, 5.0f);
inline engine::Wrapper gCraterLightingAreaOne(8.0f, 0.0f, 16.0f);
inline engine::Wrapper gCraterLightingAreaTwo(2.0f, 0.0f, 4.0f);
inline engine::Wrapper gCraterLightingAreaThree(1.0f, 0.0f, 4.0f);
inline engine::Wrapper gCraterLightingAreaFour(0.0f, 0.0f, 4.0f);
inline engine::Wrapper gCraterLightingIntensityOne(1.62f, 0.0f, 8.0f);
inline engine::Wrapper gCraterLightingIntensityTwo(0.54f, 0.0f, 2.0f);
inline engine::Wrapper gCraterLightingIntensityThree(0.27f, 0.0f, 1.0f);
inline engine::Wrapper gCraterLightingIntensityFour(0.0f, 0.0f, 2.0f);

// Omnis - Area light
inline engine::Wrapper gOmniAreaLightVisibleIntensity(1.0f, 0.0f, 1.0f);
inline engine::Wrapper gOmniBlasterLightingArea(3.0f, 0.0f, 8.0f);
inline engine::Wrapper gOmniBlasterLightingIntensity(10.79f, 0.0f, 64.0f);

// Omnis - Impact point light
inline engine::Wrapper gOmniImpactVisibleAreaOne(0.675f, 0.0f, 3.5f);
inline engine::Wrapper gOmniImpactVisibleAreaTwo(0.0f, 0.0f, 3.5f);
inline engine::Wrapper gOmniImpactVisibleIntensityOne(1.0f, 0.0f, 5.0f);
inline engine::Wrapper gOmniImpactVisibleIntensityTwo(0.5f, 0.0f, 2.5f);
inline engine::Wrapper gOmniImpactLightingAreaOne(2.0f, 0.0f, 4.0f);
inline engine::Wrapper gOmniImpactLightingAreaTwo(0.0f, 0.0f, 4.0f);
inline engine::Wrapper gOmniImpactLightingIntensityOne(0.0f, 0.0f, 2.0f);
inline engine::Wrapper gOmniImpactLightingIntensityTwo(0.0f, 0.0f, 2.0f);

// Omnis - Hex shield
inline engine::Wrapper gHexShieldIntensityDecay(1.25f, 0.0f, 6.0f);
inline engine::Wrapper gHexShieldLightingArea(1.0f, 0.0f, 4.0f);
inline engine::Wrapper gHexShieldLightingIntensity(0.46f, 0.0f, 2.0f);

// Omnis - Heal beam
inline engine::Wrapper gOmniHealBeamWidth(0.3f, 0.0f, 3.0f);
inline engine::Wrapper gOmniHealBeamVisibleIntensity(1.0f, 0.0f, 5.0f);
inline engine::Wrapper gOmniHealBeamLightingArea(1.0f, 0.0f, 8.0f);
inline engine::Wrapper gOmniHealBeamLightingIntensity(2.18f, 0.0f, 8.0f);

inline engine::Wrapper gMissileExhaustVisibleIntensity(1.565771f, 0.0f, 5.0f);
inline engine::Wrapper gMissileExhaustLightingArea(5.038585f, 0.0f, 16.0f);
inline engine::Wrapper gMissileExhaustLightingIntensity(5.035913f, 0.0f, 16.0f);

// Fighters - Hit flash
inline engine::Wrapper gHitFlashVisibleAreaOne(0.375f, 0.0f, 1.9f);
inline engine::Wrapper gHitFlashVisibleAreaTwo(0.0f, 0.0f, 1.9f);
inline engine::Wrapper gHitFlashVisibleIntensityOne(1.0f, 0.0f, 5.0f);
inline engine::Wrapper gHitFlashVisibleIntensityTwo(0.0f, 0.0f, 5.0f);
inline engine::Wrapper gHitFlashLightingAreaOne(2.0f, 0.0f, 4.0f);
inline engine::Wrapper gHitFlashLightingAreaTwo(0.0f, 0.0f, 4.0f);
inline engine::Wrapper gHitFlashLightingIntensityOne(0.0f, 0.0f, 2.0f);
inline engine::Wrapper gHitFlashLightingIntensityTwo(0.0f, 0.0f, 2.0f);

// Fighters - Beam impact
inline engine::Wrapper gFighterBeamImpactTexture(0i64, engine::TextureIndices(engine::TextureManager::kiParticleSquareCount));
inline engine::Wrapper gFighterBeamImpactVisibleAreaOne(3.899577f, 0.0f, 19.0f);
inline engine::Wrapper gFighterBeamImpactVisibleAreaTwo(2.008457f, 0.0f, 8.0f);
inline engine::Wrapper gFighterBeamImpactVisibleIntensityOne(0.793869f, 0.0f, 5.0f);
inline engine::Wrapper gFighterBeamImpactVisibleIntensityTwo(0.0f, 0.0f, 5.0f);
inline engine::Wrapper gFighterBeamImpactLightingAreaOne(1.065041f, 0.0f, 4.0f);
inline engine::Wrapper gFighterBeamImpactLightingAreaTwo(0.0f, 0.0f, 4.0f);
inline engine::Wrapper gFighterBeamImpactLightingIntensityOne(2.840971f, 0.0f, 20.0f);
inline engine::Wrapper gFighterBeamImpactLightingIntensityTwo(0.0f, 0.0f, 4.0f);

// Fighters - Beam
inline engine::Wrapper gFighterBeamWidth(0.3f, 0.0f, 3.0f);
inline engine::Wrapper gFighterBeamVisibleIntensity(1.0f, 0.0f, 5.0f);
inline engine::Wrapper gFighterBeamLightingArea(1.458274f, 0.0f, 4.0f);
inline engine::Wrapper gFighterBeamLightingIntensity(6.198793f, 0.0f, 40.0f); // Divided by the beam's length in meters

} // namespace game

#endif // defined(BT_CLIENT)
