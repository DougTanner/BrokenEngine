#include "Pch.h"

#if defined(BT_CLIENT)

#include "Agent/AgentUiRegistry.h"

namespace engine
{

// Length of the display portion of an ImGui label — everything before the "##" id separator (or the whole string).
static int64_t DisplayLength(std::string_view label)
{
	int64_t iSeparator = static_cast<int64_t>(label.find("##"));
	return iSeparator == static_cast<int64_t>(std::string_view::npos) ? static_cast<int64_t>(label.size()) : iSeparator;
}

static constexpr char LowerAscii(char cChar)
{
	return (cChar >= 'A' && cChar <= 'Z') ? static_cast<char>(cChar - 'A' + 'a') : cChar;
}

static bool ContainsCaseInsensitive(std::string_view haystack, std::string_view needle)
{
	if (needle.empty())
	{
		return true;
	}
	for (int64_t i = 0; i < std::ssize(haystack); ++i)
	{
		int64_t j = 0;
		while (j < std::ssize(needle) && i + j < std::ssize(haystack) && LowerAscii(haystack[i + j]) == LowerAscii(needle[j]))
		{
			++j;
		}
		if (j == std::ssize(needle))
		{
			return true;
		}
	}
	return false;
}

AgentUiRegistry::AgentUiRegistry()
: common::Singleton<AgentUiRegistry>(gpAgentUiRegistry, this)
{
}

int64_t AgentUiRegistry::FindPendingLabel(ImGuiID uiIdentifier) const
{
	for (int64_t i = 0; i < miPendingLabelCount; ++i)
	{
		if (mpPendingLabels[i].uiIdentifier == uiIdentifier)
		{
			return i;
		}
	}
	return -1;
}

void AgentUiRegistry::RemovePendingLabel(int64_t iIndex)
{
	--miPendingLabelCount;
	if (iIndex != miPendingLabelCount)
	{
		mpPendingLabels[iIndex] = mpPendingLabels[miPendingLabelCount];
	}
}

int64_t AgentUiRegistry::FindWriteItem(ImGuiID uiIdentifier) const
{
	// Search newest records first, so every caller reaches the same record when an identifier repeats in a frame.
	for (int64_t i = mpiItemCount[miWrite] - 1; i >= 0; --i)
	{
		if (mpItems[miWrite][i].uiIdentifier == uiIdentifier)
		{
			return i;
		}
	}
	return -1;
}

void AgentUiRegistry::HookItemAdd(ImGuiID uiIdentifier, const XMFLOAT4& rf4Rectangle, std::string_view window, bool bDisabled, bool bVisible)
{
	int64_t iPendingLabel = FindPendingLabel(uiIdentifier);
	bool bEmptyRectangle = rf4Rectangle.x >= rf4Rectangle.z || rf4Rectangle.y >= rf4Rectangle.w;
	if (iPendingLabel >= 0 && bEmptyRectangle)
	{
		// A tab reports a zero-size layout placeholder after its label and before its real tab rectangle.
		return;
	}

	int64_t& riCount = mpiItemCount[miWrite];
	if (riCount >= kiMaxItems)
	{
		return; // capacity bound — silently drop overflow (registry is best-effort snapshot)
	}
	AgentUiItem& rItem = mpItems[miWrite][riCount];
	rItem.uiIdentifier = uiIdentifier;
	rItem.f4Rectangle = rf4Rectangle;
	rItem.iStatusFlags = bVisible ? static_cast<int64_t>(ImGuiItemStatusFlags_Visible) : 0;
	rItem.bDisabled = bDisabled;
	rItem.pcLabel[0] = '\0';
	rItem.pcValue[0] = '\0';
	CopyStringParameter(rItem.pcWindow, window);
	if (iPendingLabel >= 0)
	{
		CopyStringParameter(rItem.pcLabel, mpPendingLabels[iPendingLabel].pcLabel);
		RemovePendingLabel(iPendingLabel);
	}
	++riCount;
}

void AgentUiRegistry::HookItemInfo(ImGuiID uiIdentifier, const char* pcLabel, int64_t iStatusFlags)
{
	// Tabs can emit ItemInfo before their ItemAdd, so a miss falls through to the pending labels.
	int64_t iItem = FindWriteItem(uiIdentifier);
	if (iItem >= 0)
	{
		AgentUiItem& rItem = mpItems[miWrite][iItem];
		if (pcLabel != nullptr && pcLabel[0] != '\0')
		{
			CopyStringParameter(rItem.pcLabel, pcLabel);
		}
		rItem.iStatusFlags |= iStatusFlags;
		return;
	}

	if (pcLabel == nullptr || pcLabel[0] == '\0')
	{
		return;
	}

	int64_t iPendingLabel = FindPendingLabel(uiIdentifier);
	if (iPendingLabel < 0)
	{
		if (miPendingLabelCount >= kiMaxPendingLabels)
		{
			return; // capacity bound — silently drop overflow (registry is best-effort snapshot)
		}
		iPendingLabel = miPendingLabelCount++;
		mpPendingLabels[iPendingLabel].uiIdentifier = uiIdentifier;
	}
	// The pre-ItemAdd status belongs to the prior item for tabs; only the label crosses into pending state.
	CopyStringParameter(mpPendingLabels[iPendingLabel].pcLabel, pcLabel);
}

void AgentUiRegistry::RecordItemValue(ImGuiID uiIdentifier, const char* pcFormat, double fValue)
{
	int64_t iItem = FindWriteItem(uiIdentifier);
	if (iItem < 0)
	{
		return;
	}
	AgentUiItem& rItem = mpItems[miWrite][iItem];
	std::snprintf(rItem.pcValue, sizeof(rItem.pcValue), pcFormat, fValue);
}

void AgentUiRegistry::RecordItemChecked(ImGuiID uiIdentifier, bool bChecked)
{
	int64_t iItem = FindWriteItem(uiIdentifier);
	if (iItem < 0)
	{
		return;
	}
	AgentUiItem& rItem = mpItems[miWrite][iItem];
	rItem.iStatusFlags |= static_cast<int64_t>(ImGuiItemStatusFlags_Checkable);
	if (bChecked)
	{
		rItem.iStatusFlags |= static_cast<int64_t>(ImGuiItemStatusFlags_Checked);
	}
	else
	{
		rItem.iStatusFlags &= ~static_cast<int64_t>(ImGuiItemStatusFlags_Checked);
	}
}

void AgentUiRegistry::Swap()
{
	// Snapshot the window list of the just-completed frame into the write buffer before flipping.
	ImGuiContext* pContext = ImGui::GetCurrentContext();
	int64_t& riWindowCount = mpiWindowCount[miWrite];
	riWindowCount = 0;
	for (ImGuiWindow* pWindow : pContext->Windows)
	{
		if (!pWindow->Active)
		{
			continue;
		}
		if (riWindowCount >= kiMaxWindows)
		{
			break;
		}
		AgentUiWindow& rWindow = mpWindows[miWrite][riWindowCount];
		CopyStringParameter(rWindow.pcName, pWindow->Name);
		rWindow.f4Rectangle = XMFLOAT4(pWindow->Pos.x, pWindow->Pos.y, pWindow->Pos.x + pWindow->Size.x, pWindow->Pos.y + pWindow->Size.y);
		rWindow.bFocused = (pContext->NavWindow == pWindow);
		++riWindowCount;
	}

	// Publish: the write buffer becomes the read buffer; reset the new write buffer's item count for the next frame.
	std::swap(miWrite, miRead);
	mpiItemCount[miWrite] = 0;
	miPendingLabelCount = 0;
}

int64_t AgentUiRegistry::ResolveLabel(std::string_view label, const char* pcWindow) const
{
	int64_t iCount = mpiItemCount[miRead];
	int64_t iNeedleDisplay = DisplayLength(label);

	// Three resolution tiers, tried in order; the first tier with any match decides (single -> hit, multiple -> ambiguous).
	for (int64_t k = 0; k < 3; ++k)
	{
		int64_t iFound = kiNotFound;
		int64_t iMatches = 0;
		for (int64_t i = 0; i < iCount; ++i)
		{
			const AgentUiItem& rItem = mpItems[miRead][i];
			if (pcWindow != nullptr && std::strcmp(rItem.pcWindow, pcWindow) != 0)
			{
				continue;
			}
			if (rItem.pcLabel[0] == '\0')
			{
				continue;
			}

			std::string_view itemLabel = rItem.pcLabel;
			bool bMatch = false;
			if (k == 0)
			{
				bMatch = itemLabel == label;
			}
			else if (k == 1)
			{
				int64_t iItemDisplay = DisplayLength(itemLabel);
				bMatch = iItemDisplay == iNeedleDisplay && itemLabel.substr(0, static_cast<size_t>(iNeedleDisplay)) == label.substr(0, static_cast<size_t>(iNeedleDisplay));
			}
			else
			{
				bMatch = ContainsCaseInsensitive(itemLabel, label);
			}

			if (bMatch)
			{
				++iMatches;
				iFound = i;
			}
		}

		if (iMatches == 1)
		{
			return iFound;
		}
		if (iMatches > 1)
		{
			return kiAmbiguous;
		}
	}

	return kiNotFound;
}

} // namespace engine

// Global Dear ImGui test-engine hooks match imgui_internal.h and run from ItemAdd()/ItemInfo() with
// IMGUI_ENABLE_TEST_ENGINE and g.TestEngineHookItems active. The vendored ImGui wrapper enables the hooks; ImGuiManager
// enables item hooks for the agent layer, and these hooks forward to AgentUiRegistry on the client.

void ImGuiTestEngineHook_ItemAdd(ImGuiContext* pContext, ImGuiID uiIdentifier, const ImRect& rBoundingBox, [[maybe_unused]] const ImGuiLastItemData* pItemData)
{
	const char* pcWindow = pContext->CurrentWindow->Name;
	bool bDisabled = (pContext->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
	// ItemAdd passes the navigation rectangle, which excludes a slider's text label, and sets ImGuiItemStatusFlags_Visible
	// from the full bounding box only after this hook. HookItemInfo merges that flag when ItemInfo follows ItemAdd.
	bool bVisible = rBoundingBox.Overlaps(pContext->CurrentWindow->ClipRect);
	engine::gpAgentUiRegistry->HookItemAdd(uiIdentifier, XMFLOAT4(rBoundingBox.Min.x, rBoundingBox.Min.y, rBoundingBox.Max.x, rBoundingBox.Max.y), pcWindow, bDisabled, bVisible);
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* pContext, ImGuiID uiIdentifier, const char* pcLabel, ImGuiItemStatusFlags iStatusFlags)
{
	// Begin() registers a window pseudo-item under the window's name, which is not an activatable item. Leaving its
	// label empty omits it from describe_ui and label lookup (kiNotFound); window names remain queryable through the
	// window snapshot.
	if (pContext->CurrentWindow != nullptr && uiIdentifier == pContext->CurrentWindow->ID)
	{
		return;
	}
	engine::gpAgentUiRegistry->HookItemInfo(uiIdentifier, pcLabel, static_cast<int64_t>(iStatusFlags));
}

void ImGuiTestEngineHook_Log([[maybe_unused]] ImGuiContext* pContext, [[maybe_unused]] const char* pcFormat, ...)
{
	// No-op: the registry needs item rects/labels only, not the test-engine log stream.
}

const char* ImGuiTestEngine_FindItemDebugLabel([[maybe_unused]] ImGuiContext* pContext, [[maybe_unused]] ImGuiID uiIdentifier)
{
	return nullptr;
}

#endif // defined(BT_CLIENT)
