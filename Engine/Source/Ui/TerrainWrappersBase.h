#pragma once

#if defined(BT_CLIENT)

#include "HeightLerpWrapperQuartet.h"
#include "WrapperBase.h"

namespace engine
{

inline Wrapper gIslandAmbientOcclusion(0.291045f, 0.0f, 1.0f);

inline HeightLerpWrapperQuartet gTerrainDetailNormalsMultiplier
{
	.startHeight = Wrapper(150.0f, 150.0f, 2'000.0f),
	.endHeight = Wrapper(675.932922f, 150.0f, 2'000.0f),
	.low = Wrapper(1.0f, 0.0f, 1.0f),
	.high = Wrapper(0.0f, 0.0f, 1.0f),
};
inline Wrapper gTerrainMaskHeightSharpness(1.0f, 0.0f, 1.0f);

inline Wrapper gTerrainSnowBlend(0.202487f, 0.0f, 2.0f);
inline Wrapper gTerrainSnowAmbientOcclusionExclusion(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainBeachTexture(6i64, TextureIndices(TextureManager::kiTerrainBeachTextureCount));
inline Wrapper gTerrainBeachSandSize(0.202090f, 0.01f, 0.4f);
inline Wrapper gTerrainBeachSandBlend(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainBeachNormalsSizeOne(0.102325f, 0.001f, 0.2f);
inline Wrapper gTerrainBeachNormalsSizeTwo(0.04f, 0.005f, 0.04f);
inline Wrapper gTerrainBeachNormalsSizeThree(0.2f, 0.01f, 0.2f);
inline Wrapper gTerrainBeachNormalsBlend(1.0f, 0.0f, 1.0f);

inline Wrapper gTerrainRockTexture(5i64, TextureIndices(TextureManager::kiTerrainRockTextureCount));
inline Wrapper gTerrainRockSize(0.4f, 0.01f, 0.4f);
inline Wrapper gTerrainRockBlend(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainRockNormalsSizeOne(0.04f, 0.01f, 0.5f);
inline Wrapper gTerrainRockNormalsSizeTwo(0.03f, 0.005f, 0.5f);
inline Wrapper gTerrainRockNormalsSizeThree(0.25f, 0.01f, 0.5f);
inline Wrapper gTerrainRockNormalsBlend(0.794527f, 0.0f, 2.0f);

inline Wrapper gTerrainVegetationGreennessThreshold(0.009329f, -0.1f, 0.2f);
inline Wrapper gTerrainVegetationSlopeCutoff(0.676618f, 0.0f, 1.0f);
inline Wrapper gTerrainGrassTexture(7i64, TextureIndices(TextureManager::kiTerrainGrassTextureCount));
inline Wrapper gTerrainGrassDetailBlend(0.99005f, 0.0f, 1.0f);
inline Wrapper gTerrainGrassNormalBlend(0.606965f, 0.0f, 1.0f);
inline Wrapper gTerrainGrassDetailScale(0.055447f, 0.01f, 1.0f);
inline Wrapper gTerrainSoilTexture(7i64, TextureIndices(TextureManager::kiTerrainSoilTextureCount));
inline Wrapper gTerrainSoilDetailBlend(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainSoilNormalBlend(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainSoilDetailScale(0.273507f, 0.01f, 1.0f);
inline HeightLerpWrapperQuartet gTerrainMacroBreakupMultiplier
{
	.startHeight = Wrapper(150.0f, 150.0f, 2'000.0f),
	.endHeight = Wrapper(2'000.0f, 150.0f, 2'000.0f),
	.low = Wrapper(0.264925f, 0.0f, 1.0f),
	.high = Wrapper(1.0f, 0.0f, 1.0f),
};
inline Wrapper gTerrainMacroBreakupNoiseTexture(0i64, TextureIndices(TextureManager::kiNoiseTextureCount));
inline Wrapper gTerrainMacroBreakupBlend(0.444030f, 0.0f, 1.0f);
inline Wrapper gTerrainMacroBreakupScale(0.019795f, 0.005f, 0.2f);

inline HeightLerpWrapperQuartet gTerrainCanopyNormalMultiplier
{
	.startHeight = Wrapper(150.0f, 150.0f, 2'000.0f),
	.endHeight = Wrapper(1'305.0995f, 150.0f, 2'000.0f),
	.low = Wrapper(0.104477f, 0.0f, 1.0f),
	.high = Wrapper(0.0f, 0.0f, 1.0f),
};
inline Wrapper gTerrainCanopyNormalBlend(2.034826f, 0.0f, 4.0f);

// Break Repetition. Upper bound stays below 1/3 so MakeLocalPatchTriangle never reaches
// MakePatchTriangleFromLattice's subtracted-term cap.
inline Wrapper gTerrainPatchWeightThreshold(0.33f, 0.0f, 0.33f);
inline Wrapper gTerrainRockPatchBlendEnabled(true);
inline Wrapper gTerrainBeachPatchBlendEnabled(true);
inline Wrapper gTerrainGrassPatchBlendEnabled(true);
inline Wrapper gTerrainSoilPatchBlendEnabled(true);
inline Wrapper gTerrainMacroBreakupPatchBlendEnabled(true);

} // namespace engine

#endif // BT_CLIENT
