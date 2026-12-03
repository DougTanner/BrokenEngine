#include "ChatScreen.h"

#if defined(BT_CLIENT)

#include "Ui/LocalizationBase.h"
#include "Ui/MenuUtils.h"

#include "Game.h"

namespace engine
{

constexpr float kfChatEdgeMarginFraction = 0.025f;
constexpr float kfChatWidthFraction = 0.3f;
constexpr float kfChatHistoryMaximumHeightFraction = 0.4f;
constexpr std::chrono::seconds kChatFadeDuration = 8s;
constexpr float kfChatShadowOffsetPixels = 2.0f;
constexpr float kfEditIconRoundingPixels = 6.0f;
constexpr float kfNameDialogButtonMinimumWidthPixels = 280.0f;

static int FilterAsciiPrintable(ImGuiInputTextCallbackData* pData)
{
	return (pData->EventChar >= 0x20 && pData->EventChar <= 0x7E) ? 0 : 1;
}

static bool DrawEditNameButton(ImVec2 vSize, float& rfHoverAnimation)
{
	// PressedOnClick fires on the exact mouse-down frame ##Chat deactivates so the click is never lost on mouse-up;
	// EnableNav keeps harness click automation working.
	bool bPressed = ImGui::InvisibleButton("##EditPlayerName", vSize, static_cast<ImGuiButtonFlags>(ImGuiButtonFlags_EnableNav) | static_cast<ImGuiButtonFlags>(ImGuiButtonFlags_PressedOnClick));
	UpdateItemHoverAnimation(rfHoverAnimation);

	ImVec2 vMinimum = ImGui::GetItemRectMin();
	ImVec2 vMaximum = ImGui::GetItemRectMax();
	ImDrawList* pDrawList = ImGui::GetWindowDrawList();
	float fRounding = kfEditIconRoundingPixels * UiScale();

	ImVec4 f4Fill = ImGui::IsItemActive() ? ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive) : InterpolateColor(ImGui::GetStyleColorVec4(ImGuiCol_Button), ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered), rfHoverAnimation);
	ImVec4 f4Border = InterpolateColor(ImGui::GetStyleColorVec4(ImGuiCol_Border), ImGui::GetStyleColorVec4(ImGuiCol_NavCursor), rfHoverAnimation);
	pDrawList->AddRectFilled(vMinimum, vMaximum, ImGui::GetColorU32(f4Fill), fRounding);
	pDrawList->AddRect(vMinimum, vMaximum, ImGui::GetColorU32(f4Border), fRounding);

	float fSide = std::min(vMaximum.x - vMinimum.x, vMaximum.y - vMinimum.y);
	auto IconPoint = [&](float fU, float fV) -> ImVec2
	{
		return ImVec2(vMinimum.x + fU * fSide, vMinimum.y + fV * fSide);
	};

	ImU32 uiIconColor = ImGui::GetColorU32(ImGuiCol_Text);
	// Diagonal pencil: eraser cap, shaft, and nib pointing down-left.
	pDrawList->AddQuadFilled(IconPoint(0.66f, 0.18f), IconPoint(0.82f, 0.34f), IconPoint(0.77f, 0.39f), IconPoint(0.61f, 0.23f), uiIconColor);
	pDrawList->AddQuadFilled(IconPoint(0.57f, 0.27f), IconPoint(0.73f, 0.43f), IconPoint(0.41f, 0.75f), IconPoint(0.25f, 0.59f), uiIconColor);
	pDrawList->AddTriangleFilled(IconPoint(0.23f, 0.62f), IconPoint(0.38f, 0.77f), IconPoint(0.18f, 0.82f), uiIconColor);

	return bPressed;
}

void ChatScreen::Render()
{
	ChatLog& rChatLog = game::gpGame->mChatLog;
	if ((game::gpGame->mGameFlags & GameFlags::kMainMenu) || game::gpGame->meUiState != UiState::kNone)
	{
		rChatLog.eEditorState = ChatLog::EditorState::kClosed;
		rChatLog.pcInput[0] = '\0';
		return;
	}

	ImGuiIO& rInputOutput = ImGui::GetIO();
	ScopedMenuScale menuScale;
	ScopedMenuFont menuFont;

	ImVec2 vAnchor(rInputOutput.DisplaySize.x * 0.5f, rInputOutput.DisplaySize.y * (1.0f - kfChatEdgeMarginFraction));
	float fWidth = rInputOutput.DisplaySize.x * kfChatWidthFraction;

	// The input box sits at the anchor and the history stacks on its top edge, so the box is drawn first.
	if (rChatLog.eEditorState == ChatLog::EditorState::kChatInput)
	{
		ImGui::SetNextWindowPos(vAnchor, ImGuiCond_Always, ImVec2(0.5f, 1.0f));
		ImGui::SetNextWindowSize(ImVec2(fWidth, 0.0f));
		ImGui::Begin("ChatInput", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize);

		// Appearing covers both the opening frame and an ImGuiManager recreation while the box stays open.
		if (ImGui::IsWindowAppearing())
		{
			ImGui::SetKeyboardFocusHere();
			// Holding the Enter that opened the box would otherwise repeat into the field and close it at once.
			ImGui::SetKeyOwner(ImGuiKey_Enter, ImGuiKeyOwner_Any, ImGuiInputFlags_LockUntilRelease);
			ImGui::SetKeyOwner(ImGuiKey_KeypadEnter, ImGuiKeyOwner_Any, ImGuiInputFlags_LockUntilRelease);
		}

		bool bCanEditName = gpClient != nullptr && (gpClient->mStateFlags & Client::ClientStateFlags::kConnectionAccepted);
		float fIconSize = ImGui::GetFrameHeight();
		if (bCanEditName)
		{
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - fIconSize - ImGui::GetStyle().ItemSpacing.x);
		}
		else
		{
			ImGui::SetNextItemWidth(-std::numeric_limits<float>::min());
		}

		bool bEntered = ImGui::InputText("##Chat", rChatLog.pcInput, sizeof(rChatLog.pcInput), ImGuiInputTextFlags_EnterReturnsTrue);
		bool bChatDeactivated = ImGui::IsItemDeactivated();
		if (bEntered && gpClient != nullptr)
		{
			gpClient->SendChat(rChatLog.pcInput);
		}

		bool bEditClicked = false;
		if (bCanEditName)
		{
			ImGui::SameLine();
			bEditClicked = DrawEditNameButton(ImVec2(fIconSize, fIconSize), mfEditIconHoverAnimation);
		}

		if (bEditClicked)
		{
			static_assert(sizeof(gpClient->mpcPlayerName) <= sizeof(rChatLog.pcInput));
			std::copy(std::begin(gpClient->mpcPlayerName), std::end(gpClient->mpcPlayerName), std::begin(rChatLog.pcInput));
			rChatLog.eEditorState = ChatLog::EditorState::kNameDialog;
		}
		else if (bEntered || bChatDeactivated)
		{
			// Deactivation without Enter is Esc (InputText's own cancel) or a click elsewhere.
			rChatLog.eEditorState = ChatLog::EditorState::kClosed;
			rChatLog.pcInput[0] = '\0';
		}

		vAnchor.y = ImGui::GetWindowPos().y;
		ImGui::End();
	}

	if (rChatLog.eEditorState == ChatLog::EditorState::kNameDialog && (gpClient == nullptr || !(gpClient->mStateFlags & Client::ClientStateFlags::kConnectionAccepted)))
	{
		rChatLog.eEditorState = ChatLog::EditorState::kClosed;
		rChatLog.pcInput[0] = '\0';
	}
	if (rChatLog.eEditorState == ChatLog::EditorState::kNameDialog && !ImGui::IsPopupOpen("EditPlayerName"))
	{
		ImGui::OpenPopup("EditPlayerName");
	}
	if (ImGui::IsPopupOpen("EditPlayerName"))
	{
		ImGui::SetNextWindowPos(ImVec2(rInputOutput.DisplaySize.x * 0.5f, rInputOutput.DisplaySize.y * kfModalAnchorFractionY), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		if (ImGui::BeginPopupModal("EditPlayerName", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_AlwaysAutoResize))
		{
			if (rChatLog.eEditorState != ChatLog::EditorState::kNameDialog)
			{
				ImGui::CloseCurrentPopup();
			}
			else
			{
				ImVec2 vPanelPosition = ImGui::GetWindowPos();
				ImVec2 vPanelSize = ImGui::GetWindowSize();
				DrawPanelAccents(ImGui::GetWindowDrawList(), vPanelPosition, ImVec2(vPanelPosition.x + vPanelSize.x, vPanelPosition.y + vPanelSize.y));

				common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
				MenuHeading(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringPlayerName)).mpData);

				const ImGuiStyle& rStyle = ImGui::GetStyle();
				float fMaxContentWidth = std::max(rInputOutput.DisplaySize.x - (rStyle.WindowPadding.x + rStyle.DisplaySafeAreaPadding.x) * 2.0f, 1.0f);
				float fDesiredButtonWidth = std::max(MenuButtonsWidth({TranslatedString(StandardString::kStringSave), TranslatedString(StandardString::kStringCancel)}), kfNameDialogButtonMinimumWidthPixels * UiScale());
				float fSideBySideWidth = fDesiredButtonWidth * 2.0f + rStyle.ItemSpacing.x;
				bool bStackButtons = fSideBySideWidth > fMaxContentWidth;
				float fButtonWidth = bStackButtons ? std::min(fDesiredButtonWidth, fMaxContentWidth) : fDesiredButtonWidth;
				float fInputWidth = bStackButtons ? fButtonWidth : fSideBySideWidth;

				if (ImGui::IsWindowAppearing())
				{
					ImGui::SetKeyboardFocusHere();
					ImGui::SetKeyOwner(ImGuiKey_Enter, ImGuiKeyOwner_Any, ImGuiInputFlags_LockUntilRelease);
					ImGui::SetKeyOwner(ImGuiKey_KeypadEnter, ImGuiKeyOwner_Any, ImGuiInputFlags_LockUntilRelease);
				}

				static_assert(NetworkMessages::ClientSetPlayerNameMessage::kiMaxNameBytes + 1 <= sizeof(rChatLog.pcInput));
				ImGui::SetNextItemWidth(fInputWidth);
				bool bEntered = ImGui::InputTextWithHint("##PlayerName", AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringPlayerName)).mpData, rChatLog.pcInput, NetworkMessages::ClientSetPlayerNameMessage::kiMaxNameBytes + 1, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CallbackCharFilter, FilterAsciiPrintable);

				ImGui::Dummy(ImVec2(0.0f, kfHeadingGapPixels * UiScale()));

				bool bSaveClicked = MenuButton(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringSave)).mpData, ImVec2(fButtonWidth, 0.0f), mfSaveHoverAnimation);
				if (!bStackButtons)
				{
					ImGui::SameLine();
				}
				bool bCancelClicked = MenuButton(AppendUtf8(rWorkbuffer, TranslatedString(StandardString::kStringCancel)).mpData, ImVec2(fButtonWidth, 0.0f), mfCancelHoverAnimation);

				bool bModalEnter = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
				if (bEntered || bModalEnter || bSaveClicked)
				{
					gpClient->SendPlayerName(rChatLog.pcInput);
					rChatLog.eEditorState = ChatLog::EditorState::kClosed;
					rChatLog.pcInput[0] = '\0';
					ImGui::CloseCurrentPopup();
				}
				else if (ImGui::IsKeyPressed(ImGuiKey_Escape) || bCancelClicked)
				{
					rChatLog.eEditorState = ChatLog::EditorState::kClosed;
					rChatLog.pcInput[0] = '\0';
					ImGui::CloseCurrentPopup();
				}
			}
			ImGui::EndPopup();
		}
	}

	// NoFocusOnAppearing: focusing this window would deactivate the input box while it is being typed in.
	ImGui::SetNextWindowPos(vAnchor, ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(fWidth, 0.0f), ImVec2(fWidth, rInputOutput.DisplaySize.y * kfChatHistoryMaximumHeightFraction));
	ImGui::Begin("ChatHistory", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize);

	float fShadowOffset = std::max(std::round(kfChatShadowOffsetPixels * UiScale()), 1.0f);
	std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	for (int64_t i = 0; i < rChatLog.iCount; ++i)
	{
		const ChatLog::Entry& rEntry = rChatLog.pEntries[(rChatLog.iHead + i) % ChatLog::kiCapacity];
		float fAlpha = rChatLog.eEditorState == ChatLog::EditorState::kChatInput ? 1.0f : 1.0f - std::chrono::duration<float>(now - rEntry.receivedTime) / kChatFadeDuration;
		if (fAlpha <= 0.0f)
		{
			continue;
		}

		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fAlpha);
		// The shadow uses TextWrapped's font, origin, and wrap width so both copies wrap identically.
		ImVec2 vPosition = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), ImGui::GetFontSize(), vPosition + ImVec2(fShadowOffset, fShadowOffset), ImGui::GetColorU32(IM_COL32_BLACK), rEntry.pcText, nullptr, ImGui::CalcWrapWidthForPos(vPosition, 0.0f));
		ImGui::TextWrapped("%s", rEntry.pcText);
		ImGui::PopStyleVar();
	}

	// Keeps the newest line visible once the open box shows more history than the height cap.
	ImGui::SetScrollHereY(1.0f);
	ImGui::End();
}

} // namespace engine

#endif // BT_CLIENT
