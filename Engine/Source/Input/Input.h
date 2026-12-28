#pragma once

#if defined(BT_CLIENT)

#include "Input/Keybinds.h"
#include "Input/RawInputManager.h"

namespace engine
{

// MenuInputFlags carries fixed and debug inputs. Query remappable actions such as chat through
// InputPoll::Pressed(KeyAction).
enum class MenuInputFlags : uint64_t
{
	kPauseMenu            = 0x00000001,
	kMouseIsDown          = 0x00000004,
	kMouseClick           = 0x00000008,
	kGamepadButton        = 0x00000010,
	kQuit                 = 0x00000020,
	kToggleProfileText    = 0x00000040,
	kTogglePauseFrame     = 0x00000080,
	kQuicksave            = 0x00000200,
	kQuickload            = 0x00000400,
	kSaveReplay           = 0x00000800,
	kLoadReplay           = 0x00001000,
	kSlowTime             = 0x00002000,
	kSpeedUpTime          = 0x00004000,
	kSingleStep           = 0x00008000,
	kMenuTweaks           = 0x00020000,
	kMenuDebugTexture     = 0x00200000,
	kDebugTextureNext     = 0x00400000,
	kDebugTexturePrevious = 0x00800000,
	kToggleDebugRender    = 0x01000000,
};
using MenuInputFlags_t = common::Flags<MenuInputFlags>;

struct MenuInput
{
	bool bGamepad = false;
	MenuInputFlags_t flags {};
	XMFLOAT2 f2Mouse {};
	XMFLOAT2 f2Gamepad {};
};

// Scoped RAII display-frame poll guard. Construction publishes the RawInput
// snapshot, resolves active keybind capture (if any), and fills MenuInput and
// gpCamera->mCameraInput through this single owning guard; destruction advances
// Input::mPreviousRawInput after all consumers (including early-return paths
// and game::ProcessGameMenuInput).
class [[nodiscard]] InputPoll
{
public:

	InputPoll(bool bLostFocus, bool bMenuVisible, MenuInput& rMenuInput);
	~InputPoll();

	InputPoll(const InputPoll&) = delete;
	InputPoll& operator=(const InputPoll&) = delete;

	// Game action enums supply KeybindsFor via ADL. Queries return false for unbound slots and during
	// capture; keyboard queries respect UI keyboard ownership (except VK_TAB in Pressed), and gamepad
	// action queries return false while menus are visible.
	template <typename ACTION_ENUM>
	bool Pressed(ACTION_ENUM eAction) const
	{
		ActionBindings bindings = KeybindsFor(eAction);
		for (VirtualKey key : bindings.pKeys)
		{
			if (PressedKey(key))
			{
				return true;
			}
		}
		return PressedGamepad(bindings.eGamepadButton);
	}

	template <typename ACTION_ENUM>
	bool Held(ACTION_ENUM eAction) const
	{
		ActionBindings bindings = KeybindsFor(eAction);
		for (VirtualKey key : bindings.pKeys)
		{
			if (HeldKey(key))
			{
				return true;
			}
		}
		return HeldGamepad(bindings.eGamepadButton);
	}

	// Combines the four configured free-camera KeyAction directions using
	// kfFreeCameraAxis. Returns {0, 0} while UI owns keyboard or capture runs.
	XMFLOAT2 MoveAxis() const;

	// Low-level key/device queries for fixed and debug shortcuts; keyboard
	// queries are automatically suppressed while keybind capture is active.
	bool PressedKey(VirtualKey key) const;
	bool HeldKey(VirtualKey key) const;
	bool PressedGamepad(GamepadButtons eButton) const;
	bool HeldGamepad(GamepadButtons eButton) const;
	bool KeyboardPressed(int64_t iKey) const;
	// Engine function-key shortcuts: the key went down with Ctrl held and Alt up.
	bool ControlKeyPressed(int64_t iKey) const;
	bool MousePressed(MouseButtons eButton) const;
	bool GamepadPressed(GamepadButtons eButton) const;

private:

	friend class Input;

	// True for a function key that went down while Ctrl or Alt was held. PressedKey and HeldKey then report nothing until it
	// is released, so Ctrl+function-key shortcuts and Alt+F4 never also trigger a bound function key.
	bool IsModifiedFunctionKey(VirtualKey key) const;

	static constexpr uint8_t kuiFlagUserInterfaceOwnsKeyboard = 1ui32 << 0;
	static constexpr uint8_t kuiFlagCaptureSuppressed         = 1ui32 << 1;
	static constexpr uint8_t kuiFlagMenuVisible               = 1ui32 << 2;

	const RawInput& mrCurrent;
	const RawInput& mrPrevious;
	uint8_t muiPollFlags = 0;
};

class Input : public common::Singleton<Input>
{
public:

	Input();

	// Loads Keybinds.bin at startup into the unified engine/game table; a missing or invalid file leaves defaults.
	void LoadAllKeybinds();
	void SaveAllKeybinds();

	void BeginKeybindCapture(KeybindSlot slot);
	void CancelKeybindCapture();
	bool IsCapturingKeybind() const;
	bool IsCapturingKeybind(KeybindSlot slot) const;

	// Unbinds any previous owner of the same device type across the unified table, then assigns the new binding.
	void RebindSlot(KeybindSlot slot, VirtualKey key);
	void RebindSlot(KeybindSlot slot, GamepadButtons eButton);

	// Cancels active capture and resets all engine and game keybinds to defaults.
	void ResetAllKeybinds();

	// Keeps opening keys' WM_KEYDOWN and WM_SYSKEYDOWN repeats out of chat until individual release or focus loss.
	VirtualKey mpSuppressedChatOpenKeys[kiKeyboardSlotsPerAction] {};

private:

	friend class InputPoll;

	enum class InputStateFlags : uint8_t
	{
		kScrollWheelInitialized = 1 << 0,
		kGamepadMode            = 1 << 1,
		kCapturingKeybind       = 1 << 2,
	};

	void BeginPoll(bool bLostFocus, bool bMenuVisible, MenuInput& rMenuInput, InputPoll& rInputPoll);
	void EndPoll();

	RawInput mPreviousRawInput {};
	KeybindSlot mCaptureSlot {};
	common::Flags<GamepadButtons> mSuppressedNavigationGamepadButtons {};
	common::Flags<InputStateFlags> mStateFlags {};
};

inline Input* gpInput = nullptr;

} // namespace engine

#endif // BT_CLIENT
