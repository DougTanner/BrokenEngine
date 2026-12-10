#include "Tweaks.h"

#include "Graphics/Managers/TextureManager.h"
#include "Ui/LightingWrappersBase.h"

#include "Ui/LightingWrappers.h"

#if defined(BT_CLIENT)

namespace game
{

struct LightingEffectSlider
{
	std::string_view label;
	engine::Wrapper* pWrapper = nullptr;
};

struct LightingEffectDescriptor
{
	static constexpr int64_t kiMaximumSliders = 8;

	const char* pcName = nullptr;
	const engine::Wrapper* pIsolateKey = nullptr;
	std::string_view textureLabel;
	engine::Wrapper* pTextureWrapper = nullptr;
	std::span<const std::string_view> textureNames;
	int64_t iVisibleCount = 0;
	LightingEffectSlider pVisibleSliders[kiMaximumSliders] {};
	int64_t iLightingCount = 0;
	LightingEffectSlider pLightingSliders[kiMaximumSliders] {};
};

constexpr LightingEffectDescriptor kpLightingEffects[] =
{
	{
		.pcName = "Explosions - Primary",
		.pIsolateKey = &gExplosionPrimaryLightingIntensityOne,
		.iLightingCount = 6,
		.pLightingSliders =
		{
			{.label = "Explosion Primary Lighting Area One", .pWrapper = &gExplosionPrimaryLightingAreaOne},
			{.label = "Explosion Primary Lighting Area Two", .pWrapper = &gExplosionPrimaryLightingAreaTwo},
			{.label = "Explosion Primary Lighting Area Three", .pWrapper = &gExplosionPrimaryLightingAreaThree},
			{.label = "Explosion Primary Lighting Intensity One", .pWrapper = &gExplosionPrimaryLightingIntensityOne},
			{.label = "Explosion Primary Lighting Intensity Two", .pWrapper = &gExplosionPrimaryLightingIntensityTwo},
			{.label = "Explosion Primary Lighting Intensity Three", .pWrapper = &gExplosionPrimaryLightingIntensityThree},
		},
	},
	{
		.pcName = "Explosions - Secondary",
		.pIsolateKey = &gExplosionSecondaryLightingIntensityOne,
		.iLightingCount = 6,
		.pLightingSliders =
		{
			{.label = "Explosion Secondary Lighting Area One", .pWrapper = &gExplosionSecondaryLightingAreaOne},
			{.label = "Explosion Secondary Lighting Area Two", .pWrapper = &gExplosionSecondaryLightingAreaTwo},
			{.label = "Explosion Secondary Lighting Area Three", .pWrapper = &gExplosionSecondaryLightingAreaThree},
			{.label = "Explosion Secondary Lighting Intensity One", .pWrapper = &gExplosionSecondaryLightingIntensityOne},
			{.label = "Explosion Secondary Lighting Intensity Two", .pWrapper = &gExplosionSecondaryLightingIntensityTwo},
			{.label = "Explosion Secondary Lighting Intensity Three", .pWrapper = &gExplosionSecondaryLightingIntensityThree},
		},
	},
	{
		.pcName = "Blasters - Terrain Crater",
		.pIsolateKey = &gCraterLightingIntensityOne,
		.iVisibleCount = 8,
		.pVisibleSliders =
		{
			{.label = "Crater Visible Area One", .pWrapper = &gCraterVisibleAreaOne},
			{.label = "Crater Visible Area Two", .pWrapper = &gCraterVisibleAreaTwo},
			{.label = "Crater Visible Area Three", .pWrapper = &gCraterVisibleAreaThree},
			{.label = "Crater Visible Area Four", .pWrapper = &gCraterVisibleAreaFour},
			{.label = "Crater Visible Intensity One", .pWrapper = &gCraterVisibleIntensityOne},
			{.label = "Crater Visible Intensity Two", .pWrapper = &gCraterVisibleIntensityTwo},
			{.label = "Crater Visible Intensity Three", .pWrapper = &gCraterVisibleIntensityThree},
			{.label = "Crater Visible Intensity Four", .pWrapper = &gCraterVisibleIntensityFour},
		},
		.iLightingCount = 8,
		.pLightingSliders =
		{
			{.label = "Crater Lighting Area One", .pWrapper = &gCraterLightingAreaOne},
			{.label = "Crater Lighting Area Two", .pWrapper = &gCraterLightingAreaTwo},
			{.label = "Crater Lighting Area Three", .pWrapper = &gCraterLightingAreaThree},
			{.label = "Crater Lighting Area Four", .pWrapper = &gCraterLightingAreaFour},
			{.label = "Crater Lighting Intensity One", .pWrapper = &gCraterLightingIntensityOne},
			{.label = "Crater Lighting Intensity Two", .pWrapper = &gCraterLightingIntensityTwo},
			{.label = "Crater Lighting Intensity Three", .pWrapper = &gCraterLightingIntensityThree},
			{.label = "Crater Lighting Intensity Four", .pWrapper = &gCraterLightingIntensityFour},
		},
	},
	{
		.pcName = "Omnis - Area Light",
		.pIsolateKey = &gOmniBlasterLightingIntensity,
		.iVisibleCount = 1,
		.pVisibleSliders =
		{
			{.label = "Omni Area Light Visible Intensity", .pWrapper = &gOmniAreaLightVisibleIntensity},
		},
		.iLightingCount = 2,
		.pLightingSliders =
		{
			{.label = "Omni Blaster Lighting Area", .pWrapper = &gOmniBlasterLightingArea},
			{.label = "Omni Blaster Lighting Intensity", .pWrapper = &gOmniBlasterLightingIntensity},
		},
	},
	{
		.pcName = "Omnis - Impact Light",
		.pIsolateKey = &gOmniImpactLightingIntensityOne,
		.iVisibleCount = 4,
		.pVisibleSliders =
		{
			{.label = "Omni Impact Visible Area One", .pWrapper = &gOmniImpactVisibleAreaOne},
			{.label = "Omni Impact Visible Area Two", .pWrapper = &gOmniImpactVisibleAreaTwo},
			{.label = "Omni Impact Visible Intensity One", .pWrapper = &gOmniImpactVisibleIntensityOne},
			{.label = "Omni Impact Visible Intensity Two", .pWrapper = &gOmniImpactVisibleIntensityTwo},
		},
		.iLightingCount = 4,
		.pLightingSliders =
		{
			{.label = "Omni Impact Lighting Area One", .pWrapper = &gOmniImpactLightingAreaOne},
			{.label = "Omni Impact Lighting Area Two", .pWrapper = &gOmniImpactLightingAreaTwo},
			{.label = "Omni Impact Lighting Intensity One", .pWrapper = &gOmniImpactLightingIntensityOne},
			{.label = "Omni Impact Lighting Intensity Two", .pWrapper = &gOmniImpactLightingIntensityTwo},
		},
	},
	{
		.pcName = "Omnis - Hex Shield",
		.pIsolateKey = &gHexShieldLightingIntensity,
		.iVisibleCount = 1,
		.pVisibleSliders =
		{
			{.label = "Hex Shield Intensity Decay", .pWrapper = &gHexShieldIntensityDecay},
		},
		.iLightingCount = 2,
		.pLightingSliders =
		{
			{.label = "Hex Shield Lighting Area", .pWrapper = &gHexShieldLightingArea},
			{.label = "Hex Shield Lighting Intensity", .pWrapper = &gHexShieldLightingIntensity},
		},
	},
	{
		.pcName = "Omnis - Heal Beam",
		.pIsolateKey = &gOmniHealBeamLightingIntensity,
		.iVisibleCount = 2,
		.pVisibleSliders =
		{
			{.label = "Omni Heal Beam Width", .pWrapper = &gOmniHealBeamWidth},
			{.label = "Omni Heal Beam Visible Intensity", .pWrapper = &gOmniHealBeamVisibleIntensity},
		},
		.iLightingCount = 2,
		.pLightingSliders =
		{
			{.label = "Omni Heal Beam Lighting Area", .pWrapper = &gOmniHealBeamLightingArea},
			{.label = "Omni Heal Beam Lighting Intensity", .pWrapper = &gOmniHealBeamLightingIntensity},
		},
	},
	{
		.pcName = "Missiles - Exhaust",
		.pIsolateKey = &gMissileExhaustLightingIntensity,
		.iVisibleCount = 1,
		.pVisibleSliders =
		{
			{.label = "Missile Exhaust Visible Intensity", .pWrapper = &gMissileExhaustVisibleIntensity},
		},
		.iLightingCount = 2,
		.pLightingSliders =
		{
			{.label = "Missile Exhaust Lighting Area", .pWrapper = &gMissileExhaustLightingArea},
			{.label = "Missile Exhaust Lighting Intensity", .pWrapper = &gMissileExhaustLightingIntensity},
		},
	},
	{
		.pcName = "Fighters - Hit Flash",
		.pIsolateKey = &gHitFlashLightingIntensityOne,
		.iVisibleCount = 4,
		.pVisibleSliders =
		{
			{.label = "Hit Flash Visible Area One", .pWrapper = &gHitFlashVisibleAreaOne},
			{.label = "Hit Flash Visible Area Two", .pWrapper = &gHitFlashVisibleAreaTwo},
			{.label = "Hit Flash Visible Intensity One", .pWrapper = &gHitFlashVisibleIntensityOne},
			{.label = "Hit Flash Visible Intensity Two", .pWrapper = &gHitFlashVisibleIntensityTwo},
		},
		.iLightingCount = 4,
		.pLightingSliders =
		{
			{.label = "Hit Flash Lighting Area One", .pWrapper = &gHitFlashLightingAreaOne},
			{.label = "Hit Flash Lighting Area Two", .pWrapper = &gHitFlashLightingAreaTwo},
			{.label = "Hit Flash Lighting Intensity One", .pWrapper = &gHitFlashLightingIntensityOne},
			{.label = "Hit Flash Lighting Intensity Two", .pWrapper = &gHitFlashLightingIntensityTwo},
		},
	},
	{
		.pcName = "Fighters - Beam Impact",
		.pIsolateKey = &gFighterBeamImpactLightingIntensityOne,
		.textureLabel = "Fighter Beam Impact Texture",
		.pTextureWrapper = &gFighterBeamImpactTexture,
		.textureNames = engine::TextureManager::kpParticleSquareNames,
		.iVisibleCount = 4,
		.pVisibleSliders =
		{
			{.label = "Fighter Beam Impact Visible Area One", .pWrapper = &gFighterBeamImpactVisibleAreaOne},
			{.label = "Fighter Beam Impact Visible Area Two", .pWrapper = &gFighterBeamImpactVisibleAreaTwo},
			{.label = "Fighter Beam Impact Visible Intensity One", .pWrapper = &gFighterBeamImpactVisibleIntensityOne},
			{.label = "Fighter Beam Impact Visible Intensity Two", .pWrapper = &gFighterBeamImpactVisibleIntensityTwo},
		},
		.iLightingCount = 4,
		.pLightingSliders =
		{
			{.label = "Fighter Beam Impact Lighting Area One", .pWrapper = &gFighterBeamImpactLightingAreaOne},
			{.label = "Fighter Beam Impact Lighting Area Two", .pWrapper = &gFighterBeamImpactLightingAreaTwo},
			{.label = "Fighter Beam Impact Lighting Intensity One", .pWrapper = &gFighterBeamImpactLightingIntensityOne},
			{.label = "Fighter Beam Impact Lighting Intensity Two", .pWrapper = &gFighterBeamImpactLightingIntensityTwo},
		},
	},
	{
		.pcName = "Fighters - Beam",
		.pIsolateKey = &gFighterBeamLightingIntensity,
		.iVisibleCount = 2,
		.pVisibleSliders =
		{
			{.label = "Fighter Beam Width", .pWrapper = &gFighterBeamWidth},
			{.label = "Fighter Beam Visible Intensity", .pWrapper = &gFighterBeamVisibleIntensity},
		},
		.iLightingCount = 2,
		.pLightingSliders =
		{
			{.label = "Fighter Beam Lighting Area", .pWrapper = &gFighterBeamLightingArea},
			{.label = "Fighter Beam Lighting Intensity", .pWrapper = &gFighterBeamLightingIntensity},
		},
	},
};

void RenderLightingEffectsTab(engine::TweaksScreen& rScreen)
{
	int64_t iSection = engine::giTweakSectionLighting;
	static int64_t siSelectedEffect = 0;
	static bool sbIsolateVisible = false;
	static bool sbIsolateLighting = false;

	bool bAnotherSliderActive = !rScreen.mActiveSlider.empty();
	if (bAnotherSliderActive)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.0f);
	}

	ImGuiID uiComboId = ImGui::GetID("Effect");
	if (ImGui::BeginCombo("Effect", kpLightingEffects[siSelectedEffect].pcName))
	{
		for (int64_t i = 0; i < std::ssize(kpLightingEffects); ++i)
		{
			bool bSelected = (i == siSelectedEffect);
			if (ImGui::Selectable(kpLightingEffects[i].pcName, bSelected) && !bAnotherSliderActive)
			{
				siSelectedEffect = i;
			}
			if (bSelected)
			{
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}
	if (engine::gpAgentUiRegistry != nullptr)
	{
		engine::gpAgentUiRegistry->HookItemInfo(uiComboId, "Effect", 0);
	}

	bool bIsolateVisible = sbIsolateVisible;
	if (ImGui::Checkbox("Isolate Visible", &bIsolateVisible) && !bAnotherSliderActive)
	{
		sbIsolateVisible = bIsolateVisible;
	}
	ImGui::SameLine();
	bool bIsolateLighting = sbIsolateLighting;
	if (ImGui::Checkbox("Isolate Lighting", &bIsolateLighting) && !bAnotherSliderActive)
	{
		sbIsolateLighting = bIsolateLighting;
	}

	if (bAnotherSliderActive)
	{
		ImGui::PopStyleVar();
	}

	const LightingEffectDescriptor& rEffect = kpLightingEffects[siSelectedEffect];
	engine::gpIsolatedVisibleEffect = sbIsolateVisible ? rEffect.pIsolateKey : nullptr;
	engine::gpIsolatedLightingDeposit = sbIsolateLighting ? rEffect.pIsolateKey : nullptr;

	if (ImGui::BeginTable("LightingEffectsColumns", 2))
	{
		ImGui::TableNextColumn();
		rScreen.WrapperSeparatorText("Visible");
		if (rEffect.pTextureWrapper != nullptr)
		{
			rScreen.ChevronIndexSelector(rEffect.textureLabel, *rEffect.pTextureWrapper, rEffect.textureNames);
		}
		for (int64_t i = 0; i < rEffect.iVisibleCount; ++i)
		{
			rScreen.WrapperSlider(rEffect.pVisibleSliders[i].label, *rEffect.pVisibleSliders[i].pWrapper, iSection, 1.0f);
		}

		ImGui::TableNextColumn();
		rScreen.WrapperSeparatorText("Lighting Deposit");
		for (int64_t i = 0; i < rEffect.iLightingCount; ++i)
		{
			rScreen.WrapperSlider(rEffect.pLightingSliders[i].label, *rEffect.pLightingSliders[i].pWrapper, iSection, 1.0f);
		}

		ImGui::EndTable();
	}
}

} // namespace game

#endif // BT_CLIENT
