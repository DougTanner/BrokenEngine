#pragma once

#if defined(BT_CLIENT)

namespace engine
{

inline constexpr int64_t kiKeyboardKeyCount = 0xFF;

enum class MouseButtons : uint32_t
{
	kMouseButtonLeft     = 1ui32 << 0,
	kMouseButtonMiddle   = 1ui32 << 1,
	kMouseButtonRight    = 1ui32 << 2,
	kMouseButtonExtraOne = 1ui32 << 3,
	kMouseButtonExtraTwo = 1ui32 << 4,
};

enum class GamepadButtons : uint8_t
{
	kGamepadButtonA       = 1ui8 << 0,
	kGamepadButtonB       = 1ui8 << 1,
	kGamepadButtonX       = 1ui8 << 2,
	kGamepadButtonY       = 1ui8 << 3,

	kGamepadLeftShoulder  = 1ui8 << 4,
	kGamepadRightShoulder = 1ui8 << 5,

	kGamepadStart         = 1ui8 << 6,
	kGamepadMenu          = 1ui8 << 7,
};

enum class KeyModifiers : uint8_t
{
	kControl = 1ui8 << 0,
	kAlt     = 1ui8 << 1,
};

inline common::Flags<KeyModifiers> HeldKeyModifiers(const bool (&rpbKeys)[kiKeyboardKeyCount])
{
	common::Flags<KeyModifiers> modifiers {};
	modifiers.Set(KeyModifiers::kControl, rpbKeys[VK_CONTROL]);
	modifiers.Set(KeyModifiers::kAlt, rpbKeys[VK_MENU]);
	return modifiers;
}

struct RawInput
{
	bool pbKeyboardKeys[kiKeyboardKeyCount] {};
	// Modifiers held when each key went down; meaningful only while that key is down.
	common::Flags<KeyModifiers> pModifiersAtPress[kiKeyboardKeyCount] {};

	common::Flags<MouseButtons> mouseButtons {};
	XMFLOAT2 f2MousePosition {};
	int64_t iScrollWheelValue = 0;

	common::Flags<GamepadButtons> gamepadButtons {};
	XMFLOAT2 f2LeftThumbstick {};
	XMFLOAT2 f2RightThumbstick {};
	XMFLOAT2 f2DirectionalPad {};
};

class RawInputManager : public common::Singleton<RawInputManager>
{
public:

	RawInputManager();

	void HandleRawInput(LPARAM iMessageParameter);
	void UpdateFocus(bool bHasFocus, HWND hwnd);
	bool SetVibration(float fLeftMotor, float fRightMotor);
	bool IsGamePadConnected() const
	{
		return mStateFlags & RawInputStateFlags::kGamePadConnected;
	}

	void Update(bool bLostFocus);

	RawInput mRawInput {};

private:

	enum class RawInputStateFlags : uint8_t
	{
		kGamePadConnected = 1 << 0,
		kHasFocus         = 1 << 1,
	};

	void TrapCursor(bool bTrap);

	HWND mHwnd = nullptr;

	bool mpbKeyboardKeysDown[kiKeyboardKeyCount] {};
	common::Flags<KeyModifiers> mpModifiersAtPress[kiKeyboardKeyCount] {};
	Mouse mMouse;

	std::unique_ptr<GamePad> mpGamePad;
	common::Flags<RawInputStateFlags> mStateFlags;
};

inline RawInputManager* gpRawInputManager = nullptr;

} // namespace engine

#endif // BT_CLIENT
