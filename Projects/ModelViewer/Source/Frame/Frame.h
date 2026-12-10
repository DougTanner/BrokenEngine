#pragma once

#include "Frame/FrameBase.h"

namespace game
{

inline constexpr float kfBaseHeightMeters = 10.0f;

struct Frame;
struct FramePostRender;
struct StatusChange;

struct FrameInterpolate
{
	static void GraphicsResources();
	int64_t iFrame = 0;
};

} // namespace game
