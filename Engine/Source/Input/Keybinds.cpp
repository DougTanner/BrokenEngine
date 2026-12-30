#include "Input/Keybinds.h"

#if defined(BT_CLIENT)

#include "Ui/LocalizationBase.h"

namespace engine
{

struct EngineKeyActionDescriptor
{
	const char* pcId = nullptr;
	StandardString eLabel = StandardString::kCount;
};

constexpr EngineKeyActionDescriptor kpEngineKeyActionDescriptors[static_cast<size_t>(KeyAction::kCount)]
{
	{.pcId = "KeybindOpenChat",       .eLabel = StandardString::kStringOpenChat},
	{.pcId = "KeybindToggleObserver", .eLabel = StandardString::kStringToggleObserver},
	{.pcId = "KeybindMap",            .eLabel = StandardString::kStringToggleMap},
	{.pcId = "KeybindCameraForward",  .eLabel = StandardString::kStringCameraForward},
	{.pcId = "KeybindCameraBack",     .eLabel = StandardString::kStringCameraBack},
	{.pcId = "KeybindCameraLeft",     .eLabel = StandardString::kStringCameraLeft},
	{.pcId = "KeybindCameraRight",    .eLabel = StandardString::kStringCameraRight},
};

static std::string_view CopyKeyNameToBuffer(std::string_view text, std::span<char> buffer)
{
	int64_t iCopyLength = std::min(static_cast<int64_t>(text.size()), static_cast<int64_t>(buffer.size()) - 1);
	std::copy_n(text.data(), iCopyLength, buffer.data());
	buffer[static_cast<size_t>(iCopyLength)] = '\0';
	return std::string_view(buffer.data(), static_cast<size_t>(iCopyLength));
}

static std::string_view EncodeKeyNameToBuffer(std::u32string_view text, std::span<char> buffer)
{
	int64_t iWrite = 0;
	int64_t iLimit = static_cast<int64_t>(buffer.size()) - 1;
	for (char32_t cCodePoint : text)
	{
		char pcEncoded[5] {};
		int64_t iByteCount = ImTextCharToUtf8(pcEncoded, static_cast<unsigned int>(cCodePoint));
		if (iWrite + iByteCount > iLimit)
		{
			break;
		}
		std::copy_n(pcEncoded, iByteCount, buffer.data() + iWrite);
		iWrite += iByteCount;
	}

	buffer[static_cast<size_t>(iWrite)] = '\0';
	return std::string_view(buffer.data(), static_cast<size_t>(iWrite));
}

bool IsBindableKey(VirtualKey key)
{
	if (!key.IsBound() || !key.IsValid())
	{
		return false;
	}

	uint8_t uiCode = key.uiCode;
	if ((uiCode >= 'A' && uiCode <= 'Z') || (uiCode >= '0' && uiCode <= '9') || (uiCode >= VK_F1 && uiCode <= VK_F24)
	 || (uiCode >= VK_NUMPAD0 && uiCode <= VK_NUMPAD9) || (uiCode >= VK_OEM_1 && uiCode <= VK_OEM_3)
	 || (uiCode >= VK_OEM_4 && uiCode <= VK_OEM_8))
	{
		return true;
	}

	switch (uiCode)
	{
		case VK_TAB:
		case VK_RETURN:
		case VK_SHIFT:
		case VK_CONTROL:
		case VK_CAPITAL:
		case VK_SPACE:
		case VK_PRIOR:
		case VK_NEXT:
		case VK_END:
		case VK_HOME:
		case VK_INSERT:
		case VK_MULTIPLY:
		case VK_ADD:
		case VK_SUBTRACT:
		case VK_DECIMAL:
		case VK_DIVIDE:
		case VK_OEM_102:
			return true;

		default:
			return false;
	}
}

std::string_view FormatVirtualKeyName(VirtualKey key, std::span<char> buffer)
{
	if (buffer.size() <= 1)
	{
		if (buffer.size() == 1)
		{
			buffer[0] = '\0';
		}
		return {};
	}

	if (!key.IsBound())
	{
		return EncodeKeyNameToBuffer(TranslatedString(StandardString::kStringUnbound), buffer);
	}

	uint8_t uiCode = key.uiCode;
	if ((uiCode >= 'A' && uiCode <= 'Z') || (uiCode >= '0' && uiCode <= '9'))
	{
		char pcSingle[2] {static_cast<char>(uiCode), '\0'};
		return CopyKeyNameToBuffer(std::string_view(pcSingle, 1), buffer);
	}

	if (uiCode >= VK_F1 && uiCode <= VK_F24)
	{
		int64_t iLength = std::snprintf(buffer.data(), buffer.size(), "F%d", static_cast<int>(uiCode - VK_F1 + 1));
		int64_t iClamped = std::clamp(iLength, 0i64, static_cast<int64_t>(buffer.size()) - 1);
		return std::string_view(buffer.data(), static_cast<size_t>(iClamped));
	}

	if (uiCode >= VK_NUMPAD0 && uiCode <= VK_NUMPAD9)
	{
		int64_t iLength = std::snprintf(buffer.data(), buffer.size(), "NUM %d", static_cast<int>(uiCode - VK_NUMPAD0));
		int64_t iClamped = std::clamp(iLength, 0i64, static_cast<int64_t>(buffer.size()) - 1);
		return std::string_view(buffer.data(), static_cast<size_t>(iClamped));
	}

	switch (uiCode)
	{
		case VK_TAB:      return CopyKeyNameToBuffer("TAB", buffer);
		case VK_RETURN:   return CopyKeyNameToBuffer("ENTER", buffer);
		case VK_SHIFT:    return CopyKeyNameToBuffer("SHIFT", buffer);
		case VK_CONTROL:  return CopyKeyNameToBuffer("CTRL", buffer);
		case VK_CAPITAL:  return CopyKeyNameToBuffer("CAPS LOCK", buffer);
		case VK_SPACE:    return CopyKeyNameToBuffer("SPACE", buffer);
		case VK_PRIOR:    return CopyKeyNameToBuffer("PAGE UP", buffer);
		case VK_NEXT:     return CopyKeyNameToBuffer("PAGE DOWN", buffer);
		case VK_END:      return CopyKeyNameToBuffer("END", buffer);
		case VK_HOME:     return CopyKeyNameToBuffer("HOME", buffer);
		case VK_INSERT:   return CopyKeyNameToBuffer("INSERT", buffer);
		case VK_MULTIPLY: return CopyKeyNameToBuffer("NUM *", buffer);
		case VK_ADD:      return CopyKeyNameToBuffer("NUM +", buffer);
		case VK_SUBTRACT: return CopyKeyNameToBuffer("NUM -", buffer);
		case VK_DECIMAL:  return CopyKeyNameToBuffer("NUM .", buffer);
		case VK_DIVIDE:   return CopyKeyNameToBuffer("NUM /", buffer);
		default:          break;
	}

	// The cast keeps the low 16 bits, dropping the top bit MapVirtualKeyW sets to mark a dead key.
	char32_t cCharacter = std::towupper(static_cast<wint_t>(MapVirtualKeyW(uiCode, MAPVK_VK_TO_CHAR)));
	if (cCharacter == U'#')
	{
		return CopyKeyNameToBuffer("HASH", buffer);
	}

	// The font check also rejects 0, the result for a key with no character.
	if (ImGui::GetFont()->IsGlyphInFont(static_cast<ImWchar>(cCharacter)))
	{
		return EncodeKeyNameToBuffer(std::u32string_view(&cCharacter, 1), buffer);
	}

	int64_t iLength = std::snprintf(buffer.data(), buffer.size(), "KEY 0x%02X", static_cast<unsigned int>(uiCode));
	int64_t iClamped = std::clamp(iLength, 0i64, static_cast<int64_t>(buffer.size()) - 1);
	return std::string_view(buffer.data(), static_cast<size_t>(iClamped));
}

struct BindableGamepadButtonDescriptor
{
	GamepadButtons eButton {};
	std::string_view label {};
};

// DirectXTK aliases IsStartPressed() and IsMenuPressed() onto XINPUT_GAMEPAD_START, so both stay reserved
// alongside kGamepadButtonB (menu back/cancel).
constexpr BindableGamepadButtonDescriptor kpBindableGamepadButtons[]
{
	{.eButton = GamepadButtons::kGamepadButtonA,       .label = "A"},
	{.eButton = GamepadButtons::kGamepadButtonX,       .label = "X"},
	{.eButton = GamepadButtons::kGamepadButtonY,       .label = "Y"},
	{.eButton = GamepadButtons::kGamepadLeftShoulder,  .label = "LB"},
	{.eButton = GamepadButtons::kGamepadRightShoulder, .label = "RB"},
};

bool IsBindableGamepadButton(GamepadButtons eButton)
{
	for (const BindableGamepadButtonDescriptor& rDescriptor : kpBindableGamepadButtons)
	{
		if (rDescriptor.eButton == eButton)
		{
			return true;
		}
	}
	return false;
}

std::string_view FormatGamepadButtonName(GamepadButtons eButton, std::span<char> buffer)
{
	if (eButton == GamepadButtons {})
	{
		return EncodeKeyNameToBuffer(TranslatedString(StandardString::kStringUnbound), buffer);
	}

	for (const BindableGamepadButtonDescriptor& rDescriptor : kpBindableGamepadButtons)
	{
		if (rDescriptor.eButton == eButton)
		{
			return CopyKeyNameToBuffer(rDescriptor.label, buffer);
		}
	}

	ASSERT(false);
	std::unreachable();
}

std::span<const KeyAction> VisibleEngineKeyActions()
{
	static constexpr KeyAction kpActions[]
	{
		KeyAction::kOpenChat,
		KeyAction::kToggleObserver,
		KeyAction::kToggleMap,
		KeyAction::kCameraMoveForward,
		KeyAction::kCameraMoveBack,
		KeyAction::kCameraMoveLeft,
		KeyAction::kCameraMoveRight,
	};
	static_assert(std::size(kpActions) == static_cast<size_t>(KeyAction::kCount));

	if constexpr (kbFreeCamera)
	{
		return kpActions;
	}
	else
	{
		return std::span<const KeyAction>(kpActions, static_cast<size_t>(KeyAction::kCameraMoveForward));
	}
}

KeybindRowInfo DescribeKeybind(KeyAction eAction)
{
	const EngineKeyActionDescriptor& rDescriptor = kpEngineKeyActionDescriptors[static_cast<size_t>(eAction)];
	return KeybindRowInfo
	{
		.iActionIndex = static_cast<int64_t>(eAction),
		.pcId = rDescriptor.pcId,
		.label = TranslatedString(rDescriptor.eLabel),
	};
}

} // namespace engine

#endif // BT_CLIENT
