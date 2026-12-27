#include "Tweaks.h"

#include "Ui/ExplosionWrappersBase.h"

#include "Ui/ParticleWrappers.h"

#if defined(BT_CLIENT)

namespace game
{

void RenderParticlesSection(engine::TweaksScreen& rScreen)
{
	if (ImGui::BeginTabBar("ParticlesTabs"))
	{
		if (rScreen.BeginSubtab("Missile", 0))
		{
			rScreen.WrapperSeparatorText("Size");
			rScreen.WrapperSlider("Missile Explosion Particle Width", gMissileExplosionParticleWidth, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Length", gMissileExplosionParticleLength, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Length Spread", gMissileExplosionParticleLengthSpread, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Position Jitter", gMissileExplosionParticlePositionJitter, 1.0f);

			rScreen.WrapperSeparatorText("Speed");
			rScreen.WrapperSlider("Missile Explosion Particle Velocity Base", gMissileExplosionParticleVelocityBase, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Velocity Spread", gMissileExplosionParticleVelocitySpread, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Vertical Velocity Base", gMissileExplosionParticleVerticalVelocityBase, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Vertical Velocity Spread", gMissileExplosionParticleVerticalVelocitySpread, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Velocity Decay", gMissileExplosionParticleVelocityDecay, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Gravity", gMissileExplosionParticleGravity, 1.0f);

			rScreen.WrapperSeparatorText("Visible");
			rScreen.WrapperSlider("Missile Explosion Particle Intensity Spread", gMissileExplosionParticleIntensitySpread, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Intensity Decay", gMissileExplosionParticleIntensityDecay, 1.0f);
			rScreen.WrapperSlider("Missile Explosion Particle Intensity Power", gMissileExplosionParticleIntensityPower, 1.0f);

			ImGui::EndTabItem();
		}

		if (rScreen.BeginSubtab("Omni", 1))
		{
			rScreen.WrapperSeparatorText("Size");
			rScreen.WrapperSlider("Omni Explosion Particle Width", gOmniExplosionParticleWidth, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Length", gOmniExplosionParticleLength, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Length Spread", gOmniExplosionParticleLengthSpread, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Position Jitter", gOmniExplosionParticlePositionJitter, 1.0f);

			rScreen.WrapperSeparatorText("Speed");
			rScreen.WrapperSlider("Omni Explosion Particle Velocity Base", gOmniExplosionParticleVelocityBase, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Velocity Spread", gOmniExplosionParticleVelocitySpread, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Vertical Velocity Base", gOmniExplosionParticleVerticalVelocityBase, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Vertical Velocity Spread", gOmniExplosionParticleVerticalVelocitySpread, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Velocity Decay", gOmniExplosionParticleVelocityDecay, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Gravity", gOmniExplosionParticleGravity, 1.0f);

			rScreen.WrapperSeparatorText("Visible");
			rScreen.WrapperSlider("Omni Explosion Particle Visible Intensity", gOmniExplosionParticleVisibleIntensity, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Intensity Spread", gOmniExplosionParticleIntensitySpread, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Intensity Decay", gOmniExplosionParticleIntensityDecay, 1.0f);
			rScreen.WrapperSlider("Omni Explosion Particle Intensity Power", gOmniExplosionParticleIntensityPower, 1.0f);

			ImGui::EndTabItem();
		}

		if (rScreen.BeginSubtab("Fighter", 2))
		{
			rScreen.WrapperSeparatorText("Size");
			rScreen.WrapperSlider("Fighter Explosion Particle Width", gFighterExplosionParticleWidth, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Length", gFighterExplosionParticleLength, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Length Spread", gFighterExplosionParticleLengthSpread, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Position Jitter", gFighterExplosionParticlePositionJitter, 1.0f);

			rScreen.WrapperSeparatorText("Speed");
			rScreen.WrapperSlider("Fighter Explosion Particle Velocity Base", gFighterExplosionParticleVelocityBase, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Velocity Spread", gFighterExplosionParticleVelocitySpread, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Vertical Velocity Base", gFighterExplosionParticleVerticalVelocityBase, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Vertical Velocity Spread", gFighterExplosionParticleVerticalVelocitySpread, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Velocity Decay", gFighterExplosionParticleVelocityDecay, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Gravity", gFighterExplosionParticleGravity, 1.0f);

			rScreen.WrapperSeparatorText("Visible");
			rScreen.WrapperSlider("Fighter Explosion Particle Intensity Spread", gFighterExplosionParticleIntensitySpread, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Intensity Decay", gFighterExplosionParticleIntensityDecay, 1.0f);
			rScreen.WrapperSlider("Fighter Explosion Particle Intensity Power", gFighterExplosionParticleIntensityPower, 1.0f);

			ImGui::EndTabItem();
		}

		if (rScreen.BeginSubtab("Flipbook", 3))
		{
			rScreen.ChevronIndexSelector("Explosion Flipbook Texture Index", engine::gExplosionFlipbookTextureIndex, engine::TextureManager::kExplosionFlipbookNames);
			rScreen.WrapperSlider("Explosion Flipbook Size", engine::gExplosionFlipbookSize, 1.0f);
			rScreen.WrapperSlider("Explosion Flipbook Duration", engine::gExplosionFlipbookDuration, 1.0f);
			rScreen.WrapperSlider("Explosion Flipbook Brightness", engine::gExplosionFlipbookBrightness, 1.0f);
			rScreen.WrapperSlider("Explosion Flipbook Opacity", engine::gExplosionFlipbookOpacity, 1.0f);
			rScreen.WrapperSlider("Explosion Flipbook Soft Fade", engine::gExplosionFlipbookSoftFade, 1.0f);
			rScreen.WrapperSlider("Explosion Flipbook Lighting Area", engine::gExplosionFlipbookLightingArea, 1.0f);
			rScreen.WrapperSlider("Explosion Flipbook Lighting Intensity", engine::gExplosionFlipbookLightingIntensity, 1.0f);

			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}
}

} // namespace game

#endif // BT_CLIENT
