#pragma once

#if defined(BT_CLIENT)

#include "Input/RawInputManager.h"

namespace engine
{

// Zero means unbound. Nonzero codes below kiKeyboardKeyCount are Win32 virtual-key codes.
struct VirtualKey
{
	uint8_t uiCode = 0;

	constexpr bool IsBound() const
	{
		return uiCode != 0;
	}

	constexpr bool IsValid() const
	{
		return uiCode < static_cast<uint8_t>(kiKeyboardKeyCount);
	}

	constexpr bool operator==(const VirtualKey&) const = default;

	static constexpr VirtualKey Unbound()
	{
		return VirtualKey {};
	}

	static constexpr VirtualKey FromWin32(int64_t iVirtualKey)
	{
		return VirtualKey {.uiCode = static_cast<uint8_t>(iVirtualKey)};
	}
};
static_assert(sizeof(VirtualKey) == 1 && std::is_trivially_copyable_v<VirtualKey> && std::is_standard_layout_v<VirtualKey>, "VirtualKey must remain a 1-byte trivially copyable standard-layout wrapper");

inline constexpr int64_t kiKeyboardSlotsPerAction = 2;
inline constexpr int64_t kiSlotsPerAction = kiKeyboardSlotsPerAction + 1;

// Primary keyboard, secondary keyboard, and gamepad button bindings for one action.
struct ActionBindings
{
	VirtualKey pKeys[kiKeyboardSlotsPerAction] {};
	GamepadButtons eGamepadButton {};
};
static_assert(sizeof(ActionBindings) == 3, "ActionBindings must remain a 3-byte POD");
static_assert(std::is_trivially_copyable_v<ActionBindings>, "ActionBindings must stay trivially copyable");
static_assert(std::is_standard_layout_v<ActionBindings>, "ActionBindings must stay standard-layout");
static_assert(BT_OFFSETOF(ActionBindings, pKeys) == 0, "ActionBindings::pKeys offset changed");
static_assert(BT_OFFSETOF(ActionBindings, eGamepadButton) == 2, "ActionBindings::eGamepadButton offset changed");

// Engine-owned player-facing remappable actions only.
// Fixed inputs (Esc menu-back/cancel, Alt+F4 quit, arrow keys for Observer pan, Ctrl+function-key
// shortcuts) and debug/profiling/debug-render shortcuts stay outside this enum.
// Keybinds.bin stores bindings by position in this enum; reordering or replacing values requires a KeybindsFile::kiVersion bump.
enum class KeyAction : uint8_t
{
	kOpenChat,
	kToggleObserver,
	kToggleMap,
	kCameraMoveForward,
	kCameraMoveBack,
	kCameraMoveLeft,
	kCameraMoveRight,

	kCount,
};

enum class KeybindSlotKind : uint8_t
{
	kPrimaryKeyboard,
	kSecondaryKeyboard,
	kGamepad,
};

// Identifies one remappable slot in the unified action table
// ([0, KeyAction::kCount) for engine actions, [KeyAction::kCount, ...) for game actions).
struct KeybindSlot
{
	int64_t iActionIndex = 0;
	KeybindSlotKind eKind = KeybindSlotKind::kPrimaryKeyboard;

	constexpr bool operator==(const KeybindSlot&) const = default;
};

// Non-owning view used by KeybindsScreen to render engine and game binds in one
// uniform flat list without section headers.
struct KeybindRowInfo
{
	int64_t iActionIndex = 0;
	const char* pcId = nullptr;       // Stable ASCII prefix for ImGui/harness "##<id>_<slot>"
	std::u32string_view label {};     // Localized uppercase display label
};

// Single source of truth for bindable keyboard keys (shared by live capture and
// binary file validation). Rejects unbound (0), mouse VKs, VK_ESCAPE, VK_BACK,
// VK_DELETE, VK_MENU, arrow keys (fixed Observer pan), system keys, and
// out-of-range codes; VK_F4 remains allowed in all builds.
bool IsBindableKey(VirtualKey key);

// Single source of truth for bindable gamepad buttons (shared by live capture and
// binary file validation). Accepts single-bit A, X, Y, LB, RB; rejects 0, multi-bit
// masks, kGamepadButtonB, kGamepadStart, and kGamepadMenu.
bool IsBindableGamepadButton(GamepadButtons eButton);

// Debug-only kbFreeCamera movement actions stay keyboard-only; all other engine and game actions allow gamepad binding.
constexpr bool IsGamepadBindableAction(int64_t iActionIndex)
{
	return iActionIndex < static_cast<int64_t>(KeyAction::kCameraMoveForward)
	    || iActionIndex > static_cast<int64_t>(KeyAction::kCameraMoveRight);
}

// Formats a key's or gamepad button's player-facing uppercase name ("UNBOUND", "TAB", "F1", "W", "A", "LB", ...)
// into caller-supplied buffer with zero heap allocation. FormatVirtualKeyName checks the current ImGui font, so it
// needs an open ImGui frame.
std::string_view FormatVirtualKeyName(VirtualKey key, std::span<char> buffer);
std::string_view FormatGamepadButtonName(GamepadButtons eButton, std::span<char> buffer);

// Unified table lookup defined in Input.cpp. InputPoll::Pressed and Held resolve KeybindsFor via ADL.
ActionBindings KeybindsAt(int64_t iActionIndex);

inline ActionBindings KeybindsFor(KeyAction eAction)
{
	return KeybindsAt(static_cast<int64_t>(eAction));
}

// UI enumeration (omits kCameraMove* when !kbFreeCamera).
std::span<const KeyAction> VisibleEngineKeyActions();
KeybindRowInfo DescribeKeybind(KeyAction eAction);

} // namespace engine

#endif // BT_CLIENT
