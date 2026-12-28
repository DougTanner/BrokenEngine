#include "Input.h"

#if defined(BT_CLIENT)

#include "Ui/MiscWrappersBase.h"

#include "Input/GameKeybinds.h"
#include "Game.h"

namespace engine
{

using enum MenuInputFlags;

constexpr float kfGamepadThreshold = 0.1f;

constexpr int64_t kiEngineKeyActionCount = static_cast<int64_t>(KeyAction::kCount);
constexpr int64_t kiGameKeyActionCount = static_cast<int64_t>(game::GameKeyAction::kCount);
constexpr int64_t kiTotalKeyActionCount = kiEngineKeyActionCount + kiGameKeyActionCount;

struct KeybindsFile
{
	static constexpr int64_t kiVersion = 2;

	ActionBindings pBindings[kiTotalKeyActionCount] {};
};
static_assert(std::is_trivially_copyable_v<KeybindsFile>, "KeybindsFile must stay trivially copyable — WriteVersionedFile stamps sizeof");
static_assert(std::is_standard_layout_v<KeybindsFile>, "KeybindsFile must stay standard-layout — BT_OFFSETOF below is only well-defined for standard-layout types");
static_assert(BT_OFFSETOF(KeybindsFile, pBindings) == 0, "KeybindsFile::pBindings offset changed");
static_assert(sizeof(KeybindsFile) == static_cast<size_t>(kiTotalKeyActionCount) * sizeof(ActionBindings), "KeybindsFile::kiVersion must be bumped with this layout");

constexpr char kpcKeybindsPath[] = "Keybinds.bin";

constexpr ActionBindings kpDefaultEngineKeybinds[kiEngineKeyActionCount]
{
	{.pKeys = {VirtualKey::FromWin32(VK_RETURN), VirtualKey::Unbound()}, .eGamepadButton = {}}, // kOpenChat
	{.pKeys = {VirtualKey::FromWin32(VK_OEM_3),  VirtualKey::Unbound()}, .eGamepadButton = {}}, // kToggleObserver
	{.pKeys = {VirtualKey::FromWin32('W'),       VirtualKey::Unbound()}, .eGamepadButton = {}}, // kCameraMoveForward
	{.pKeys = {VirtualKey::FromWin32('S'),       VirtualKey::Unbound()}, .eGamepadButton = {}}, // kCameraMoveBack
	{.pKeys = {VirtualKey::FromWin32('A'),       VirtualKey::Unbound()}, .eGamepadButton = {}}, // kCameraMoveLeft
	{.pKeys = {VirtualKey::FromWin32('D'),       VirtualKey::Unbound()}, .eGamepadButton = {}}, // kCameraMoveRight
};

static constexpr std::array<ActionBindings, kiTotalKeyActionCount> BuildDefaultKeybinds()
{
	std::array<ActionBindings, kiTotalKeyActionCount> defaults {};
	for (int64_t i = 0; i < kiEngineKeyActionCount; ++i)
	{
		defaults[static_cast<size_t>(i)] = kpDefaultEngineKeybinds[i];
	}
	std::copy_n(std::begin(game::kpDefaultGameKeybinds), kiGameKeyActionCount, defaults.begin() + kiEngineKeyActionCount);
	return defaults;
}

static std::array<ActionBindings, kiTotalKeyActionCount> sKeybinds = BuildDefaultKeybinds();

ActionBindings KeybindsAt(int64_t iActionIndex)
{
	return sKeybinds[static_cast<size_t>(iActionIndex)];
}

InputPoll::InputPoll(bool bLostFocus, bool bMenuVisible, MenuInput& rMenuInput)
: mrCurrent(gpRawInputManager->mRawInput)
, mrPrevious(gpInput->mPreviousRawInput)
{
	gpInput->BeginPoll(bLostFocus, bMenuVisible, rMenuInput, *this);
}

InputPoll::~InputPoll()
{
	gpInput->EndPoll();
}

XMFLOAT2 InputPoll::MoveAxis() const
{
	XMFLOAT2 f2Move {};
	static constexpr float kfFreeCameraAxis = 0.5f;
	if (Held(KeyAction::kCameraMoveForward))
	{
		f2Move.y += kfFreeCameraAxis;
	}
	if (Held(KeyAction::kCameraMoveBack))
	{
		f2Move.y -= kfFreeCameraAxis;
	}
	if (Held(KeyAction::kCameraMoveLeft))
	{
		f2Move.x -= kfFreeCameraAxis;
	}
	if (Held(KeyAction::kCameraMoveRight))
	{
		f2Move.x += kfFreeCameraAxis;
	}
	return f2Move;
}

bool InputPoll::IsModifiedFunctionKey(VirtualKey key) const
{
	common::Flags<KeyModifiers> modifiers = mrCurrent.pModifiersAtPress[key.uiCode];
	return key.uiCode >= VK_F1 && key.uiCode <= VK_F24 && ((modifiers & KeyModifiers::kControl) || (modifiers & KeyModifiers::kAlt));
}

bool InputPoll::PressedKey(VirtualKey key) const
{
	if (!key.IsBound())
	{
		return false;
	}

	if (IsModifiedFunctionKey(key))
	{
		return false;
	}

	return KeyboardPressed(static_cast<int64_t>(key.uiCode));
}

bool InputPoll::HeldKey(VirtualKey key) const
{
	if (!key.IsBound())
	{
		return false;
	}

	if (IsModifiedFunctionKey(key))
	{
		return false;
	}
	if ((muiPollFlags & (kuiFlagCaptureSuppressed | kuiFlagUserInterfaceOwnsKeyboard)) != 0)
	{
		return false;
	}

	return mrCurrent.pbKeyboardKeys[key.uiCode];
}

bool InputPoll::PressedGamepad(GamepadButtons eButton) const
{
	if (eButton == GamepadButtons {})
	{
		return false;
	}
	if ((muiPollFlags & (kuiFlagCaptureSuppressed | kuiFlagMenuVisible)) != 0)
	{
		return false;
	}

	return GamepadPressed(eButton);
}

bool InputPoll::HeldGamepad(GamepadButtons eButton) const
{
	if (eButton == GamepadButtons {})
	{
		return false;
	}
	if ((muiPollFlags & (kuiFlagCaptureSuppressed | kuiFlagMenuVisible)) != 0)
	{
		return false;
	}

	return mrCurrent.gamepadButtons & eButton;
}

bool InputPoll::KeyboardPressed(int64_t iKey) const
{
	if ((muiPollFlags & kuiFlagCaptureSuppressed) != 0)
	{
		return false;
	}

	bool bUserInterfaceOwnsKeyboard = (muiPollFlags & kuiFlagUserInterfaceOwnsKeyboard) != 0;
	return (iKey == VK_TAB || !bUserInterfaceOwnsKeyboard) && mrCurrent.pbKeyboardKeys[iKey] && !mrPrevious.pbKeyboardKeys[iKey];
}

bool InputPoll::ControlKeyPressed(int64_t iKey) const
{
	common::Flags<KeyModifiers> modifiers = mrCurrent.pModifiersAtPress[iKey];
	return (modifiers & KeyModifiers::kControl) && !(modifiers & KeyModifiers::kAlt) && KeyboardPressed(iKey);
}

bool InputPoll::MousePressed(MouseButtons eButton) const
{
	return (mrCurrent.mouseButtons & eButton) && !(mrPrevious.mouseButtons & eButton);
}

bool InputPoll::GamepadPressed(GamepadButtons eButton) const
{
	return (mrCurrent.gamepadButtons & eButton) && !(mrPrevious.gamepadButtons & eButton);
}

Input::Input()
: common::Singleton<Input>(gpInput, this)
{
}

void Input::LoadAllKeybinds()
{
	// Heap: file I/O allocates
	ScopedSuppressAllocationTracking suppress;

	std::fstream fileStream = gpFileManager->OpenFile({FileFlags::kRead}, kpcKeybindsPath);
	if (!fileStream.is_open())
	{
		return;
	}

	int64_t iVersion = 0;
	int64_t iSize = 0;
	bool bHeaderValid = ReadAndValidateVersionHeader<KeybindsFile>(fileStream, iVersion, iSize);
	if (!bHeaderValid || !fileStream.good())
	{
		LOG(kLoading, kWarning, "{} rejected: invalid header (version {} size {})", kpcKeybindsPath, iVersion, iSize);
		return;
	}

	KeybindsFile fileData {};
	common::Read(fileStream, fileData);
	if (fileStream.gcount() != static_cast<std::streamsize>(sizeof(KeybindsFile)) || fileStream.fail() || fileStream.peek() != std::char_traits<char>::eof())
	{
		LOG(kLoading, kWarning, "{} rejected: invalid payload size", kpcKeybindsPath);
		return;
	}

	bool pbSeenKeys[kiKeyboardKeyCount] {};
	uint8_t uiSeenGamepadButtons = 0;
	for (int64_t i = 0; i < kiTotalKeyActionCount; ++i)
	{
		const ActionBindings& rBindings = fileData.pBindings[i];
		for (VirtualKey key : rBindings.pKeys)
		{
			if (!key.IsBound())
			{
				continue;
			}
			if (!IsBindableKey(key) || pbSeenKeys[key.uiCode])
			{
				LOG(kLoading, kWarning, "{} rejected: invalid or duplicate virtual key {}", kpcKeybindsPath, static_cast<int64_t>(key.uiCode));
				return;
			}
			pbSeenKeys[key.uiCode] = true;
		}

		GamepadButtons eButton = rBindings.eGamepadButton;
		if (eButton != GamepadButtons {})
		{
			uint8_t uiButtonBit = std::to_underlying(eButton);
			if (!IsGamepadBindableAction(i) || !IsBindableGamepadButton(eButton) || (uiSeenGamepadButtons & uiButtonBit) != 0)
			{
				LOG(kLoading, kWarning, "{} rejected: invalid or duplicate gamepad button {}", kpcKeybindsPath, static_cast<int64_t>(uiButtonBit));
				return;
			}
			uiSeenGamepadButtons |= uiButtonBit;
		}
	}

	std::copy(std::begin(fileData.pBindings), std::end(fileData.pBindings), std::begin(sKeybinds));
}

void Input::SaveAllKeybinds()
{
	// Heap: file I/O allocates
	ScopedSuppressAllocationTracking suppress;

	KeybindsFile fileData {};
	std::copy(std::begin(sKeybinds), std::end(sKeybinds), std::begin(fileData.pBindings));
	WriteVersionedFile(kpcKeybindsPath, fileData);
}

void Input::BeginKeybindCapture(KeybindSlot slot)
{
	mCaptureSlot = slot;
	mStateFlags.Set(InputStateFlags::kCapturingKeybind);
}

void Input::CancelKeybindCapture()
{
	mStateFlags.Set(InputStateFlags::kCapturingKeybind, false);
}

bool Input::IsCapturingKeybind() const
{
	return (mStateFlags & InputStateFlags::kCapturingKeybind) != 0;
}

bool Input::IsCapturingKeybind(KeybindSlot slot) const
{
	return IsCapturingKeybind() && mCaptureSlot == slot;
}

void Input::RebindSlot(KeybindSlot slot, VirtualKey key)
{
	if (key.IsBound())
	{
		for (ActionBindings& rBindings : sKeybinds)
		{
			for (VirtualKey& rKey : rBindings.pKeys)
			{
				if (rKey == key)
				{
					rKey = VirtualKey::Unbound();
				}
			}
		}
	}

	int64_t iKeyboardSlot = slot.eKind == KeybindSlotKind::kSecondaryKeyboard ? 1 : 0;
	sKeybinds[static_cast<size_t>(slot.iActionIndex)].pKeys[iKeyboardSlot] = key;
}

void Input::RebindSlot(KeybindSlot slot, GamepadButtons eButton)
{
	if (eButton != GamepadButtons {})
	{
		for (ActionBindings& rBindings : sKeybinds)
		{
			if (rBindings.eGamepadButton == eButton)
			{
				rBindings.eGamepadButton = {};
			}
		}
	}

	sKeybinds[static_cast<size_t>(slot.iActionIndex)].eGamepadButton = eButton;
}

void Input::ResetAllKeybinds()
{
	CancelKeybindCapture();
	sKeybinds = BuildDefaultKeybinds();
}

void Input::BeginPoll(bool bLostFocus, bool bMenuVisible, MenuInput& rMenuInput, InputPoll& rInputPoll)
{
	gpRawInputManager->Update(bLostFocus);
	const RawInput& rRawInput = gpRawInputManager->mRawInput;

	for (VirtualKey& rSuppressedKey : mpSuppressedChatOpenKeys)
	{
		if (rSuppressedKey.IsBound() && (bLostFocus || !rRawInput.pbKeyboardKeys[rSuppressedKey.uiCode]))
		{
			rSuppressedKey = VirtualKey::Unbound();
		}
	}

	ImGuiContext* pImGuiContext = ImGui::GetCurrentContext();
	ImGuiIO& rInputOutput = ImGui::GetIO();

	// Seed only the wheel baseline; the other previous-snapshot fields remain zero so keys already held at startup
	// report fresh presses.
	if (!(mStateFlags & InputStateFlags::kScrollWheelInitialized))
	{
		mPreviousRawInput.iScrollWheelValue = rRawInput.iScrollWheelValue;
		mStateFlags.Set(InputStateFlags::kScrollWheelInitialized);
	}

	// The keyboard belongs to the UI while the last rendered frame had an editable text field active. ImGui resets
	// PlatformImeData.WantTextInput in NewFrame and sets it during that frame, so at poll time it describes the frame
	// just rendered; io.WantTextInput is one frame staler and io.WantCaptureKeyboard is also set by mouse-dragged sliders.
	bool bUserInterfaceOwnsKeyboard = pImGuiContext->PlatformImeData.WantTextInput;
	rInputPoll.muiPollFlags = (bUserInterfaceOwnsKeyboard ? InputPoll::kuiFlagUserInterfaceOwnsKeyboard : 0) | (bMenuVisible ? InputPoll::kuiFlagMenuVisible : 0);

	bool bAltF4Quit = (rRawInput.pModifiersAtPress[VK_F4] & KeyModifiers::kAlt) && rRawInput.pbKeyboardKeys[VK_F4] && !mPreviousRawInput.pbKeyboardKeys[VK_F4];
	if (mStateFlags & InputStateFlags::kCapturingKeybind)
	{
		// Suppress normal bindings and menu-back for the entire frame capture is active (including completion/cancel)
		// while preserving raw Alt+F4 quit.
		rInputPoll.muiPollFlags |= InputPoll::kuiFlagCaptureSuppressed;

		if (!bAltF4Quit)
		{
			bool bEscapePressed = rRawInput.pbKeyboardKeys[VK_ESCAPE] && !mPreviousRawInput.pbKeyboardKeys[VK_ESCAPE];
			bool bCancelButtonPressed = rInputPoll.GamepadPressed(GamepadButtons::kGamepadButtonB);
			bool bUnbindPressed = (rRawInput.pbKeyboardKeys[VK_BACK] && !mPreviousRawInput.pbKeyboardKeys[VK_BACK])
			                   || (rRawInput.pbKeyboardKeys[VK_DELETE] && !mPreviousRawInput.pbKeyboardKeys[VK_DELETE]);
			if (bEscapePressed || bCancelButtonPressed)
			{
				CancelKeybindCapture();
			}
			else if (mCaptureSlot.eKind == KeybindSlotKind::kGamepad)
			{
				if (bUnbindPressed)
				{
					KeybindSlot slot = mCaptureSlot;
					CancelKeybindCapture();
					RebindSlot(slot, GamepadButtons {});
				}
				else
				{
					for (int64_t i = 0; i < 8; ++i)
					{
						GamepadButtons eCandidate = static_cast<GamepadButtons>(1ui8 << i);
						if (rInputPoll.GamepadPressed(eCandidate) && IsBindableGamepadButton(eCandidate))
						{
							KeybindSlot slot = mCaptureSlot;
							CancelKeybindCapture();
							RebindSlot(slot, eCandidate);
							break;
						}
					}
				}
			}
			else
			{
				if (bUnbindPressed)
				{
					KeybindSlot slot = mCaptureSlot;
					CancelKeybindCapture();
					RebindSlot(slot, VirtualKey::Unbound());
				}
				else
				{
					for (int64_t i = 1; i < kiKeyboardKeyCount; ++i)
					{
						if (!rRawInput.pbKeyboardKeys[i] || mPreviousRawInput.pbKeyboardKeys[i])
						{
							continue;
						}
						VirtualKey candidate = VirtualKey::FromWin32(i);
						if (IsBindableKey(candidate))
						{
							KeybindSlot slot = mCaptureSlot;
							CancelKeybindCapture();
							RebindSlot(slot, candidate);
							break;
						}
					}
				}
			}
		}
	}

	bool bCaptureSuppressed = (rInputPoll.muiPollFlags & InputPoll::kuiFlagCaptureSuppressed) != 0;

	auto IsActionRawDown = [&rRawInput](KeyAction eAction) -> bool
	{
		ActionBindings bindings = KeybindsFor(eAction);
		for (VirtualKey key : bindings.pKeys)
		{
			if (key.IsBound() && rRawInput.pbKeyboardKeys[key.uiCode])
			{
				return true;
			}
		}
		return false;
	};

	bool bKeyboardMouse = (rRawInput.mouseButtons & MouseButtons::kMouseButtonLeft)
	                   || (rRawInput.mouseButtons & MouseButtons::kMouseButtonRight) || IsActionRawDown(KeyAction::kCameraMoveLeft)
	                   || IsActionRawDown(KeyAction::kCameraMoveRight) || IsActionRawDown(KeyAction::kCameraMoveForward)
	                   || IsActionRawDown(KeyAction::kCameraMoveBack) || rRawInput.pbKeyboardKeys[VK_LEFT]
	                   || rRawInput.pbKeyboardKeys[VK_RIGHT] || rRawInput.pbKeyboardKeys[VK_UP] || rRawInput.pbKeyboardKeys[VK_DOWN]
	                   || rRawInput.pbKeyboardKeys[VK_NUMPAD1] || rRawInput.pbKeyboardKeys[VK_NUMPAD3]
	                   || rRawInput.pbKeyboardKeys[VK_NUMPAD5] || rRawInput.pbKeyboardKeys[VK_NUMPAD2];

	if (bKeyboardMouse)
	{
		mStateFlags.Set(InputStateFlags::kGamepadMode, false);
	}
	else if (std::abs(rRawInput.f2LeftThumbstick.x) + std::abs(rRawInput.f2LeftThumbstick.y) > kfGamepadThreshold || std::abs(rRawInput.f2RightThumbstick.x) + std::abs(rRawInput.f2RightThumbstick.y) > kfGamepadThreshold)
	{
		mStateFlags.Set(InputStateFlags::kGamepadMode);
	}
	else if (!::operator==(rRawInput.f2MousePosition, mPreviousRawInput.f2MousePosition))
	{
		mStateFlags.Set(InputStateFlags::kGamepadMode, false);
	}

	rMenuInput.bGamepad = mStateFlags & InputStateFlags::kGamepadMode;

	bool bQuit = bAltF4Quit;
	if constexpr (kbDebugInput)
	{
		bQuit |= rInputPoll.ControlKeyPressed(VK_F4);
	}
	rMenuInput.flags.Set(kQuit, bQuit);
	rMenuInput.flags.Set(kMouseIsDown, rRawInput.mouseButtons & MouseButtons::kMouseButtonLeft);
	rMenuInput.flags.Set(kMouseClick, rInputPoll.MousePressed(MouseButtons::kMouseButtonLeft));
	rMenuInput.flags.Set(kGamepadButton, rInputPoll.GamepadPressed(GamepadButtons::kGamepadButtonA));
	if constexpr (kbProfiling)
	{
		rMenuInput.flags.Set(kToggleProfileText, rInputPoll.KeyboardPressed('P'));
	}
	if constexpr (kbDebugRender)
	{
		rMenuInput.flags.Set(kToggleDebugRender, rInputPoll.KeyboardPressed('Q'));
	}
	if constexpr (kbDebugInput)
	{
		rMenuInput.flags.Set(kTogglePauseFrame, rInputPoll.KeyboardPressed(VK_SPACE));
		rMenuInput.flags.Set(kQuicksave, rInputPoll.ControlKeyPressed(VK_F5));
		rMenuInput.flags.Set(kQuickload, rInputPoll.ControlKeyPressed(VK_F6));
		rMenuInput.flags.Set(kSaveReplay, rInputPoll.ControlKeyPressed(VK_F7));
		rMenuInput.flags.Set(kLoadReplay, rInputPoll.ControlKeyPressed(VK_F8));
		rMenuInput.flags.Set(kSlowTime, rInputPoll.KeyboardPressed(VK_OEM_MINUS));
		rMenuInput.flags.Set(kSpeedUpTime, rInputPoll.KeyboardPressed(VK_OEM_PLUS));
		rMenuInput.flags.Set(kSingleStep, rInputPoll.KeyboardPressed(VK_TAB));
	}

	rMenuInput.f2Mouse = rRawInput.f2MousePosition;
	rMenuInput.f2Gamepad = rRawInput.f2LeftThumbstick;

	rMenuInput.flags.Set(kPauseMenu, !bCaptureSuppressed && (rInputPoll.KeyboardPressed(VK_ESCAPE) || rInputPoll.MousePressed(MouseButtons::kMouseButtonMiddle) || rInputPoll.GamepadPressed(GamepadButtons::kGamepadMenu) || rInputPoll.GamepadPressed(GamepadButtons::kGamepadButtonB)));
	if constexpr (kbDebugInput)
	{
		rMenuInput.flags.Set(kMenuDebugTexture, rInputPoll.ControlKeyPressed(VK_F2));
		rMenuInput.flags.Set(kDebugTextureNext, gpCamera->meObserverState != CameraBase::ObserverState::kObserving && rInputPoll.KeyboardPressed(VK_RIGHT));
		rMenuInput.flags.Set(kDebugTexturePrevious, gpCamera->meObserverState != CameraBase::ObserverState::kObserving && rInputPoll.KeyboardPressed(VK_LEFT));
		rMenuInput.flags.Set(kMenuTweaks, rInputPoll.ControlKeyPressed(VK_F3));
	}

	const ImGuiWindow* pHoveredWindow = pImGuiContext->HoveredWindow;

	XMFLOAT2 f2Move {};
	if (gpCamera->meObserverState == CameraBase::ObserverState::kObserving)
	{
		bool bMapOpen = game::gpGame->MapOpen();
		if ((!bLostFocus || (gpAgentInput != nullptr && gpAgentInput->mbScriptActive)) && !bUserInterfaceOwnsKeyboard && !bMenuVisible && !bMapOpen)
		{
			if (rRawInput.pbKeyboardKeys[VK_UP])
			{
				f2Move.y += 1.0f;
			}
			if (rRawInput.pbKeyboardKeys[VK_DOWN])
			{
				f2Move.y -= 1.0f;
			}
			if (rRawInput.pbKeyboardKeys[VK_LEFT])
			{
				f2Move.x -= 1.0f;
			}
			if (rRawInput.pbKeyboardKeys[VK_RIGHT])
			{
				f2Move.x += 1.0f;
			}
		}

		float fEdgeMargin = gObserverEdgeScrollMargin.mfCurrent;
		if (!bLostFocus && !PhysicalInputSuppressed() && !bMenuVisible && !(mStateFlags & InputStateFlags::kGamepadMode) && !bMapOpen && pHoveredWindow == nullptr && fEdgeMargin > 0.0f)
		{
			float fWidth = static_cast<float>(gpGraphics->mFramebufferVkExtent2D.width);
			float fHeight = static_cast<float>(gpGraphics->mFramebufferVkExtent2D.height);
			if (fWidth > 0.0f && fHeight > 0.0f)
			{
				float fMouseX = rRawInput.f2MousePosition.x * fWidth;
				float fMouseY = rRawInput.f2MousePosition.y * fHeight;
				if (fMouseX >= 0.0f && fMouseX <= fWidth && fMouseY >= 0.0f && fMouseY <= fHeight)
				{
					if (fMouseX < fEdgeMargin)
					{
						f2Move.x -= (fEdgeMargin - fMouseX) / fEdgeMargin;
					}
					else if (fMouseX > fWidth - fEdgeMargin)
					{
						f2Move.x += (fEdgeMargin - (fWidth - fMouseX)) / fEdgeMargin;
					}

					if (fMouseY < fEdgeMargin)
					{
						f2Move.y += (fEdgeMargin - fMouseY) / fEdgeMargin;
					}
					else if (fMouseY > fHeight - fEdgeMargin)
					{
						f2Move.y -= (fEdgeMargin - (fHeight - fMouseY)) / fEdgeMargin;
					}
				}
			}
		}

		float fLengthSquared = f2Move.x * f2Move.x + f2Move.y * f2Move.y;
		if (fLengthSquared > 1.0f)
		{
			float fInverseLength = 1.0f / std::sqrt(fLengthSquared);
			f2Move.x *= fInverseLength;
			f2Move.y *= fInverseLength;
		}
	}
	else if constexpr (kbFreeCamera)
	{
		f2Move = rInputPoll.MoveAxis();
	}
	gpCamera->mCameraInput.f2Move = f2Move;

	// ImGui owns the wheel when MouseWheelY has an owner, WheelingWindow holds a target, or the hovered window can
	// scroll on the effective wheel axis (ScrollMax.x while Shift swaps axes, else ScrollMax.y) and accepts wheel
	// input. Non-scrolling panels, modals, and background leave it with the camera regardless of open menus. This
	// mirrors UpdateMouseWheel for this root-window-only UI; child-window bubbling is absent. WheelingWindow retains
	// its earlier target, and ImPlot's owner suppresses notches for two polls after exit; the next owner-free poll can
	// zoom. Hover resolves in NewFrame after this poll, so panel-edge crossings use the prior hover.
	bool bUserInterfaceOwnsScroll = pImGuiContext->WheelingWindow != nullptr
	                             || !ImGui::TestKeyOwner(ImGuiKey_MouseWheelY, ImGuiKeyOwner_NoOwner)
	                             || (pHoveredWindow != nullptr && !pHoveredWindow->Collapsed && (rRawInput.pbKeyboardKeys[VK_SHIFT] ? pHoveredWindow->ScrollMax.x : pHoveredWindow->ScrollMax.y) != 0.0f && (pHoveredWindow->Flags & (ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMouseInputs)) == 0);
	// The previous snapshot advances after every edge consumer even when the wheel is swallowed, so suppressed
	// notches cannot surface later as zoom.
	gpCamera->mCameraInput.iScrollDelta = bUserInterfaceOwnsScroll ? 0 : rRawInput.iScrollWheelValue - mPreviousRawInput.iScrollWheelValue;

	// Input::BeginPoll is ImGui's sole gamepad producer. Withhold buttons held across any inactive-to-active
	// boundary until individual release, and clear queued and processed gamepad state on active-to-inactive so
	// deferred rendering cannot replay trickled events or swallow a fresh press when navigation resumes.
	bool bWasForwardingGamepad = (rInputOutput.BackendFlags & ImGuiBackendFlags_HasGamepad) != 0;
	bool bForwardGamepad = bMenuVisible && !bCaptureSuppressed && !bLostFocus && gpRawInputManager->IsGamePadConnected();
	if (bForwardGamepad)
	{
		rInputOutput.BackendFlags |= ImGuiBackendFlags_HasGamepad;

		if (!bWasForwardingGamepad)
		{
			mSuppressedNavigationGamepadButtons = rRawInput.gamepadButtons;
		}
		else
		{
			mSuppressedNavigationGamepadButtons = static_cast<GamepadButtons>(mSuppressedNavigationGamepadButtons.Mask(rRawInput.gamepadButtons));
		}

		common::Flags<GamepadButtons> forwardedButtons(static_cast<GamepadButtons>(std::to_underlying(rRawInput.gamepadButtons.meFlags) & ~std::to_underlying(mSuppressedNavigationGamepadButtons.meFlags)));

		rInputOutput.AddKeyEvent(ImGuiKey_GamepadFaceDown, forwardedButtons & GamepadButtons::kGamepadButtonA);
		rInputOutput.AddKeyEvent(ImGuiKey_GamepadFaceRight, forwardedButtons & GamepadButtons::kGamepadButtonB);
		rInputOutput.AddKeyEvent(ImGuiKey_GamepadFaceLeft, forwardedButtons & GamepadButtons::kGamepadButtonX);
		rInputOutput.AddKeyEvent(ImGuiKey_GamepadFaceUp, forwardedButtons & GamepadButtons::kGamepadButtonY);
		rInputOutput.AddKeyEvent(ImGuiKey_GamepadL1, forwardedButtons & GamepadButtons::kGamepadLeftShoulder);
		rInputOutput.AddKeyEvent(ImGuiKey_GamepadR1, forwardedButtons & GamepadButtons::kGamepadRightShoulder);
		rInputOutput.AddKeyEvent(ImGuiKey_GamepadStart, forwardedButtons & GamepadButtons::kGamepadMenu);

		// ImGui repeats a held key from its DownDuration, so a held direction needs no further key-down events.
		if (bWasForwardingGamepad && rRawInput.f2DirectionalPad.y != mPreviousRawInput.f2DirectionalPad.y)
		{
			rInputOutput.AddKeyEvent(ImGuiKey_GamepadDpadUp, rRawInput.f2DirectionalPad.y > 0.5f);
			rInputOutput.AddKeyEvent(ImGuiKey_GamepadDpadDown, rRawInput.f2DirectionalPad.y < -0.5f);
		}
		if (bWasForwardingGamepad && rRawInput.f2DirectionalPad.x != mPreviousRawInput.f2DirectionalPad.x)
		{
			rInputOutput.AddKeyEvent(ImGuiKey_GamepadDpadLeft, rRawInput.f2DirectionalPad.x < -0.5f);
			rInputOutput.AddKeyEvent(ImGuiKey_GamepadDpadRight, rRawInput.f2DirectionalPad.x > 0.5f);
		}

		rInputOutput.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, rRawInput.f2LeftThumbstick.y > kfGamepadThreshold, std::max(0.0f, rRawInput.f2LeftThumbstick.y));
		rInputOutput.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, rRawInput.f2LeftThumbstick.y < -kfGamepadThreshold, std::max(0.0f, -rRawInput.f2LeftThumbstick.y));
		rInputOutput.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, rRawInput.f2LeftThumbstick.x < -kfGamepadThreshold, std::max(0.0f, -rRawInput.f2LeftThumbstick.x));
		rInputOutput.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, rRawInput.f2LeftThumbstick.x > kfGamepadThreshold, std::max(0.0f, rRawInput.f2LeftThumbstick.x));
	}
	else
	{
		rInputOutput.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;

		if (bWasForwardingGamepad)
		{
			ImVector<ImGuiInputEvent>& rInputEventsQueue = pImGuiContext->InputEventsQueue;
			ImGuiInputEvent* pNewEnd = std::remove_if(rInputEventsQueue.begin(), rInputEventsQueue.end(), [](const ImGuiInputEvent& rEvent)
			{
				return rEvent.Source == ImGuiInputSource_Gamepad;
			});
			rInputEventsQueue.shrink(static_cast<int>(pNewEnd - rInputEventsQueue.begin()));

			for (int64_t i = ImGuiKey_Gamepad_BEGIN; i < ImGuiKey_Gamepad_END; ++i)
			{
				ImGuiKeyData& rKeyData = rInputOutput.KeysData[i - ImGuiKey_NamedKey_BEGIN];
				rKeyData.Down = false;
				rKeyData.DownDuration = -1.0f;
				rKeyData.DownDurationPrev = -1.0f;
				rKeyData.AnalogValue = 0.0f;
			}
		}
	}
}

void Input::EndPoll()
{
	mPreviousRawInput = gpRawInputManager->mRawInput;
}

} // namespace engine

#endif // BT_CLIENT
