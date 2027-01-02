#include "GameSettingsScreen.h"

#if defined(BT_CLIENT)

#include "Ui/GameSettings.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/LocalizationBase.h"
#include "Ui/MenuUtils.h"

#include "Game.h"

namespace engine
{

constexpr float kfUiOpacitySliderWidthPixels = 640.0f;

void GameSettingsScreen::Render()
{
	if (game::gpGame->meUiState != UiState::kGameSettings)
	{
		return;
	}

	ImGuiIO& rInputOutput = ImGui::GetIO();
	ScopedMenuScale menuScale;

	// Centered via the pivot convention (UserInterfaceDesign.txt section 5), matching Pause/Sound
	ImGui::SetNextWindowPos(ImVec2(rInputOutput.DisplaySize.x * 0.5f, rInputOutput.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));

	ScopedMenuFont menuFont;
	ImGui::Begin("GameSettingsMenu", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize);

	gpImGuiManager->RegisterOpaqueRectangle(ImGui::GetWindowPos(), ImGui::GetWindowSize());

	// Border + accent strip only — the opaque themed WindowBg must stay intact for RegisterOpaqueRectangle occlusion
	ImVec2 vPanelPosition = ImGui::GetWindowPos();
	ImVec2 vPanelSize = ImGui::GetWindowSize();
	DrawPanelAccents(ImGui::GetWindowDrawList(), vPanelPosition, ImVec2(vPanelPosition.x + vPanelSize.x, vPanelPosition.y + vPanelSize.y));

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;

	MenuHeading(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringGameSettings)).mpData);

	// Language row: the six labels stay in their own language, so they are never localized through the string table.
	// Font and geometry are stepped down to the utility tier so a six-button row reads below the primary controls.
	{
		const ImGuiStyle& rStyle = ImGui::GetStyle();
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(rStyle.FramePadding.x * kfLanguageMenuGeometryScale, rStyle.FramePadding.y * kfLanguageMenuGeometryScale));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(rStyle.ItemSpacing.x * kfLanguageMenuGeometryScale, rStyle.ItemSpacing.y * kfLanguageMenuGeometryScale));

		ScopedMenuFont languageFont(kfLanguageMenuFontScale);

		// Uniform text-driven width = max CalcTextSize over the 6 labels under the shared Latin/CJK font,
		// plus frame padding to match the button chrome. Buttons share one row via SameLine (default spacing).
		float fLanguageButtonWidth = 0.0f;
		for (const LanguageOption& rLanguageOption : kpLanguageOptions)
		{
			fLanguageButtonWidth = std::max(fLanguageButtonWidth, ImGui::CalcTextSize(rLanguageOption.pcLabel).x);
		}
		fLanguageButtonWidth += ImGui::GetStyle().FramePadding.x * 4.0f;

		for (int64_t i = 0; const LanguageOption& rLanguageOption : kpLanguageOptions)
		{
			if (i > 0)
			{
				ImGui::SameLine();
			}

			bool bSelected = (geLanguage == rLanguageOption.eLanguage);

			if (MenuButton(rLanguageOption.pcLabel, ImVec2(fLanguageButtonWidth, 0.0f), mpfLanguageHoverAnimations[i], bSelected))
			{
				geLanguage = rLanguageOption.eLanguage;
			}
			++i;
		}

		ImGui::PopStyleVar(2);
	}

	// Resizing the menu under the mouse would move the buttons away from it, so a new size waits for the mouse to leave the row
	ImGui::BeginGroup();
	WrapperPlusMinus("Font Size", &gUiFontScale);
	ImGui::EndGroup();
	gpImGuiManager->mbHoldFontScale = ImGui::IsItemHovered();

	ImGui::Separator();

	WrapperToggle("Opaque UI", &gOpaqueUi);
	ImGui::SetNextItemWidth(kfUiOpacitySliderWidthPixels * UiScale());
	WrapperSlider("UI Opacity", &gUiOpacity);

	RadioRow("Theme", &gUiTheme, {{"Naval Steel", static_cast<float>(UiTheme::kNavalSteel)}, {"Dark Amber", static_cast<float>(UiTheme::kDarkAmber)}, {"Midnight Mauve", static_cast<float>(UiTheme::kMidnightMauve)}});

	ImGui::Separator();

	// One themed width shared by both buttons (measured under the live menu font)
	float fButtonWidth = MenuButtonsWidth({TranslatedString(StandardString::kStringDefaults), U"Back"});

	if (MenuButton(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringDefaults)).mpData, ImVec2(fButtonWidth, 0.0f), mfDefaultsHoverAnimation))
	{
		ResetGameSettings();
	}

	ImGui::SameLine();

	if (MenuButton("Back", ImVec2(fButtonWidth, 0.0f), mfBackHoverAnimation))
	{
		game::gpGame->LeaveSettingsScreen();
	}

	ImGui::End();
}

} // namespace engine

#endif // BT_CLIENT
