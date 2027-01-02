#if defined(BT_CLIENT)

#include "Ui/MenuUtils.h"

#include "Agent/AgentUiRegistry.h"
#include "Ui/Screens/TweaksScreen/TweaksScreen.h"
#include "Ui/GraphicsSettingsWrappersBase.h"

namespace engine
{

common::ScopedWorkbufferAllocation<char*> AppendUtf8(common::Workbuffer& rWorkbuffer, std::u32string_view u32String)
{
	// Reserve the worst case (4 UTF-8 bytes per code point + the null terminator), encode in a single pass, then
	// shrink to the actual length. The returned move-only handle owns the frame, so the bytes stay valid through
	// the caller's full-expression, including the consuming ImGui call's read through mpData.
	common::ScopedWorkbufferAllocation<char*> scopedAllocation = rWorkbuffer.PushBuffer<char*>(static_cast<int64_t>(u32String.size()) * 4 + 1);
	char* pcBase = scopedAllocation.mpData;
	char* pcWrite = pcBase;
	for (char32_t cCodePoint : u32String)
	{
		if (cCodePoint < 0x80)
		{
			*pcWrite++ = static_cast<char>(cCodePoint);
		}
		else if (cCodePoint < 0x800)
		{
			*pcWrite++ = static_cast<char>(0xC0 | (cCodePoint >> 6));
			*pcWrite++ = static_cast<char>(0x80 | (cCodePoint & 0x3F));
		}
		else if (cCodePoint < 0x10000)
		{
			*pcWrite++ = static_cast<char>(0xE0 | (cCodePoint >> 12));
			*pcWrite++ = static_cast<char>(0x80 | ((cCodePoint >> 6) & 0x3F));
			*pcWrite++ = static_cast<char>(0x80 | (cCodePoint & 0x3F));
		}
		else
		{
			*pcWrite++ = static_cast<char>(0xF0 | (cCodePoint >> 18));
			*pcWrite++ = static_cast<char>(0x80 | ((cCodePoint >> 12) & 0x3F));
			*pcWrite++ = static_cast<char>(0x80 | ((cCodePoint >> 6) & 0x3F));
			*pcWrite++ = static_cast<char>(0x80 | (cCodePoint & 0x3F));
		}
	}
	*pcWrite++ = '\0';
	rWorkbuffer.ShrinkLastPushBuffer(static_cast<int64_t>(pcWrite - pcBase));
	return scopedAllocation;
}

bool WrapperToggle(std::string_view label, engine::Wrapper* pWrapper)
{
	bool bValue = pWrapper->Get<bool>();
	if (ImGui::Checkbox(label.data(), &bValue))
	{
		pWrapper->Set(bValue);
		RecordTweakChange(label, *pWrapper);
		return true;
	}
	return false;
}

bool WrapperSlider(std::string_view label, engine::Wrapper* pWrapper, std::string_view format)
{
	float fValue = pWrapper->mfCurrent;
	bool bChanged = false;
	if (ImGui::SliderFloat(label.data(), &fValue, pWrapper->mfMin, pWrapper->mfMax, format.data()) && std::isfinite(fValue))
	{
		pWrapper->Set(fValue);
		bChanged = true;
	}
	if (gpAgentUiRegistry != nullptr)
	{
		gpAgentUiRegistry->RecordItemValue(ImGui::GetID(label.data()), format.data(), static_cast<double>(pWrapper->mfCurrent));
	}
	return bChanged;
}

bool RadioRow(const char* pcHeader, engine::Wrapper* pWrapper, std::initializer_list<std::pair<const char*, float>> options)
{
	// A click's Set changes mfCurrent mid-loop; the pre-click value keeps the drawn checked option stable this frame
	float fCurrent = pWrapper->mfCurrent;

	if (pcHeader != nullptr)
	{
		ImGui::TextUnformatted(pcHeader);
	}

	// Rows that repeat the same option labels (the Low/Medium/High quality rows) would otherwise collide on ImGui's
	// label-derived IDs; the wrapper address is the row's stable identity. A headed row's options carry a "##<header>"
	// suffix so the harness names each one uniquely within its window.
	ImGui::PushID(pWrapper);

	char pcLabel[64] {};
	auto OptionLabel = [&](const char* pcOption) -> const char*
	{
		if (pcHeader == nullptr)
		{
			return pcOption;
		}
		std::snprintf(pcLabel, sizeof(pcLabel), "%s##%s", pcOption, pcHeader);
		return pcLabel;
	};

	bool bChanged = false;
	bool bFirst = true;
	for (const std::pair<const char*, float>& rOption : options)
	{
		if (!bFirst)
		{
			// Wrap to a new line when the next radio would clip at the column edge (long labels like "Midnight Mauve")
			ImGui::SameLine();
			float fOptionWidth = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(rOption.first).x;
			if (ImGui::GetContentRegionAvail().x < fOptionWidth)
			{
				ImGui::NewLine();
			}
		}
		bFirst = false;

		if (ImGui::RadioButton(OptionLabel(rOption.first), fCurrent == rOption.second) && fCurrent != rOption.second)
		{
			pWrapper->Set(rOption.second);
			bChanged = true;
		}
	}

	if (gpAgentUiRegistry != nullptr)
	{
		float fFinal = pWrapper->mfCurrent;
		for (const std::pair<const char*, float>& rOption : options)
		{
			gpAgentUiRegistry->RecordItemChecked(ImGui::GetID(OptionLabel(rOption.first)), fFinal == rOption.second);
		}
	}
	ImGui::PopID();
	return bChanged;
}

bool WrapperPlusMinus(std::string_view label, engine::Wrapper* pWrapper)
{
	static constexpr float kfStep = 0.1f;
	bool bChanged = false;
	ImGui::Text("%s", label.data());
	ImGui::SameLine();
	ImGui::PushID(label.data());
	ImGuiID uiMinusId = ImGui::GetID("-");
	ImGuiID uiPlusId = ImGui::GetID("+");
	if (ImGui::Button("-"))
	{
		pWrapper->Set(pWrapper->mfCurrent - kfStep);
		bChanged = true;
	}
	ImGui::SameLine();
	ImGui::Text("%.0f%%", pWrapper->mfCurrent * 100.0f);
	// Reserve the width of the longest value so "+" stays in place when the digit count changes
	char pcLongestValue[16] {};
	std::snprintf(pcLongestValue, sizeof(pcLongestValue), "%.0f%%", pWrapper->mfMax * 100.0f);
	float fSpareWidth = ImGui::CalcTextSize(pcLongestValue).x - ImGui::GetItemRectSize().x;
	ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x + fSpareWidth);
	if (ImGui::Button("+"))
	{
		pWrapper->Set(pWrapper->mfCurrent + kfStep);
		bChanged = true;
	}
	if (gpAgentUiRegistry != nullptr)
	{
		gpAgentUiRegistry->RecordItemValue(uiMinusId, "%.0f%%", static_cast<double>(pWrapper->mfCurrent * 100.0f));
		gpAgentUiRegistry->RecordItemValue(uiPlusId, "%.0f%%", static_cast<double>(pWrapper->mfCurrent * 100.0f));
	}
	ImGui::PopID();
	return bChanged;
}

constexpr float kfActivationDistancePixels = 350.0f;
constexpr float kfSlideRate = 8.0f;
constexpr float kfPanelRounding = 8.0f;
constexpr float kfButtonRounding = 6.0f;
constexpr float kfPanelBorderThickness = 2.0f;
constexpr float kfAccentStripThickness = 3.0f;
constexpr float kfButtonAccentBarWidth = 6.0f;
constexpr float kfHoverAnimationRate = 12.0f;

// Custom menu chrome follows engine::UiTheme and ImGuiManager.cpp's ThemePalettes.
struct MenuChrome
{
	ImVec4 f4PanelBorder;
	ImVec4 f4Accent;
	ImVec4 f4ButtonFill;
	ImVec4 f4ButtonHover;
	ImVec4 f4ButtonActive;
	ImVec4 f4BackdropDim;
};

constexpr MenuChrome kpMenuChromes[]
{
	// kNavalSteel
	{
		.f4PanelBorder = ImVec4(0.30f, 0.42f, 0.52f, 0.8f),
		.f4Accent = ImVec4(0.15f, 0.75f, 0.85f, 1.0f),
		.f4ButtonFill = ImVec4(0.10f, 0.14f, 0.18f, 0.75f),
		.f4ButtonHover = ImVec4(0.16f, 0.36f, 0.44f, 0.9f),
		.f4ButtonActive = ImVec4(0.10f, 0.55f, 0.65f, 0.95f),
		.f4BackdropDim = ImVec4(0.0f, 0.0f, 0.0f, 0.55f),
	},
	// kDarkAmber
	{
		.f4PanelBorder = ImVec4(0.45f, 0.38f, 0.26f, 0.8f),
		.f4Accent = ImVec4(0.95f, 0.65f, 0.15f, 1.0f),
		.f4ButtonFill = ImVec4(0.14f, 0.13f, 0.11f, 0.75f),
		.f4ButtonHover = ImVec4(0.42f, 0.30f, 0.12f, 0.9f),
		.f4ButtonActive = ImVec4(0.62f, 0.42f, 0.10f, 0.95f),
		.f4BackdropDim = ImVec4(0.0f, 0.0f, 0.0f, 0.55f),
	},
	// kMidnightMauve
	{
		.f4PanelBorder = ImVec4(0.36f, 0.36f, 0.48f, 0.8f),
		.f4Accent = ImVec4(0.80f, 0.65f, 0.97f, 1.0f),
		.f4ButtonFill = ImVec4(0.14f, 0.14f, 0.20f, 0.75f),
		.f4ButtonHover = ImVec4(0.30f, 0.26f, 0.42f, 0.9f),
		.f4ButtonActive = ImVec4(0.55f, 0.42f, 0.72f, 0.95f),
		.f4BackdropDim = ImVec4(0.0f, 0.0f, 0.0f, 0.55f),
	},
};
static_assert(std::size(kpMenuChromes) == static_cast<size_t>(engine::UiTheme::kCount));

ImVec4 InterpolateColor(const ImVec4& rf4FirstColor, const ImVec4& rf4SecondColor, float fInterpolationFactor)
{
	return ImVec4(std::lerp(rf4FirstColor.x, rf4SecondColor.x, fInterpolationFactor), std::lerp(rf4FirstColor.y, rf4SecondColor.y, fInterpolationFactor), std::lerp(rf4FirstColor.z, rf4SecondColor.z, fInterpolationFactor), std::lerp(rf4FirstColor.w, rf4SecondColor.w, fInterpolationFactor));
}

void UpdateItemHoverAnimation(float& rfHoverAnimation)
{
	bool bHovered = ImGui::IsItemHovered();
	// io.DeltaTime is uncapped wall-clock time; a long UI hitch pushes the interpolant past 1 and overshoots.
	rfHoverAnimation += ((bHovered ? 1.0f : 0.0f) - rfHoverAnimation) * std::min(common::ExponentialInterpolant(kfHoverAnimationRate, ImGui::GetIO().DeltaTime), 1.0f);
}

// GetColorU32 additionally multiplies by style.Alpha, so BeginDisabled dims custom chrome like stock widgets
static ImU32 ChromeColor(const ImVec4& rf4Color, float fAlphaScale = 1.0f)
{
	return ImGui::GetColorU32(ImVec4(rf4Color.x, rf4Color.y, rf4Color.z, rf4Color.w * fAlphaScale));
}

float ComputeMouseOpennessTarget(const SlidePanelState& rState, ImVec2 vAnchor, float fSidePivotSign)
{
	const ImGuiIO& rInputOutput = ImGui::GetIO();

	float fRectangleMinimumX = (fSidePivotSign > 0.0f) ? (vAnchor.x - rState.vLastSize.x) : 0.0f;
	float fRectangleMaximumX = (fSidePivotSign > 0.0f) ? rInputOutput.DisplaySize.x : (vAnchor.x + rState.vLastSize.x);

	ImVec2 vMouse = rInputOutput.MousePos;
	float fDistance = std::max({fRectangleMinimumX - vMouse.x, 0.0f, vMouse.x - fRectangleMaximumX});

	return 1.0f - std::clamp(fDistance / (kfActivationDistancePixels * engine::UiScale()), 0.0f, 1.0f);
}

float UpdateSlideAndGetEdgeX(SlidePanelState& rState, ImVec2 vAnchor, float fSidePivotSign, float fTarget)
{
	const ImGuiIO& rIo = ImGui::GetIO();

	// Caller must set SetNextWindowPos pivot so the returned x IS the panel's off-screen edge:
	//   right panel (fSidePivotSign > 0): pivot (0.0, 0) — returned x is the left edge
	//   left  panel (fSidePivotSign < 0): pivot (1.0, 0) — returned x is the right edge
	// At openness=0 the off-screen edge is fixed at exactly 1 pixel beyond the screen boundary,
	// width-independent — keeps the panel fully offscreen regardless of its measured width.
	float fOffscreenX = (fSidePivotSign > 0.0f) ? rIo.DisplaySize.x + 1.0f : -1.0f;

	if (rState.vLastSize.x <= 0.0f)
	{
		return fOffscreenX;
	}

	// rIo.DeltaTime is uncapped wall-clock time; a long UI hitch pushes the interpolant past 1 and overshoots.
	rState.fOpenness += (fTarget - rState.fOpenness) * std::min(common::ExponentialInterpolant(kfSlideRate, rIo.DeltaTime), 1.0f);

	// At openness=1 the on-screen anchor edge sits at vAnchor.x (offset by size to flip pivot side).
	float fOnscreenX = (fSidePivotSign > 0.0f) ? (vAnchor.x - rState.vLastSize.x) : (vAnchor.x + rState.vLastSize.x);
	return std::lerp(fOffscreenX, fOnscreenX, rState.fOpenness);
}

ScopedMenuFont::ScopedMenuFont(float fScale)
{
	// ImGui writes each pushed size back into ImGuiStyle::FontSizeBase, so scaling that would compound under nesting.
	ImGui::PushFont(nullptr, ImGui::GetFont()->LegacySize * fScale);
}

ScopedMenuFont::~ScopedMenuFont()
{
	ImGui::PopFont();
}

float MenuButtonsWidth(std::initializer_list<std::u32string_view> labels)
{
	// Each AppendUtf8 handle must remain alive through its CalcTextSize call.
	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	float fWidth = 0.0f;
	for (std::u32string_view u32Label : labels)
	{
		fWidth = std::max(fWidth, ImGui::CalcTextSize(AppendUtf8(rWorkbuffer, u32Label).mpData).x);
	}
	return fWidth + ImGui::GetStyle().FramePadding.x * 4.0f;
}

void MenuHeading(std::string_view label)
{
	{
		ScopedMenuFont headingFont(kfMenuUiScale * kfMainMenuHeadingScale);
		ImGui::TextUnformatted(label.data(), label.data() + label.size());
	}
	ImGui::Dummy(ImVec2(0.0f, kfHeadingGapPixels * engine::UiScale()));
}

void DrawFullScreenDim()
{
	ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize, ChromeColor(kpMenuChromes[static_cast<size_t>(engine::GetUiTheme())].f4BackdropDim));
}

void DrawPanelAccents(ImDrawList* pDrawList, const ImVec2& rvMinimum, const ImVec2& rvMaximum)
{
	const MenuChrome& rChrome = kpMenuChromes[static_cast<size_t>(engine::GetUiTheme())];
	float fUiScale = engine::UiScale();
	float fPanelRounding = kfPanelRounding * fUiScale;
	pDrawList->AddRect(rvMinimum, rvMaximum, ChromeColor(rChrome.f4PanelBorder), fPanelRounding, kfPanelBorderThickness * fUiScale);
	pDrawList->AddRectFilled(ImVec2(rvMinimum.x + fPanelRounding, rvMinimum.y), ImVec2(rvMaximum.x - fPanelRounding, rvMinimum.y + kfAccentStripThickness * fUiScale), ChromeColor(rChrome.f4Accent));
}

bool MenuButton(const char* pcLabel, const ImVec2& rvSize, float& rfHoverAnimation, bool bSelected)
{
	float fUiScale = engine::UiScale();
	float fButtonRounding = kfButtonRounding * fUiScale;
	float fButtonAccentBarWidth = kfButtonAccentBarWidth * fUiScale;

	const char* pcDisplayEnd = std::strstr(pcLabel, "##");
	ImVec2 textSize = ImGui::CalcTextSize(pcLabel, pcDisplayEnd);
	const ImGuiStyle& rStyle = ImGui::GetStyle();
	ImVec2 vButtonSize(rvSize.x > 0.0f ? rvSize.x : textSize.x + rStyle.FramePadding.x * 2.0f, rvSize.y > 0.0f ? rvSize.y : textSize.y + rStyle.FramePadding.y * 2.0f);

	// EnableNav: InvisibleButton defaults to ImGuiItemFlags_NoNav, which would skip keyboard/gamepad navigation
	bool bPressed = ImGui::InvisibleButton(pcLabel, vButtonSize, ImGuiButtonFlags_EnableNav);
	UpdateItemHoverAnimation(rfHoverAnimation);

	const MenuChrome& rChrome = kpMenuChromes[static_cast<size_t>(engine::GetUiTheme())];
	ImVec2 vMinimum = ImGui::GetItemRectMin();
	ImVec2 vMaximum = ImGui::GetItemRectMax();
	ImDrawList* pDrawList = ImGui::GetWindowDrawList();

	ImVec4 f4Fill = InterpolateColor(rChrome.f4ButtonFill, rChrome.f4ButtonHover, bSelected ? 1.0f : rfHoverAnimation);
	if (ImGui::IsItemActive())
	{
		f4Fill = rChrome.f4ButtonActive;
	}
	pDrawList->AddRectFilled(vMinimum, vMaximum, ChromeColor(f4Fill), fButtonRounding);
	pDrawList->AddRect(vMinimum, vMaximum, ChromeColor(InterpolateColor(rChrome.f4PanelBorder, rChrome.f4Accent, bSelected ? 1.0f : rfHoverAnimation)), fButtonRounding);

	// Left accent bar grows from the vertical center with hover/selection
	float fBarIntensity = bSelected ? 1.0f : rfHoverAnimation;
	if (fBarIntensity > 0.01f)
	{
		float fCenterY = (vMinimum.y + vMaximum.y) * 0.5f;
		float fHalfHeight = ((vMaximum.y - vMinimum.y) * 0.5f - fButtonRounding * 0.5f) * fBarIntensity;
		pDrawList->AddRectFilled(ImVec2(vMinimum.x, fCenterY - fHalfHeight), ImVec2(vMinimum.x + fButtonAccentBarWidth, fCenterY + fHalfHeight), ChromeColor(rChrome.f4Accent, fBarIntensity));
	}

	ImVec2 vTextPosition((vMinimum.x + vMaximum.x - textSize.x) * 0.5f, (vMinimum.y + vMaximum.y - textSize.y) * 0.5f);
	pDrawList->AddText(vTextPosition, ImGui::GetColorU32(ImGuiCol_Text), pcLabel, pcDisplayEnd);

	return bPressed;
}

} // namespace engine

#endif // BT_CLIENT
