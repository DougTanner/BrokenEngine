#pragma once

#if defined(BT_CLIENT)

#include "WrapperBase.h"

namespace engine
{

inline Wrapper gExplosionFlipbookTextureIndex(3i64, TextureIndices(shaders::kiExplosionFlipbookCount));
inline Wrapper gExplosionFlipbookSize(3.085052f, 0.5f, 30.0f);
inline Wrapper gExplosionFlipbookDuration(2.0f, 0.1f, 3.0f);
inline Wrapper gExplosionFlipbookBrightness(1.534536f, 0.1f, 10.0f);
inline Wrapper gExplosionFlipbookOpacity(1.0f, 0.0f, 1.0f);
inline Wrapper gExplosionFlipbookSoftFade(8.092784f, 0.0f, 10.0f);

} // namespace engine

#endif // BT_CLIENT
