#include "TweaksScreen.h"

#if defined(BT_CLIENT)

#include "Graphics/Managers/TextureManager.h"
#include "Ui/MenuUtils.h"
#include "Ui/TerrainWrappersBase.h"

namespace engine
{

void RenderTerrainSection(TweaksScreen& rScreen)
{
	rScreen.WrapperSeparatorText("Ambient Occlusion");
	rScreen.WrapperSlider("Island Ambient Occlusion", gIslandAmbientOcclusion);

	rScreen.WrapperSeparatorText("Terrain Detail");
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier Start Height", gTerrainDetailNormalsMultiplier.startHeight);
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier End Height", gTerrainDetailNormalsMultiplier.endHeight);
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier Low", gTerrainDetailNormalsMultiplier.low);
	rScreen.WrapperSlider("Terrain Detail Normals Multiplier High", gTerrainDetailNormalsMultiplier.high);
	rScreen.WrapperSlider("Terrain Mask Height Sharpness", gTerrainMaskHeightSharpness);

	rScreen.WrapperSeparatorText("Beach");
	rScreen.WrapperSlider("Terrain Snow Blend", gTerrainSnowBlend);
	rScreen.WrapperSlider("Terrain Snow Ambient Occlusion Exclusion", gTerrainSnowAmbientOcclusionExclusion);
	rScreen.ChevronIndexSelector("Terrain Beach Texture", gTerrainBeachTexture, TextureManager::kTerrainBeachNames);
	rScreen.WrapperSlider("Terrain Beach Sand Size", gTerrainBeachSandSize);
	rScreen.WrapperSlider("Terrain Beach Sand Blend", gTerrainBeachSandBlend);
	rScreen.WrapperSlider("Terrain Beach Normals Size One", gTerrainBeachNormalsSizeOne);
	rScreen.WrapperSlider("Terrain Beach Normals Size Two", gTerrainBeachNormalsSizeTwo);
	rScreen.WrapperSlider("Terrain Beach Normals Size Three", gTerrainBeachNormalsSizeThree);
	rScreen.WrapperSlider("Terrain Beach Normals Blend", gTerrainBeachNormalsBlend);

	rScreen.WrapperSeparatorText("Rock");
	rScreen.ChevronIndexSelector("Terrain Rock Texture", gTerrainRockTexture, TextureManager::kTerrainRockNames);
	rScreen.WrapperSlider("Terrain Rock Size", gTerrainRockSize);
	rScreen.WrapperSlider("Terrain Rock Blend", gTerrainRockBlend);
	rScreen.WrapperSlider("Terrain Rock Normals Size One", gTerrainRockNormalsSizeOne);
	rScreen.WrapperSlider("Terrain Rock Normals Size Two", gTerrainRockNormalsSizeTwo);
	rScreen.WrapperSlider("Terrain Rock Normals Size Three", gTerrainRockNormalsSizeThree);
	rScreen.WrapperSlider("Terrain Rock Normals Blend", gTerrainRockNormalsBlend);

	rScreen.WrapperSeparatorText("Biome Detail");
	rScreen.WrapperSlider("Terrain Vegetation Greenness Threshold", gTerrainVegetationGreennessThreshold);
	rScreen.WrapperSlider("Terrain Vegetation Slope Cutoff", gTerrainVegetationSlopeCutoff);
	rScreen.ChevronIndexSelector("Terrain Grass Texture", gTerrainGrassTexture, TextureManager::kTerrainGrassNames);
	rScreen.WrapperSlider("Terrain Grass Detail Blend", gTerrainGrassDetailBlend);
	rScreen.WrapperSlider("Terrain Grass Normal Blend", gTerrainGrassNormalBlend);
	rScreen.WrapperSlider("Terrain Grass Detail Scale", gTerrainGrassDetailScale);
	rScreen.ChevronIndexSelector("Terrain Soil Texture", gTerrainSoilTexture, TextureManager::kTerrainSoilNames);
	rScreen.WrapperSlider("Terrain Soil Detail Blend", gTerrainSoilDetailBlend);
	rScreen.WrapperSlider("Terrain Soil Normal Blend", gTerrainSoilNormalBlend);
	rScreen.WrapperSlider("Terrain Soil Detail Scale", gTerrainSoilDetailScale);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier Start Height", gTerrainMacroBreakupMultiplier.startHeight);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier End Height", gTerrainMacroBreakupMultiplier.endHeight);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier Low", gTerrainMacroBreakupMultiplier.low);
	rScreen.WrapperSlider("Terrain Macro Breakup Multiplier High", gTerrainMacroBreakupMultiplier.high);
	rScreen.ChevronIndexSelector("Terrain Macro Breakup Noise Texture", gTerrainMacroBreakupNoiseTexture, TextureManager::kpNoiseTextureNames);
	rScreen.WrapperSlider("Terrain Macro Breakup Blend", gTerrainMacroBreakupBlend);
	rScreen.WrapperSlider("Terrain Macro Breakup Scale", gTerrainMacroBreakupScale);

	rScreen.WrapperSeparatorText("Canopy");
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier Start Height", gTerrainCanopyNormalMultiplier.startHeight);
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier End Height", gTerrainCanopyNormalMultiplier.endHeight);
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier Low", gTerrainCanopyNormalMultiplier.low);
	rScreen.WrapperSlider("Terrain Canopy Normal Multiplier High", gTerrainCanopyNormalMultiplier.high);
	rScreen.WrapperSlider("Terrain Canopy Normal Blend", gTerrainCanopyNormalBlend);

	rScreen.WrapperSeparatorText("Break Repetition");
	rScreen.WrapperSlider("Terrain Patch Weight Threshold", gTerrainPatchWeightThreshold);
	WrapperToggle("Terrain Rock Patch Blend Enabled", &gTerrainRockPatchBlendEnabled);
	WrapperToggle("Terrain Beach Patch Blend Enabled", &gTerrainBeachPatchBlendEnabled);
	WrapperToggle("Terrain Grass Patch Blend Enabled", &gTerrainGrassPatchBlendEnabled);
	WrapperToggle("Terrain Soil Patch Blend Enabled", &gTerrainSoilPatchBlendEnabled);
	WrapperToggle("Terrain Macro Breakup Patch Blend Enabled", &gTerrainMacroBreakupPatchBlendEnabled);
}

} // namespace engine

#endif // BT_CLIENT
