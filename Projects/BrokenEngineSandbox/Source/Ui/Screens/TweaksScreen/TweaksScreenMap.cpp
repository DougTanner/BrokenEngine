#include "Tweaks.h"

#include "Ui/MapWrappers.h"

#if defined(BT_CLIENT)

namespace game
{

void RenderMapSection(engine::TweaksScreen& rScreen)
{
	rScreen.WrapperSlider("Map Framing", gMapFraming);
	rScreen.WrapperSlider("Map Opaque Framing", gMapOpaqueFraming);
	rScreen.WrapperSlider("Map Blend Seconds", gMapBlendSeconds);
}

} // namespace game

#endif // BT_CLIENT
