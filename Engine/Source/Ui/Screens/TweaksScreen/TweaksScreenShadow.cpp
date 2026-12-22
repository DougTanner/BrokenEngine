#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Ui/MenuUtils.h"
#include "Ui/ShadowWrappersBase.h"

namespace engine
{

void RenderShadowSection(TweaksScreen& rScreen)
{
	rScreen.WrapperSeparatorText("Quality / Perf");
	rScreen.WrapperSlider("Shadow Render Multiplier", gShadowRenderMultiplier);
	rScreen.WrapperSlider("Shadow Texel Ramp Meters Per Second", gShadowTexelRampMetersPerSecond);
	rScreen.WrapperSlider("Shadow Temporal Blend", gShadowTemporalBlend);
	rScreen.WrapperSlider("Shadow Update Cadence", gShadowUpdateCadence);

	rScreen.WrapperSeparatorText("Feather");
	rScreen.WrapperSlider("Shadow Feather Noon", gShadowFeatherNoon);
	rScreen.WrapperSlider("Shadow Feather Noon Offset", gShadowFeatherNoonOffset);
	rScreen.WrapperSlider("Shadow Feather Sunset", gShadowFeatherSunset);
	rScreen.WrapperSlider("Shadow Feather Sunset Offset", gShadowFeatherSunsetOffset);
	rScreen.WrapperSlider("Shadow Feather Power", gShadowFeatherPower);
	rScreen.WrapperSlider("Shadow Distance Falloff", gShadowDistanceFalloff);
	rScreen.WrapperSlider("Shadow Blur Sigma", gShadowBlurSigma);
	rScreen.WrapperSlider("Shadow Affect Ambient", gShadowAffectAmbient);
	rScreen.WrapperSlider("Shadow Height Fade Top", gShadowHeightFadeTop);
	rScreen.WrapperSlider("Shadow Height Fade Bottom", gShadowHeightFadeBottom);

	rScreen.WrapperSeparatorText("Object Shadows");
	rScreen.WrapperSlider("Object Shadows Render Multiplier", gObjectShadowsRenderMultiplier);
	rScreen.WrapperSlider("Object Shadows Blur Multiplier", gObjectShadowsBlurMultiplier);
	rScreen.WrapperSlider("Object Shadow Cadence", gObjectShadowCadence);
	rScreen.WrapperSlider("Object Shadows Noon", gObjectShadowsNoon);
	rScreen.WrapperSlider("Object Shadows Sunset", gObjectShadowsSunset);
	rScreen.WrapperSlider("Object Shadows Sunset Stretch", gObjectShadowsSunsetStretch);
	rScreen.WrapperSlider("Object Shadows Stretch Power", gObjectShadowsStretchPower);
	rScreen.WrapperSlider("Object Shadows Blur Sigma", gObjectShadowsBlurSigma);
	rScreen.WrapperSlider("Object Shadows Blur Radius Noon", gObjectShadowsBlurRadiusNoon);
	rScreen.WrapperSlider("Object Shadows Blur Radius Sunset", gObjectShadowsBlurRadiusSunset);
	rScreen.WrapperSlider("Object Shadows Terrain Shadow Fade", gObjectShadowsTerrainShadowFade);
	rScreen.WrapperSlider("Object Shadows Underwater Fade", gObjectShadowsUnderwaterFade);
	rScreen.WrapperSlider("Smoke Shadow Intensity", gSmokeShadowIntensity);
}

} // namespace engine

#endif // BT_CLIENT
