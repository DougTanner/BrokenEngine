#include "KeybindsScreen.h"

#if defined(BT_CLIENT)

#include "Input/Keybinds.h"
#include "Ui/LocalizationBase.h"
#include "Ui/MenuUtils.h"

#include "Input/GameKeybinds.h"
#include "Game.h"

namespace engine
{

constexpr float kfKeybindsMaximumHeightFraction = 0.9f;
constexpr float kfKeybindColumnGutterPixels = 80.0f;
constexpr float kfKeybindKeyboardButtonMinimumWidthPixels = 360.0f;
constexpr float kfKeybindGamepadButtonMinimumWidthPixels = 320.0f;

static_assert(static_cast<int64_t>(KeyAction::kCount) + static_cast<int64_t>(game::GameKeyAction::kCount) <= KeybindsScreen::kiMaxRowCount, "KeybindsScreen::kiMaxRowCount too small");

static void RenderKeybindCell(const KeybindRowInfo& rRow, KeybindSlotKind eKind, const char* pcSlotSuffix, StandardString ePromptString, std::string_view bindingName, float fButtonWidth, float& rfHoverAnimation, common::Workbuffer& rWorkbuffer)
{
	KeybindSlot slot {.iActionIndex = rRow.iActionIndex, .eKind = eKind};
	bool bCapturing = gpInput->IsCapturingKeybind(slot);
	char pcButtonLabel[128] {};
	// Use ### so the ImGui ID depends only on the slot suffix and stays stable across rebinds and capture prompts.
	if (bCapturing)
	{
		common::ScopedWorkbufferAllocation<char*> promptUtf8 = AppendUtf8(rWorkbuffer, TranslatedString(ePromptString));
		std::snprintf(pcButtonLabel, sizeof(pcButtonLabel), "%s###%s_%s", promptUtf8.mpData, rRow.pcId, pcSlotSuffix);
	}
	else
	{
		std::snprintf(pcButtonLabel, sizeof(pcButtonLabel), "%.*s###%s_%s", static_cast<int>(bindingName.size()), bindingName.data(), rRow.pcId, pcSlotSuffix);
	}

	if (MenuButton(pcButtonLabel, ImVec2(fButtonWidth, 0.0f), rfHoverAnimation, bCapturing))
	{
		gpInput->BeginKeybindCapture(slot);
	}
}

static void RenderKeybindRow(const KeybindRowInfo& rRow, float fKeyboardButtonWidth, float fGamepadButtonWidth, float (&rpHoverAnimations)[kiSlotsPerAction], common::Workbuffer& rWorkbuffer)
{
	ActionBindings bindings = KeybindsAt(rRow.iActionIndex);

	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(AppendUtf8(rWorkbuffer, rRow.label).mpData);

	char pcName[64] {};

	ImGui::TableNextColumn();
	RenderKeybindCell(rRow, KeybindSlotKind::kPrimaryKeyboard, "Primary", StandardString::kStringPressKey, FormatVirtualKeyName(bindings.pKeys[0], pcName), fKeyboardButtonWidth, rpHoverAnimations[0], rWorkbuffer);

	ImGui::TableNextColumn();
	RenderKeybindCell(rRow, KeybindSlotKind::kSecondaryKeyboard, "Secondary", StandardString::kStringPressKey, FormatVirtualKeyName(bindings.pKeys[1], pcName), fKeyboardButtonWidth, rpHoverAnimations[1], rWorkbuffer);

	ImGui::TableNextColumn();
	if (IsGamepadBindableAction(rRow.iActionIndex))
	{
		RenderKeybindCell(rRow, KeybindSlotKind::kGamepad, "Gamepad", StandardString::kStringPressButton, FormatGamepadButtonName(bindings.eGamepadButton, pcName), fGamepadButtonWidth, rpHoverAnimations[2], rWorkbuffer);
	}
}

void KeybindsScreen::Render()
{
	if (game::gpGame->meUiState != UiState::kKeybinds)
	{
		return;
	}

	ImGuiIO& rInputOutput = ImGui::GetIO();
	ScopedMenuScale menuScale;

	ImGui::SetNextWindowPos(ImVec2(rInputOutput.DisplaySize.x * 0.5f, rInputOutput.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	// Cap root-window height without BeginChild so Input's root-window scroll gate stays intact.
	ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(rInputOutput.DisplaySize.x, rInputOutput.DisplaySize.y * kfKeybindsMaximumHeightFraction));

	ScopedMenuFont menuFont;
	ImGui::Begin("KeybindsMenu", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_HorizontalScrollbar);

	gpImGuiManager->RegisterOpaqueRectangle(ImGui::GetWindowPos(), ImGui::GetWindowSize());

	ImVec2 panelPosition = ImGui::GetWindowPos();
	ImVec2 panelSize = ImGui::GetWindowSize();
	DrawPanelAccents(ImGui::GetWindowDrawList(), panelPosition, ImVec2(panelPosition.x + panelSize.x, panelPosition.y + panelSize.y));

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;

	MenuHeading(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringKeybinds)).mpData);

	std::span<const KeyAction> engineActions = VisibleEngineKeyActions();
	std::span<const game::GameKeyAction> gameActions = game::VisibleGameKeyActions();

	float fActionColumnWidth = 0.0f;
	for (KeyAction eAction : engineActions)
	{
		fActionColumnWidth = std::max(fActionColumnWidth, ImGui::CalcTextSize(AppendUtf8(rWorkbuffer, DescribeKeybind(eAction).label).mpData).x);
	}
	for (game::GameKeyAction eAction : gameActions)
	{
		fActionColumnWidth = std::max(fActionColumnWidth, ImGui::CalcTextSize(AppendUtf8(rWorkbuffer, game::DescribeKeybind(eAction).label).mpData).x);
	}
	fActionColumnWidth += kfKeybindColumnGutterPixels * UiScale();

	// Fixed bind-button widths independent of current binding text so clicking or rebinding never reflows columns.
	// No key or gamepad button name is wider than the prompt measured here, so each width covers its full label set.
	float fKeyboardButtonWidth = std::max(MenuButtonsWidth({TranslatedString(StandardString::kStringPressKey), TranslatedString(StandardString::kStringUnbound), TranslatedString(StandardString::kStringPrimary), TranslatedString(StandardString::kStringSecondary)}), kfKeybindKeyboardButtonMinimumWidthPixels * UiScale());
	float fGamepadButtonWidth = std::max(MenuButtonsWidth({TranslatedString(StandardString::kStringPressButton), TranslatedString(StandardString::kStringUnbound), TranslatedString(StandardString::kStringGamepad)}), kfKeybindGamepadButtonMinimumWidthPixels * UiScale());

	if (ImGui::BeginTable("KeybindsTable", 4, ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_NoKeepColumnsVisible | ImGuiTableFlags_NoHostExtendX))
	{
		ImGui::TableSetupColumn("KeybindAction", ImGuiTableColumnFlags_WidthFixed, fActionColumnWidth);
		ImGui::TableSetupColumn("KeybindPrimary", ImGuiTableColumnFlags_WidthFixed, fKeyboardButtonWidth);
		ImGui::TableSetupColumn("KeybindSecondary", ImGuiTableColumnFlags_WidthFixed, fKeyboardButtonWidth);
		ImGui::TableSetupColumn("KeybindGamepad", ImGuiTableColumnFlags_WidthFixed, fGamepadButtonWidth);

		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringPrimary)).mpData);
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringSecondary)).mpData);
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringGamepad)).mpData);

		int64_t iRowIndex = 0;
		for (KeyAction eAction : engineActions)
		{
			RenderKeybindRow(DescribeKeybind(eAction), fKeyboardButtonWidth, fGamepadButtonWidth, mpfBindButtonHoverAnimations[iRowIndex++], rWorkbuffer);
		}
		for (game::GameKeyAction eAction : gameActions)
		{
			RenderKeybindRow(game::DescribeKeybind(eAction), fKeyboardButtonWidth, fGamepadButtonWidth, mpfBindButtonHoverAnimations[iRowIndex++], rWorkbuffer);
		}

		ImGui::EndTable();
	}

	ImGui::Separator();

	float fFooterButtonWidth = MenuButtonsWidth({TranslatedString(StandardString::kStringDefaults), U"Back"});

	if (MenuButton(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringDefaults)).mpData, ImVec2(fFooterButtonWidth, 0.0f), mfDefaultsHoverAnimation))
	{
		gpInput->ResetAllKeybinds();
	}

	ImGui::SameLine();

	if (MenuButton("Back", ImVec2(fFooterButtonWidth, 0.0f), mfBackHoverAnimation))
	{
		game::gpGame->LeaveSettingsScreen();
	}

	ImGui::End();
}

} // namespace engine

#endif // BT_CLIENT
