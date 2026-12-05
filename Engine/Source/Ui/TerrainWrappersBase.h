#pragma once

#if defined(BT_CLIENT)

#include "HeightLerpWrapperQuartet.h"
#include "WrapperBase.h"

namespace engine
{

inline Wrapper gIslandAmbientOcclusion(0.65f, 0.0f, 1.0f);

inline HeightLerpWrapperQuartet gTerrainDetailNormalsMultiplier
{
	.startHeight = Wrapper(300.0f, 150.0f, 2'000.0f),
	.endHeight = Wrapper(600.0f, 150.0f, 2'000.0f),
	.low = Wrapper(1.0f, 0.0f, 1.0f),
	.high = Wrapper(0.0f, 0.0f, 1.0f),
};
// Upper bound stays below 1/3 so MakeLocalPatchTriangle never hits its single-tap cap.
inline Wrapper gTerrainPatchWeightThreshold(0.2f, 0.0f, 0.33f);
inline Wrapper gTerrainMaskHeightSharpness(0.5f, 0.0f, 1.0f);

inline Wrapper gTerrainSnowBlend(0.2f, 0.0f, 2.0f);
inline Wrapper gTerrainSnowAmbientOcclusionExclusion(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainBeachTexture(0i64, TextureIndices(TextureManager::kiTerrainBeachTextureCount));
inline Wrapper gTerrainBeachSandSize(0.1f, 0.01f, 0.4f);
inline Wrapper gTerrainBeachSandBlend(0.8f, 0.0f, 1.0f);
inline Wrapper gTerrainBeachNormalsSizeOne(0.06f, 0.001f, 0.2f);
inline Wrapper gTerrainBeachNormalsSizeTwo(0.006f, 0.005f, 0.04f);
inline Wrapper gTerrainBeachNormalsSizeThree(0.06f, 0.01f, 0.2f);
inline Wrapper gTerrainBeachNormalsBlend(0.25f, 0.0f, 1.0f);
inline Wrapper gTerrainBeachPatchBlendStrength(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainBeachPatchScale(0.1f, 0.01f, 1.0f);

inline Wrapper gTerrainRockTexture(0i64, TextureIndices(TextureManager::kiTerrainRockTextureCount));
inline Wrapper gTerrainRockSize(0.4f, 0.01f, 0.4f);
inline Wrapper gTerrainRockBlend(0.15f, 0.0f, 1.0f);
inline Wrapper gTerrainRockNormalsSizeOne(0.04f, 0.01f, 0.5f);
inline Wrapper gTerrainRockNormalsSizeTwo(0.03f, 0.005f, 0.5f);
inline Wrapper gTerrainRockNormalsSizeThree(0.25f, 0.01f, 0.5f);
inline Wrapper gTerrainRockNormalsBlend(0.7f, 0.0f, 2.0f);
inline Wrapper gTerrainRockPatchBlendStrength(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainRockPatchScale(0.4f, 0.01f, 1.0f);

inline Wrapper gTerrainVegetationGreennessThreshold(-0.012090f, -0.1f, 0.2f);
inline Wrapper gTerrainVegetationSlopeCutoff(0.809702f, 0.0f, 1.0f);
inline Wrapper gTerrainGrassDetailBlend(0.171641f, 0.0f, 1.0f);
inline Wrapper gTerrainGrassNormalBlend(0.320149f, 0.0f, 1.0f);
inline Wrapper gTerrainGrassDetailScale(0.384216f, 0.01f, 1.0f);
inline Wrapper gTerrainSoilDetailBlend(0.226617f, 0.0f, 1.0f);
inline Wrapper gTerrainSoilNormalBlend(0.305970f, 0.0f, 1.0f);
inline Wrapper gTerrainSoilDetailScale(0.497612f, 0.01f, 1.0f);
inline HeightLerpWrapperQuartet gTerrainMacroBreakupMultiplier
{
	.startHeight = Wrapper(150.0f, 150.0f, 2'000.0f),
	.endHeight = Wrapper(2'000.0f, 150.0f, 2'000.0f),
	.low = Wrapper(1.0f, 0.0f, 1.0f),
	.high = Wrapper(1.0f, 0.0f, 1.0f),
};
inline Wrapper gTerrainMacroBreakupBlend(0.094179f, 0.0f, 1.0f);
inline Wrapper gTerrainMacroBreakupScale(0.018843f, 0.005f, 0.2f);
inline Wrapper gTerrainVegetationPatchBlendStrength(1.0f, 0.0f, 1.0f);
inline Wrapper gTerrainVegetationPatchScale(0.25f, 0.01f, 1.0f);

} // namespace engine

#endif // BT_CLIENT
