#if defined(BT_CLIENT)

#include "GraphicsSettings.h"

#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/LightingWrappersBase.h"
#include "Ui/ShadowWrappersBase.h"
#include "Ui/SmokeWrappersBase.h"
#include "Ui/SunMoonWrappersBase.h"

namespace engine
{

enum class GraphicsSettingsFlags : uint8_t
{
	kFullscreen        = 1 << 0,
	kMultisampling     = 1 << 1,
	kAnisotropy        = 1 << 2,
	kSampleShading     = 1 << 3,
	kSmoke             = 1 << 4,
	kWind              = 1 << 5,
	kLighting          = 1 << 6,
	kBloom             = 1 << 7,
};

struct GraphicsSettings
{
	static constexpr int64_t kiVersion = 31;

	common::Flags<GraphicsSettingsFlags> flags {};
	uint8_t puiPadding[3] {};
	VkPresentModeKHR vkPresentMode = VK_PRESENT_MODE_FIFO_KHR;
	VkSampleCountFlagBits vkSampleCount = VK_SAMPLE_COUNT_4_BIT;
	float fMaximumAnisotropy = 0.0f;
	float fMinimumSampleShading = 0.0f;
	float fSmokeSimulationArea = 0.0f;
	float fDayMinimumAmbient = 0.0f;
	float fLightingUpdateCadence = 1.0f;
	float fShadowUpdateCadence = 4.0f;
	// The quality levels are the single source of truth for the wrappers they drive; those wrapper values are
	// never persisted directly. uint8_t, not the enum: the file layout must not follow GraphicsQualityLevel.
	uint8_t uiWaterLevel = 0;
	uint8_t uiTerrainShadowsLevel = 0;
	uint8_t uiObjectShadowsLevel = 0;
	uint8_t uiLightingLevel = 0;
	uint8_t uiSmokeDetailLevel = 0;
	uint8_t uiWaterFoamEnabled = 1;
	uint8_t uiOrthographicProjection = 0;
	uint8_t uiObjectShadowsBlurLevel = 0;
	float fFieldOfView = 15.0f;
	float fSmokeUpdateCadence = 2.0f;
	float fCameraTilt = 20.0f;
	uint8_t uiBreakRepetition = 1;
	uint8_t puiBreakRepetitionPadding[3] {};
	float fNightMinimumAmbient = 0.0f;
	float fObjectShadowCadence = 2.0f;
};
static_assert(std::is_trivially_copyable_v<GraphicsSettings>, "GraphicsSettings must stay trivially copyable — WriteVersionedFile stamps sizeof");
static_assert(std::is_standard_layout_v<GraphicsSettings>, "GraphicsSettings must stay standard-layout — BT_OFFSETOF below is only well-defined for standard-layout types");
static_assert(BT_OFFSETOF(GraphicsSettings, flags) == 0, "GraphicsSettings::flags offset changed — the flag byte leads the file");
static_assert(BT_OFFSETOF(GraphicsSettings, puiPadding) == 1, "GraphicsSettings padding changed — common::Flags must stay one byte");
static_assert(BT_OFFSETOF(GraphicsSettings, vkPresentMode) == 4, "GraphicsSettings::vkPresentMode offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, vkSampleCount) == 8, "GraphicsSettings::vkSampleCount offset changed — VkPresentModeKHR must stay four bytes");
static_assert(BT_OFFSETOF(GraphicsSettings, fMaximumAnisotropy) == 12, "GraphicsSettings::fMaximumAnisotropy offset changed — VkSampleCountFlagBits must stay four bytes");
static_assert(BT_OFFSETOF(GraphicsSettings, fMinimumSampleShading) == 16, "GraphicsSettings::fMinimumSampleShading offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, fSmokeSimulationArea) == 20, "GraphicsSettings::fSmokeSimulationArea offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, fDayMinimumAmbient) == 24, "GraphicsSettings::fDayMinimumAmbient offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, fLightingUpdateCadence) == 28, "GraphicsSettings::fLightingUpdateCadence offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, fShadowUpdateCadence) == 32, "GraphicsSettings::fShadowUpdateCadence offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiWaterLevel) == 36, "GraphicsSettings::uiWaterLevel offset changed — the quality bytes are appended after the floats");
static_assert(BT_OFFSETOF(GraphicsSettings, uiTerrainShadowsLevel) == 37, "GraphicsSettings::uiTerrainShadowsLevel offset changed — existing quality bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiObjectShadowsLevel) == 38, "GraphicsSettings::uiObjectShadowsLevel offset changed — existing quality bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiLightingLevel) == 39, "GraphicsSettings::uiLightingLevel offset changed — existing quality bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiSmokeDetailLevel) == 40, "GraphicsSettings::uiSmokeDetailLevel offset changed — existing quality bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiWaterFoamEnabled) == 41, "GraphicsSettings::uiWaterFoamEnabled offset changed — existing quality bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiOrthographicProjection) == 42, "GraphicsSettings::uiOrthographicProjection offset changed — existing quality bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiObjectShadowsBlurLevel) == 43, "GraphicsSettings::uiObjectShadowsBlurLevel offset changed — fFieldOfView must stay four-byte aligned");
static_assert(BT_OFFSETOF(GraphicsSettings, fFieldOfView) == 44, "GraphicsSettings::fFieldOfView offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, fSmokeUpdateCadence) == 48, "GraphicsSettings::fSmokeUpdateCadence offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, fCameraTilt) == 52, "GraphicsSettings::fCameraTilt offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, uiBreakRepetition) == 56, "GraphicsSettings::uiBreakRepetition offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, puiBreakRepetitionPadding) == 57, "GraphicsSettings padding changed — sizeof must stay a multiple of four");
static_assert(BT_OFFSETOF(GraphicsSettings, fNightMinimumAmbient) == 60, "GraphicsSettings::fNightMinimumAmbient offset changed — existing setting bytes move");
static_assert(BT_OFFSETOF(GraphicsSettings, fObjectShadowCadence) == 64, "GraphicsSettings::fObjectShadowCadence offset changed — existing setting bytes move");
static_assert(sizeof(GraphicsSettings) == 68, "GraphicsSettings::kiVersion must be bumped with this layout");
constexpr char kpcGraphicsSettingsPath[] = "GraphicsSettings.bin";

void SaveGraphicsSettings()
{
	// Heap: file I/O allocates
	ScopedSuppressAllocationTracking suppress;

	GraphicsSettings graphicsSettings
	{
		.vkPresentMode = gPresentMode.Get<VkPresentModeKHR>(),
		.vkSampleCount = gSampleCount.Get<VkSampleCountFlagBits>(),
		.fMaximumAnisotropy = gMaximumAnisotropy.mfCurrent,
		.fMinimumSampleShading = gMinimumSampleShading.mfCurrent,
		.fSmokeSimulationArea = gSmokeSimulationArea.mfCurrent,
		.fDayMinimumAmbient = gSunMoonDayMinimumAmbient.mfCurrent,
		.fLightingUpdateCadence = gLightingUpdateCadence.mfCurrent,
		.fShadowUpdateCadence = gShadowUpdateCadence.mfCurrent,
		.uiWaterLevel = static_cast<uint8_t>(gWaterLevel.Get<int64_t>()),
		.uiTerrainShadowsLevel = static_cast<uint8_t>(gTerrainShadowsLevel.Get<int64_t>()),
		.uiObjectShadowsLevel = static_cast<uint8_t>(gObjectShadowsLevel.Get<int64_t>()),
		.uiLightingLevel = static_cast<uint8_t>(gLightingLevel.Get<int64_t>()),
		.uiSmokeDetailLevel = static_cast<uint8_t>(gSmokeDetailLevel.Get<int64_t>()),
		.uiWaterFoamEnabled = static_cast<uint8_t>(gWaterFoamSystemEnabled.Get<bool>()),
		.uiOrthographicProjection = static_cast<uint8_t>(gOrthographicProjection.Get<bool>()),
		.uiObjectShadowsBlurLevel = static_cast<uint8_t>(gObjectShadowsBlurLevel.Get<int64_t>()),
		.fFieldOfView = gFieldOfView.mfCurrent,
		.fSmokeUpdateCadence = gSmokeUpdateCadence.mfCurrent,
		.fCameraTilt = gCameraTilt.mfCurrent,
		.uiBreakRepetition = static_cast<uint8_t>(gBreakRepetition.Get<bool>()),
		.fNightMinimumAmbient = gSunMoonNightMinimumAmbient.mfCurrent,
		.fObjectShadowCadence = gObjectShadowCadence.mfCurrent,
	};

	graphicsSettings.flags.Set(GraphicsSettingsFlags::kFullscreen, gFullscreen.Get<bool>());
	graphicsSettings.flags.Set(GraphicsSettingsFlags::kMultisampling, gMultisampling.Get<bool>());
	graphicsSettings.flags.Set(GraphicsSettingsFlags::kAnisotropy, gAnisotropy.Get<bool>());
	graphicsSettings.flags.Set(GraphicsSettingsFlags::kSampleShading, gSampleShading.Get<bool>());
	graphicsSettings.flags.Set(GraphicsSettingsFlags::kSmoke, gSmokeEnabled.Get<bool>());
	graphicsSettings.flags.Set(GraphicsSettingsFlags::kWind, gWindEnabled.Get<bool>());
	graphicsSettings.flags.Set(GraphicsSettingsFlags::kLighting, gLightingEnabled.Get<bool>());
	graphicsSettings.flags.Set(GraphicsSettingsFlags::kBloom, gBloomEnabled.Get<bool>());

	WriteVersionedFile(kpcGraphicsSettingsPath, graphicsSettings);
}

// Returns the first invalid field's name, or nullptr when every checked field is valid.
static const char* FindInvalidGraphicsSetting(const GraphicsSettings& rGraphicsSettings)
{
	static constexpr uint8_t kuiValidFlags = std::to_underlying(GraphicsSettingsFlags::kFullscreen) | std::to_underlying(GraphicsSettingsFlags::kMultisampling) | std::to_underlying(GraphicsSettingsFlags::kAnisotropy) | std::to_underlying(GraphicsSettingsFlags::kSampleShading) | std::to_underlying(GraphicsSettingsFlags::kSmoke) | std::to_underlying(GraphicsSettingsFlags::kWind) | std::to_underlying(GraphicsSettingsFlags::kLighting) | std::to_underlying(GraphicsSettingsFlags::kBloom);
	static_assert(kuiValidFlags == std::numeric_limits<uint8_t>::max(), "Every GraphicsSettingsFlags bit is defined; restore a runtime mask check if a bit is freed or widened");

	if (!gPresentMode.IsAllowed(static_cast<float>(rGraphicsSettings.vkPresentMode)))
	{
		return "vkPresentMode";
	}

	if (!gSampleCount.IsAllowed(static_cast<float>(rGraphicsSettings.vkSampleCount)))
	{
		return "vkSampleCount";
	}

	if (!gMaximumAnisotropy.IsInRange(rGraphicsSettings.fMaximumAnisotropy))
	{
		return "fMaximumAnisotropy";
	}

	if (!gMinimumSampleShading.IsInRange(rGraphicsSettings.fMinimumSampleShading))
	{
		return "fMinimumSampleShading";
	}

	if (!gSmokeSimulationArea.IsInRange(rGraphicsSettings.fSmokeSimulationArea))
	{
		return "fSmokeSimulationArea";
	}

	if (!gSunMoonDayMinimumAmbient.IsInRange(rGraphicsSettings.fDayMinimumAmbient))
	{
		return "fDayMinimumAmbient";
	}

	if (!gSunMoonNightMinimumAmbient.IsInRange(rGraphicsSettings.fNightMinimumAmbient))
	{
		return "fNightMinimumAmbient";
	}

	if (!gLightingUpdateCadence.IsInRange(rGraphicsSettings.fLightingUpdateCadence))
	{
		return "fLightingUpdateCadence";
	}

	if (!gShadowUpdateCadence.IsInRange(rGraphicsSettings.fShadowUpdateCadence))
	{
		return "fShadowUpdateCadence";
	}

	if (!gObjectShadowCadence.IsInRange(rGraphicsSettings.fObjectShadowCadence))
	{
		return "fObjectShadowCadence";
	}

	if (!gSmokeUpdateCadence.IsInRange(rGraphicsSettings.fSmokeUpdateCadence))
	{
		return "fSmokeUpdateCadence";
	}

	if (!gWaterLevel.IsAllowed(static_cast<float>(rGraphicsSettings.uiWaterLevel)))
	{
		return "uiWaterLevel";
	}

	if (!gTerrainShadowsLevel.IsAllowed(static_cast<float>(rGraphicsSettings.uiTerrainShadowsLevel)))
	{
		return "uiTerrainShadowsLevel";
	}

	if (!gObjectShadowsLevel.IsAllowed(static_cast<float>(rGraphicsSettings.uiObjectShadowsLevel)))
	{
		return "uiObjectShadowsLevel";
	}

	if (!gLightingLevel.IsAllowed(static_cast<float>(rGraphicsSettings.uiLightingLevel)))
	{
		return "uiLightingLevel";
	}

	if (!gSmokeDetailLevel.IsAllowed(static_cast<float>(rGraphicsSettings.uiSmokeDetailLevel)))
	{
		return "uiSmokeDetailLevel";
	}

	if (!gObjectShadowsBlurLevel.IsAllowed(static_cast<float>(rGraphicsSettings.uiObjectShadowsBlurLevel)))
	{
		return "uiObjectShadowsBlurLevel";
	}

	if (rGraphicsSettings.uiWaterFoamEnabled > 1)
	{
		return "uiWaterFoamEnabled";
	}

	if (rGraphicsSettings.uiOrthographicProjection > 1)
	{
		return "uiOrthographicProjection";
	}

	if (!gFieldOfView.IsInRange(rGraphicsSettings.fFieldOfView))
	{
		return "fFieldOfView";
	}

	if (!gCameraTilt.IsInRange(rGraphicsSettings.fCameraTilt))
	{
		return "fCameraTilt";
	}

	if (rGraphicsSettings.uiBreakRepetition > 1)
	{
		return "uiBreakRepetition";
	}

	return nullptr;
}

static void LoadGraphicsQualityLevel(Wrapper& rLevel, int64_t iLevel)
{
	// Reset, not Set: loading is initialization, so no consumer should see this as a pending change.
	rLevel.Reset<int64_t>(iLevel);
}

void LoadGraphicsSettings()
{
	GraphicsSettings graphicsSettings {};

	bool bRead = ReadVersionedFile(kpcGraphicsSettingsPath, graphicsSettings);
	if (bRead)
	{
		const char* pcInvalidField = FindInvalidGraphicsSetting(graphicsSettings);
		if (pcInvalidField != nullptr)
		{
			LOG(kLoading, kWarning, "{} rejected: invalid {}", kpcGraphicsSettingsPath, pcInvalidField);
			bRead = false;
		}
	}

	if (bRead)
	{
		gFullscreen.Set(graphicsSettings.flags & GraphicsSettingsFlags::kFullscreen);
		gPresentMode.Set<VkPresentModeKHR>(graphicsSettings.vkPresentMode);
		gMultisampling.Set(graphicsSettings.flags & GraphicsSettingsFlags::kMultisampling);
		gSampleCount.Set<VkSampleCountFlagBits>(graphicsSettings.vkSampleCount);
		gAnisotropy.Set(graphicsSettings.flags & GraphicsSettingsFlags::kAnisotropy);
		gMaximumAnisotropy.Set(graphicsSettings.fMaximumAnisotropy);
		gSampleShading.Set(graphicsSettings.flags & GraphicsSettingsFlags::kSampleShading);
		gMinimumSampleShading.Set(graphicsSettings.fMinimumSampleShading);
		gOrthographicProjection.Set(graphicsSettings.uiOrthographicProjection != 0);
		gFieldOfView.Set(graphicsSettings.fFieldOfView);
		gCameraTilt.Set(graphicsSettings.fCameraTilt);
		gSmokeEnabled.Set(graphicsSettings.flags & GraphicsSettingsFlags::kSmoke);
		gSmokeSimulationArea.Set(graphicsSettings.fSmokeSimulationArea);
		gSunMoonDayMinimumAmbient.Set(graphicsSettings.fDayMinimumAmbient);
		gSunMoonNightMinimumAmbient.Set(graphicsSettings.fNightMinimumAmbient);
		gLightingUpdateCadence.Set(graphicsSettings.fLightingUpdateCadence);
		gShadowUpdateCadence.Set(graphicsSettings.fShadowUpdateCadence);
		gObjectShadowCadence.Set(graphicsSettings.fObjectShadowCadence);
		gSmokeUpdateCadence.Set(graphicsSettings.fSmokeUpdateCadence);
		gWindEnabled.Set(graphicsSettings.flags & GraphicsSettingsFlags::kWind);
		gLightingEnabled.Set(graphicsSettings.flags & GraphicsSettingsFlags::kLighting);
		gBloomEnabled.Set(graphicsSettings.flags & GraphicsSettingsFlags::kBloom);
		LoadGraphicsQualityLevel(gWaterLevel, graphicsSettings.uiWaterLevel);
		gWaterFoamSystemEnabled.Set(graphicsSettings.uiWaterFoamEnabled != 0);
		gBreakRepetition.Set(graphicsSettings.uiBreakRepetition != 0);
		LoadGraphicsQualityLevel(gTerrainShadowsLevel, graphicsSettings.uiTerrainShadowsLevel);
		LoadGraphicsQualityLevel(gObjectShadowsLevel, graphicsSettings.uiObjectShadowsLevel);
		LoadGraphicsQualityLevel(gLightingLevel, graphicsSettings.uiLightingLevel);
		LoadGraphicsQualityLevel(gSmokeDetailLevel, graphicsSettings.uiSmokeDetailLevel);
		LoadGraphicsQualityLevel(gObjectShadowsBlurLevel, graphicsSettings.uiObjectShadowsBlurLevel);
	}

	// Also on a failed read: the default levels still have to drive their underlying wrappers, otherwise a fresh
	// install shows a level the rendering values do not match.
	ApplyAllGraphicsQualityLevels();
}

void ResetGraphicsSettings()
{
	gFullscreen.mfCurrent = gFullscreen.mfDefault;
	gPresentMode.mfCurrent = gPresentMode.mfDefault;
	gMultisampling.mfCurrent = gMultisampling.mfDefault;
	gSampleCount.mfCurrent = gSampleCount.mfDefault;
	gAnisotropy.mfCurrent = gAnisotropy.mfDefault;
	gMaximumAnisotropy.mfCurrent = gMaximumAnisotropy.mfDefault;
	gSampleShading.mfCurrent = gSampleShading.mfDefault;
	gMinimumSampleShading.mfCurrent = gMinimumSampleShading.mfDefault;
	gOrthographicProjection.mfCurrent = gOrthographicProjection.mfDefault;
	gFieldOfView.mfCurrent = gFieldOfView.mfDefault;
	gCameraTilt.mfCurrent = gCameraTilt.mfDefault;
	gSmokeEnabled.mfCurrent = gSmokeEnabled.mfDefault;
	gWaterFoamSystemEnabled.mfCurrent = gWaterFoamSystemEnabled.mfDefault;
	gBreakRepetition.mfCurrent = gBreakRepetition.mfDefault;
	gSmokeSimulationArea.mfCurrent = gSmokeSimulationArea.mfDefault;
	gSunMoonDayMinimumAmbient.mfCurrent = gSunMoonDayMinimumAmbient.mfDefault;
	gSunMoonNightMinimumAmbient.mfCurrent = gSunMoonNightMinimumAmbient.mfDefault;
	gLightingUpdateCadence.mfCurrent = gLightingUpdateCadence.mfDefault;
	gShadowUpdateCadence.mfCurrent = gShadowUpdateCadence.mfDefault;
	gObjectShadowCadence.mfCurrent = gObjectShadowCadence.mfDefault;
	gSmokeUpdateCadence.mfCurrent = gSmokeUpdateCadence.mfDefault;
	gWindEnabled.mfCurrent = gWindEnabled.mfDefault;
	gLightingEnabled.mfCurrent = gLightingEnabled.mfDefault;
	gBloomEnabled.mfCurrent = gBloomEnabled.mfDefault;

	gWaterLevel.mfCurrent = gWaterLevel.mfDefault;
	gTerrainShadowsLevel.mfCurrent = gTerrainShadowsLevel.mfDefault;
	gObjectShadowsLevel.mfCurrent = gObjectShadowsLevel.mfDefault;
	gLightingLevel.mfCurrent = gLightingLevel.mfDefault;
	gSmokeDetailLevel.mfCurrent = gSmokeDetailLevel.mfDefault;
	gObjectShadowsBlurLevel.mfCurrent = gObjectShadowsBlurLevel.mfDefault;
	ApplyAllGraphicsQualityLevels();

	SaveGraphicsSettings();
}

} // namespace engine

#endif // defined(BT_CLIENT)
