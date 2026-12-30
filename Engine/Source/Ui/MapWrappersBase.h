#pragma once

#if defined(BT_CLIENT)

#include "WrapperBase.h"

namespace engine
{

inline constexpr float kfMapOpaqueFramingMinimum = 1'000.0f;
static_assert(kfMapOpaqueFramingMinimum > game::kfFramingMaximum, "The map opacity's log denominator must be positive");

// The map's final framing.
inline Wrapper gMapFraming(14'000.0f, 10'000.0f, 30'000.0f);
// The framing at which the map overlay is fully opaque. The maximum stays at or below gMapFraming's minimum so the map
// always reaches full opacity.
inline Wrapper gMapOpaqueFraming(10'000.0f, kfMapOpaqueFramingMinimum, 10'000.0f);
// The map ease length in seconds; positive, because the framing ease divides by it.
inline Wrapper gMapBlendSeconds(3.0f, 0.5f, 10.0f);

} // namespace engine

#endif // defined(BT_CLIENT)
