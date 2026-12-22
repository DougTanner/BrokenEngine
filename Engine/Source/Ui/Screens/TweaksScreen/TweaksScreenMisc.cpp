#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/MenuUtils.h"
#include "Ui/MiscWrappersBase.h"

namespace engine
{

void RenderMiscellaneousSection(TweaksScreen& rScreen)
{
	rScreen.WrapperSeparatorText("Misc");
	rScreen.WrapperSlider("Misc Debug Texture Linear Range", gMiscDebugTextureLinearRange);
	rScreen.WrapperSlider("Extra Area", gExtraArea);

	WrapperToggle("Orthographic Projection", &gOrthographicProjection);
	ImGui::BeginDisabled(gOrthographicProjection.Get<bool>());
	rScreen.WrapperSlider("Field of View", gFieldOfView);
	rScreen.WrapperSlider("Camera Tilt", gCameraTilt);
	ImGui::EndDisabled();

	rScreen.WrapperSeparatorText("Observer Camera");
	rScreen.WrapperSlider("Observer Pan Speed", gObserverPanSpeed);
	rScreen.WrapperSlider("Observer Pan Acceleration", gObserverPanAcceleration);
	rScreen.WrapperSlider("Observer Pan Deceleration", gObserverPanDeceleration);
	rScreen.WrapperSlider("Observer Edge Scroll Margin", gObserverEdgeScrollMargin);
	rScreen.WrapperSlider("Observer Zoom Speed Scaling", gObserverZoomSpeedScaling);

	rScreen.WrapperSeparatorText("Particles");
	rScreen.ChevronIndexSelector("Explosion Particle Texture", gExplosionParticleTexture, TextureManager::kpParticleLongNames);
}

} // namespace engine

#endif // BT_CLIENT
