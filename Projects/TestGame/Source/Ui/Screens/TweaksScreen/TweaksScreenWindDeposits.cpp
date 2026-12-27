#include "Tweaks.h"

#include "Ui/WindDepositsWrappers.h"

#if defined(BT_CLIENT)

namespace game
{

void RenderWindDepositsTab(engine::TweaksScreen& rScreen)
{
	rScreen.WrapperSeparatorText("Omni");
	rScreen.WrapperSlider("Wind Deposit Omni Width", gWindDepositOmniWidth);
	rScreen.WrapperSlider("Wind Deposit Omni Intensity", gWindDepositOmniIntensity);
	rScreen.WrapperSlider("Wind Deposit Omni Length Multiplier", gWindDepositOmniLengthMultiplier);

	rScreen.WrapperSeparatorText("Fighters");
	rScreen.WrapperSlider("Wind Deposit Fighters Width", gWindDepositFightersWidth);
	rScreen.WrapperSlider("Wind Deposit Fighters Intensity", gWindDepositFightersIntensity);
	rScreen.WrapperSlider("Wind Deposit Fighters Length Multiplier", gWindDepositFightersLengthMultiplier);

	rScreen.WrapperSeparatorText("Omni Blasters");
	rScreen.WrapperSlider("Wind Deposit Omni Blasters Width", gWindDepositOmniBlastersWidth);
	rScreen.WrapperSlider("Wind Deposit Omni Blasters Intensity", gWindDepositOmniBlastersIntensity);
	rScreen.WrapperSlider("Wind Deposit Omni Blasters Length Multiplier", gWindDepositOmniBlastersLengthMultiplier);

	rScreen.WrapperSeparatorText("Explosions");
	rScreen.WrapperSlider("Wind Deposit Explosions Width", gWindDepositExplosionsWidth);
	rScreen.WrapperSlider("Wind Deposit Explosions Intensity", gWindDepositExplosionsIntensity);
}

} // namespace game

#endif // BT_CLIENT
