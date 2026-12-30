#pragma once

#if defined(BT_CLIENT)

#include "Input/Keybinds.h"

namespace game
{

// Keybinds.bin stores bindings by position in this enum; reordering or replacing values requires an engine::KeybindsFile::kiVersion bump.
enum class GameKeyAction : uint8_t
{
	kCount,
};

// std::array because a C array cannot have zero elements.
inline constexpr std::array<engine::ActionBindings, static_cast<size_t>(GameKeyAction::kCount)> kpDefaultGameKeybinds {};

// UI enumeration for KeybindsScreen's flat list.
inline std::span<const GameKeyAction> VisibleGameKeyActions()
{
	return {};
}

inline engine::KeybindRowInfo DescribeKeybind([[maybe_unused]] GameKeyAction eAction)
{
	return {};
}

} // namespace game

#endif // BT_CLIENT
