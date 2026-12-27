#pragma once

#if defined(BT_CLIENT)

#include "Input/Keybinds.h"

namespace game
{

// Keybinds.bin stores bindings by position in this enum; reordering or replacing values requires an engine::KeybindsFile::kiVersion bump.
enum class GameKeyAction : uint8_t
{
	kToggleMap,

	kCount,
};

inline constexpr int64_t kiGameKeyActionBase = static_cast<int64_t>(engine::KeyAction::kCount);

inline constexpr engine::ActionBindings kpDefaultGameKeybinds[static_cast<size_t>(GameKeyAction::kCount)]
{
	{.pKeys = {engine::VirtualKey::FromWin32(VK_TAB), engine::VirtualKey::Unbound()}, .eGamepadButton = {}}, // kToggleMap
};

// ADL customization point for engine::InputPoll::Pressed / Held.
inline engine::ActionBindings KeybindsFor(GameKeyAction eAction)
{
	return engine::KeybindsAt(kiGameKeyActionBase + static_cast<int64_t>(eAction));
}

// UI enumeration for KeybindsScreen's flat list.
inline std::span<const GameKeyAction> VisibleGameKeyActions()
{
	static constexpr GameKeyAction kpActions[]
	{
		GameKeyAction::kToggleMap,
	};
	static_assert(std::size(kpActions) == static_cast<size_t>(GameKeyAction::kCount));
	return kpActions;
}

inline engine::KeybindRowInfo DescribeKeybind(GameKeyAction eAction)
{
	return engine::KeybindRowInfo
	{
		.iActionIndex = kiGameKeyActionBase + static_cast<int64_t>(eAction),
		.pcId = "KeybindToggleMap",
		.label = U"TOGGLE MAP",
	};
}

} // namespace game

#endif // BT_CLIENT
