#include "Tweaks.h"

#include "Ui/MapWrappersBase.h"

#if defined(BT_CLIENT)

namespace game
{

void RenderMapSection(engine::TweaksScreen& rScreen)
{
	rScreen.WrapperSlider("Map Framing", engine::gMapFraming);
	rScreen.WrapperSlider("Map Opaque Framing", engine::gMapOpaqueFraming);
	rScreen.WrapperSlider("Map Blend Seconds", engine::gMapBlendSeconds);
}

} // namespace game

#endif // BT_CLIENT
