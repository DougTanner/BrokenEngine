#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/MenuUtils.h"
#include "Ui/TerrainWrappersBase.h"

namespace engine
{

void RenderTerrainSection(TweaksScreen& rScreen)
{
	int64_t iSection = giTweakSectionTerrain;

	rScreen.WrapperSeparatorText("Ambient Occlusion");
	rScreen.WrapperSlider("Island Ambient Occlusion", gIslandAmbientOcclusion, iSection);

	rScreen.WrapperSeparatorText("Terrain Detail");
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier Start Height", gTerrainDetailNormalsMultiplier.startHeight, iSection);
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier End Height", gTerrainDetailNormalsMultiplier.endHeight, iSection);
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier Low", gTerrainDetailNormalsMultiplier.low, iSection);
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier High", gTerrainDetailNormalsMultiplier.high, iSection);
	rScreen.WrapperSlider("Terrain Mask Height Sharpness", gTerrainMaskHeightSharpness, iSection);

	rScreen.WrapperSeparatorText("Beach");
	rScreen.WrapperSlider("Terrain Snow Blend", gTerrainSnowBlend, iSection);
	rScreen.WrapperSlider("Terrain Snow Ambient Occlusion Exclusion", gTerrainSnowAmbientOcclusionExclusion, iSection);
	rScreen.ChevronIndexSelector("Terrain Beach Texture", gTerrainBeachTexture, TextureManager::kTerrainBeachNames);
	rScreen.WrapperSlider("Terrain Beach Sand Size", gTerrainBeachSandSize, iSection);
	rScreen.WrapperSlider("Terrain Beach Sand Blend", gTerrainBeachSandBlend, iSection);
	rScreen.WrapperSlider("Terrain Beach Normals Size One", gTerrainBeachNormalsSizeOne, iSection);
	rScreen.WrapperSlider("Terrain Beach Normals Size Two", gTerrainBeachNormalsSizeTwo, iSection);
	rScreen.WrapperSlider("Terrain Beach Normals Size Three", gTerrainBeachNormalsSizeThree, iSection);
	rScreen.WrapperSlider("Terrain Beach Normals Blend", gTerrainBeachNormalsBlend, iSection);

	rScreen.WrapperSeparatorText("Rock");
	rScreen.ChevronIndexSelector("Terrain Rock Texture", gTerrainRockTexture, TextureManager::kTerrainRockNames);
	rScreen.WrapperSlider("Terrain Rock Size", gTerrainRockSize, iSection);
	rScreen.WrapperSlider("Terrain Rock Blend", gTerrainRockBlend, iSection);
	rScreen.WrapperSlider("Terrain Rock Normals Size One", gTerrainRockNormalsSizeOne, iSection);
	rScreen.WrapperSlider("Terrain Rock Normals Size Two", gTerrainRockNormalsSizeTwo, iSection);
	rScreen.WrapperSlider("Terrain Rock Normals Size Three", gTerrainRockNormalsSizeThree, iSection);
	rScreen.WrapperSlider("Terrain Rock Normals Blend", gTerrainRockNormalsBlend, iSection);

	rScreen.WrapperSeparatorText("Biome Detail");
	rScreen.WrapperSlider("Terrain Vegetation Greenness Threshold", gTerrainVegetationGreennessThreshold, iSection);
	rScreen.WrapperSlider("Terrain Vegetation Slope Cutoff", gTerrainVegetationSlopeCutoff, iSection);
	rScreen.ChevronIndexSelector("Terrain Grass Texture", gTerrainGrassTexture, TextureManager::kTerrainGrassNames);
	rScreen.WrapperSlider("Terrain Grass Detail Blend", gTerrainGrassDetailBlend, iSection);
	rScreen.WrapperSlider("Terrain Grass Normal Blend", gTerrainGrassNormalBlend, iSection);
	rScreen.WrapperSlider("Terrain Grass Detail Scale", gTerrainGrassDetailScale, iSection);
	rScreen.ChevronIndexSelector("Terrain Soil Texture", gTerrainSoilTexture, TextureManager::kTerrainSoilNames);
	rScreen.WrapperSlider("Terrain Soil Detail Blend", gTerrainSoilDetailBlend, iSection);
	rScreen.WrapperSlider("Terrain Soil Normal Blend", gTerrainSoilNormalBlend, iSection);
	rScreen.WrapperSlider("Terrain Soil Detail Scale", gTerrainSoilDetailScale, iSection);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier Start Height", gTerrainMacroBreakupMultiplier.startHeight, iSection);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier End Height", gTerrainMacroBreakupMultiplier.endHeight, iSection);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier Low", gTerrainMacroBreakupMultiplier.low, iSection);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier High", gTerrainMacroBreakupMultiplier.high, iSection);
	rScreen.ChevronIndexSelector("Terrain Macro Breakup Noise Texture", gTerrainMacroBreakupNoiseTexture, TextureManager::kpNoiseTextureNames);
	rScreen.WrapperSlider("Terrain Macro Breakup Blend", gTerrainMacroBreakupBlend, iSection);
	rScreen.WrapperSlider("Terrain Macro Breakup Scale", gTerrainMacroBreakupScale, iSection);

	rScreen.WrapperSeparatorText("Canopy");
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier Start Height", gTerrainCanopyNormalMultiplier.startHeight, iSection);
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier End Height", gTerrainCanopyNormalMultiplier.endHeight, iSection);
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier Low", gTerrainCanopyNormalMultiplier.low, iSection);
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier High", gTerrainCanopyNormalMultiplier.high, iSection);
	rScreen.WrapperSlider("Terrain Canopy Normal Blend", gTerrainCanopyNormalBlend, iSection);

	rScreen.WrapperSeparatorText("Break Repetition");
	rScreen.WrapperSlider("Terrain Patch Weight Threshold", gTerrainPatchWeightThreshold, iSection);
	WrapperToggle("Terrain Rock Patch Blend Enabled", &gTerrainRockPatchBlendEnabled);
	WrapperToggle("Terrain Beach Patch Blend Enabled", &gTerrainBeachPatchBlendEnabled);
	WrapperToggle("Terrain Grass Patch Blend Enabled", &gTerrainGrassPatchBlendEnabled);
	WrapperToggle("Terrain Soil Patch Blend Enabled", &gTerrainSoilPatchBlendEnabled);
	WrapperToggle("Terrain Macro Breakup Patch Blend Enabled", &gTerrainMacroBreakupPatchBlendEnabled);
}

} // namespace engine

#endif // BT_CLIENT
