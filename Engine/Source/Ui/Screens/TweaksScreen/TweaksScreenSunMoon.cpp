#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Ui/SunMoonWrappersBase.h"

namespace engine
{

void RenderSunMoonSection(TweaksScreen& rScreen)
{
	rScreen.WrapperSeparatorText("Color Phase Boundaries (radians)");
	rScreen.WrapperSlider("Sun Moon Morning", gSunMoonMorning);
	rScreen.WrapperSlider("Sun Moon Noon Start", gSunMoonNoonStart);
	rScreen.WrapperSlider("Sun Moon Noon End", gSunMoonNoonEnd);
	rScreen.WrapperSlider("Sun Moon Evening", gSunMoonEvening);
	rScreen.WrapperSlider("Sun Moon Night Start", gSunMoonNightStart);

	rScreen.WrapperSeparatorText("Sun Intensity");
	rScreen.WrapperSlider("Sun Moon Sun Intensity Terrain", gSunMoonSunIntensityTerrain);
	rScreen.WrapperSlider("Sun Moon Sun Intensity Water", gSunMoonSunIntensityWater);
	rScreen.WrapperSlider("Sun Moon Sun Intensity Objects", gSunMoonSunIntensityObjects);
	rScreen.WrapperSlider("Sun Moon Sun Intensity Smoke", gSunMoonSunIntensitySmoke);

	rScreen.WrapperSeparatorText("Moon Intensity");
	rScreen.WrapperSlider("Sun Moon Moon Intensity Terrain", gSunMoonMoonIntensityTerrain);
	rScreen.WrapperSlider("Sun Moon Moon Intensity Water", gSunMoonMoonIntensityWater);
	rScreen.WrapperSlider("Sun Moon Moon Intensity Objects", gSunMoonMoonIntensityObjects);
	rScreen.WrapperSlider("Sun Moon Moon Intensity Smoke", gSunMoonMoonIntensitySmoke);
	rScreen.WrapperSlider("Sun Moon Moon Blue Tint", gSunMoonMoonBlueTint);

	rScreen.WrapperSeparatorText("Moon Timing (radians)");
	rScreen.WrapperSlider("Sun Moon Moonrise Start", gSunMoonMoonriseStart);
	rScreen.WrapperSlider("Sun Moon Moonrise End", gSunMoonMoonriseEnd);
	rScreen.WrapperSlider("Sun Moon Moonset Start", gSunMoonMoonsetStart);
	rScreen.WrapperSlider("Sun Moon Moonset End", gSunMoonMoonsetEnd);

	rScreen.WrapperSeparatorText("Ambient");
	rScreen.WrapperSlider("Sun Moon Day Minimum Ambient", gSunMoonDayMinimumAmbient);
	rScreen.WrapperSlider("Sun Moon Night Minimum Ambient", gSunMoonNightMinimumAmbient);
	rScreen.WrapperSlider("Sun Moon Day Ambient Multiplier", gSunMoonDayAmbientMultiplier);
	rScreen.WrapperSlider("Sun Moon Night Ambient Multiplier", gSunMoonNightAmbientMultiplier);

	rScreen.WrapperSeparatorText("Normal Tilt (radians)");
	rScreen.WrapperSlider("Sun Moon Normal Tilt", gSunMoonNormalTilt);

	rScreen.WrapperSeparatorText("Shadow Night-Gate (radians)");
	rScreen.WrapperSlider("Sun Moon Shadow Night Multiplier", gSunMoonShadowNightMultiplier);
	rScreen.WrapperSlider("Sun Moon Shadow Sunset Start", gSunMoonShadowSunsetStart);
	rScreen.WrapperSlider("Sun Moon Shadow Sunset End", gSunMoonShadowSunsetEnd);
	rScreen.WrapperSlider("Sun Moon Shadow Sunrise Start", gSunMoonShadowSunriseStart);
	rScreen.WrapperSlider("Sun Moon Shadow Sunrise End", gSunMoonShadowSunriseEnd);
}

} // namespace engine

#endif // BT_CLIENT
