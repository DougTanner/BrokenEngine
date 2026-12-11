#pragma once

#if defined(BT_CLIENT)

#include "WrapperBase.h"

namespace engine
{

inline Wrapper gExplosionFlipbookTextureIndex(3i64, TextureIndices(shaders::kiExplosionFlipbookCount));
inline Wrapper gExplosionFlipbookSize(0.804124f, 0.1f, 5.0f);
inline Wrapper gExplosionFlipbookDuration(0.197165f, 0.05f, 1.0f);
inline Wrapper gExplosionFlipbookBrightness(6.938144f, 0.1f, 15.0f);
inline Wrapper gExplosionFlipbookOpacity(1.0f, 0.0f, 1.0f);
inline Wrapper gExplosionFlipbookSoftFade(8.195876f, 0.0f, 20.0f);
inline Wrapper gExplosionFlipbookLightingArea(4.0f, 0.0f, 16.0f);
inline Wrapper gExplosionFlipbookLightingIntensity(2.0f, 0.0f, 16.0f);

} // namespace engine

#endif // BT_CLIENT
