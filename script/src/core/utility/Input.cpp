#include "core/utility/Input.h"

#include <algorithm>

bool Input::Initialize(HINSTANCE hInstance, HWND hwnd)
{
#ifndef DEVELOPMENT
    windowHandle = hwnd;
    hasPrevMousePos = false;
    di = nullptr;
    did = nullptr;
    return true;
#else
    if (FAILED(DirectInput8Create(
        hInstance,
        DIRECTINPUT_VERSION,
        IID_IDirectInput8,
        (void**)di.ReleaseAndGetAddressOf(),
        nullptr)))
        return false;

    if (FAILED(di->CreateDevice(GUID_SysMouse, &did, nullptr))) return false;

    if (FAILED(did->SetDataFormat(&c_dfDIMouse2))) return false;

    if (FAILED(did->SetCooperativeLevel(
        hwnd,
        DISCL_FOREGROUND | DISCL_NONEXCLUSIVE)))
        return false;

    did->Acquire();

    return true;
#endif
}

void Input::Update()
{
#ifndef DEVELOPMENT
    mouse.deltaX = 0;
    mouse.deltaY = 0;
    mouse.deltaWheel = 0;
    POINT current{};
    if (windowHandle && GetCursorPos(&current))
    {
        ScreenToClient(windowHandle, &current);
        if (hasPrevMousePos && GetForegroundWindow() == windowHandle)
        {
            mouse.deltaX = current.x - prevMousePos.x;
            mouse.deltaY = current.y - prevMousePos.y;
        }
        prevMousePos = current;
        hasPrevMousePos = true;
    }

    const bool left = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool right = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    const bool middle = (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;

    mouse.left.release = mouse.left.press && !left;
    mouse.right.release = mouse.right.press && !right;
    mouse.middle.release = mouse.middle.press && !middle;
    mouse.left.trigger = !mouse.left.press && left;
    mouse.right.trigger = !mouse.right.press && right;
    mouse.middle.trigger = !mouse.middle.press && middle;
    mouse.left.press = left;
    mouse.right.press = right;
    mouse.middle.press = middle;
    mouse.left.drag = mouse.left.press && (mouse.deltaX != 0 || mouse.deltaY != 0);
    mouse.right.drag = mouse.right.press && (mouse.deltaX != 0 || mouse.deltaY != 0);
    mouse.middle.drag = mouse.middle.press && (mouse.deltaX != 0 || mouse.deltaY != 0);
#else
    DIMOUSESTATE2 state;
    if (HRESULT hr = did->GetDeviceState(sizeof(state), &state); FAILED(hr))
    {
        // 失敗時は再 Acquire を試みる
        if ((hr == DIERR_INPUTLOST) || (hr == DIERR_NOTACQUIRED))
            did->Acquire();
        return;
    }

    // 移動量・回転量
    mouse.deltaX = state.lX;
    mouse.deltaY = state.lY;
    mouse.deltaWheel = state.lZ / WHEEL_DELTA;

    bool left = (state.rgbButtons[0] & 0x80) != 0;
	bool right = (state.rgbButtons[1] & 0x80) != 0;
    bool middle = (state.rgbButtons[2] & 0x80) != 0;
	// リリース
    mouse.left.release   = mouse.left.press && !left;
    mouse.right.release  = mouse.right.press && !right;
    mouse.middle.release = mouse.middle.press && !middle;
	// トリガー
	mouse.left.trigger   = !mouse.left.press && left;
	mouse.right.trigger  = !mouse.right.press && right;
	mouse.middle.trigger = !mouse.middle.press && middle;
	// プレス
    mouse.left.press     = left;
    mouse.right.press    = right;
    mouse.middle.press   = middle;
	// ドラッグ
	mouse.left.drag = mouse.left.press && (mouse.deltaX != 0 || mouse.deltaY != 0);
	mouse.right.drag = mouse.right.press && (mouse.deltaX != 0 || mouse.deltaY != 0);
	mouse.middle.drag = mouse.middle.press && (mouse.deltaX != 0 || mouse.deltaY != 0);
#endif

    XINPUT_STATE padState{};
    if (XInputGetState(0, &padState) == ERROR_SUCCESS)
    {
        gamepad.connected = true;

        auto normalizeThumb = [](SHORT value, SHORT deadzone)
        {
            if (value > deadzone)
            {
                return std::min(1.0f, (value - deadzone) / (32767.0f - deadzone));
            }
            if (value < -deadzone)
            {
                return std::max(-1.0f, (value + deadzone) / (32768.0f - deadzone));
            }
            return 0.0f;
        };

        auto normalizeTrigger = [](BYTE value)
        {
            if (value <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD)
            {
                return 0.0f;
            }
            return (value - XINPUT_GAMEPAD_TRIGGER_THRESHOLD) /
                   (255.0f - XINPUT_GAMEPAD_TRIGGER_THRESHOLD);
        };

        gamepad.leftX = normalizeThumb(padState.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        gamepad.leftY = normalizeThumb(padState.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        gamepad.rightX = normalizeThumb(padState.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        gamepad.rightY = normalizeThumb(padState.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        gamepad.leftTrigger = normalizeTrigger(padState.Gamepad.bLeftTrigger);
        gamepad.rightTrigger = normalizeTrigger(padState.Gamepad.bRightTrigger);
    }
    else
    {
        gamepad.connected = false;
        gamepad.leftX = 0.0f;
        gamepad.leftY = 0.0f;
        gamepad.rightX = 0.0f;
        gamepad.rightY = 0.0f;
        gamepad.leftTrigger = 0.0f;
        gamepad.rightTrigger = 0.0f;
    }
}
