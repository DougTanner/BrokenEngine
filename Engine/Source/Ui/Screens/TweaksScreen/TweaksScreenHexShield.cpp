#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/HexShieldWrappersBase.h"

namespace engine
{

void RenderHexShieldSection(TweaksScreen& rScreen)
{
	rScreen.WrapperSeparatorText("Edge");
	rScreen.WrapperSlider("Hex Shield Grow", gHexShieldGrow);
	rScreen.WrapperSlider("Hex Shield Edge Distance", gHexShieldEdgeDistance);
	rScreen.WrapperSlider("Hex Shield Edge Multiplier", gHexShieldEdgeMultiplier);

	rScreen.WrapperSeparatorText("Wave");
	rScreen.WrapperSlider("Hex Shield Wave Multiplier", gHexShieldWaveMultiplier);
	rScreen.WrapperSlider("Hex Shield Wave Dot Multiplier", gHexShieldWaveDotMultiplier);
	rScreen.WrapperSlider("Hex Shield Wave Intensity Multiplier", gHexShieldWaveIntensityMultiplier);
	rScreen.WrapperSlider("Hex Shield Wave Intensity Power", gHexShieldWaveIntensityPower);
	rScreen.WrapperSlider("Hex Shield Wave Falloff Power", gHexShieldWaveFalloffPower);

	rScreen.WrapperSeparatorText("Direction");
	rScreen.WrapperSlider("Hex Shield Direction Falloff Power", gHexShieldDirectionFalloffPower);
	rScreen.WrapperSlider("Hex Shield Direction Multiplier", gHexShieldDirectionMultiplier);

	rScreen.WrapperSeparatorText("Skybox");
	rScreen.ChevronIndexSelector("Hex Shield Skybox Texture", gHexShieldSkyboxTexture, TextureManager::kCubemapEnvironmentNames);
}

} // namespace engine

#endif // BT_CLIENT
