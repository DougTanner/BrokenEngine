#if defined(BT_CLIENT)

#include "GraphicsQualityWrappersBase.h"

#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/ShadowWrappersBase.h"
#include "Ui/WaterWrappersBase.h"

namespace engine
{

constexpr int64_t kiLevelCount = static_cast<int64_t>(GraphicsQualityLevel::kCount);

constexpr float kpfTerrainShadowsRenderMultipliers[kiLevelCount] {0.05f, 0.1f, 0.2f};

constexpr float kpfObjectShadowsRenderMultipliers[kiLevelCount] {0.5f, 1.0f, 2.0f};

struct LightingLevelValues
{
	float fDepositTextureMultiplier = 0.0f;
	float fSpreadTextureMultiplierStart = 0.0f;
	float fSpreadTextureMultiplierEnd = 0.0f;
	float fBlurSampleCount = 0.0f;
};

constexpr LightingLevelValues kpLightingLevels[kiLevelCount]
{
	{.fDepositTextureMultiplier = 0.5f, .fSpreadTextureMultiplierStart = 0.09f, .fSpreadTextureMultiplierEnd = 0.0005f, .fBlurSampleCount = 224.0f},
	{.fDepositTextureMultiplier = 1.0f, .fSpreadTextureMultiplierStart = 0.19f, .fSpreadTextureMultiplierEnd = 0.000667f, .fBlurSampleCount = 341.0f},
	{.fDepositTextureMultiplier = 1.0f, .fSpreadTextureMultiplierStart = 0.2f, .fSpreadTextureMultiplierEnd = 0.001f, .fBlurSampleCount = 512.0f},
};

constexpr float kpfSmokeSimulationPixels[kiLevelCount] {0.75f, 1.0f, 1.5f};

constexpr float kpfObjectShadowsBlurMultipliers[] {0.6f, 1.0f};

static int64_t LevelIndex(const engine::Wrapper& rWrapper)
{
	int64_t iLevel = rWrapper.Get<int64_t>();
	ASSERT(iLevel >= 0 && iLevel < kiLevelCount);
	return iLevel;
}

void ApplyWaterLevel()
{
	engine::gWaterMediumCascadeTwoEnabled.Set(gWaterLevel.Get<int64_t>() == static_cast<int64_t>(GraphicsQualityLevel::kHigh));
}

void ApplyTerrainShadowsLevel()
{
	engine::gShadowRenderMultiplier.Set(kpfTerrainShadowsRenderMultipliers[LevelIndex(gTerrainShadowsLevel)]);
}

void ApplyObjectShadowsLevel()
{
	engine::gObjectShadowsRenderMultiplier.Set(kpfObjectShadowsRenderMultipliers[LevelIndex(gObjectShadowsLevel)]);
}

void ApplyLightingLevel()
{
	const LightingLevelValues& rValues = kpLightingLevels[LevelIndex(gLightingLevel)];
	// DT: TEMP engine::gLightingDepositTextureMultiplier.Set(rValues.fDepositTextureMultiplier);
	engine::gSpreadTextureMultiplierStart.Set(rValues.fSpreadTextureMultiplierStart);
	engine::gSpreadTextureMultiplierEnd.Set(rValues.fSpreadTextureMultiplierEnd);
	engine::gLightingBlurSampleCount.Set(rValues.fBlurSampleCount);
}

void ApplySmokeDetailLevel()
{
	engine::gSmokeSimulationPixels.Set(kpfSmokeSimulationPixels[LevelIndex(gSmokeDetailLevel)]);
}

void ApplyObjectShadowsBlurLevel()
{
	engine::gObjectShadowsBlurMultiplier.Set(kpfObjectShadowsBlurMultipliers[gObjectShadowsBlurLevel.Get<int64_t>()]);
}

void ApplyAllGraphicsQualityLevels()
{
	ApplyWaterLevel();
	ApplyTerrainShadowsLevel();
	ApplyObjectShadowsLevel();
	ApplyLightingLevel();
	ApplySmokeDetailLevel();
	ApplyObjectShadowsBlurLevel();
}

} // namespace engine

#endif // defined(BT_CLIENT)
