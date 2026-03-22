#pragma once

// ===== サードパーティ =====
#include <Windows.h>

#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif

#include <dinput.h>
#pragma comment(lib, "dinput8.lib")
#include <Xinput.h>
#pragma comment(lib, "xinput9_1_0.lib")
#include <wrl.h>
using Microsoft::WRL::ComPtr;

class Input
{
private:
	inline static ComPtr<IDirectInput8>        di = nullptr;
	inline static ComPtr<IDirectInputDevice8> did = nullptr;
	inline static HWND windowHandle = nullptr;
	inline static POINT prevMousePos = {};
	inline static bool hasPrevMousePos = false;

	// マウスの状態を保持
	class Mouse
	{
		friend class Input;
	private:
		class Button
		{
			friend class Input;
		private:
			bool trigger = false; // ボタンが押された瞬間
			bool press = false;   // ボタンが押されている状態
			bool release = false; // ボタンが離された瞬間
			bool drag = false;    // ドラッグ中かどうか

		public:
			bool Trigger()		const { return trigger; }
			bool Press()		const { return press; }
			bool Release()		const { return release; }
			bool Drag()			const { return drag; }
		};

		LONG deltaX = 0;		// X軸の移動量（単位はミッキー）
		LONG deltaY = 0;		// Y軸の移動量（単位はミッキー）
		LONG deltaWheel = 0;	// ホイールの回転量（単位はノッチ）

		Button left;
		Button right;
		Button middle;

	public:
		LONG dx() const { return deltaX; }        // X軸の移動量を取得
		LONG dy() const { return deltaY; }        // Y軸の移動量を取得
		LONG dWheel() const { return deltaWheel; } // ホイールの回転量を取得

		Button Left()   const { return left; }   // 左ボタンの状態を取得
		Button Right()  const { return right; } // 右ボタンの状態を取得
		Button Middle() const { return middle; } // 中央ボタンの状態を取得
	};

	inline static Mouse mouse;

	class Gamepad
	{
		friend class Input;
	private:
		bool connected = false;
		float leftX = 0.0f;
		float leftY = 0.0f;
		float rightX = 0.0f;
		float rightY = 0.0f;
		float leftTrigger = 0.0f;
		float rightTrigger = 0.0f;

	public:
		bool Connected() const { return connected; }
		float LeftStickX() const { return leftX; }
		float LeftStickY() const { return leftY; }
		float RightStickX() const { return rightX; }
		float RightStickY() const { return rightY; }
		float LeftTrigger() const { return leftTrigger; }
		float RightTrigger() const { return rightTrigger; }
	};

	inline static Gamepad gamepad;

public:
	static bool Initialize(HINSTANCE hInstance, HWND hwnd);
	static void Update();

	static const Mouse& Mouse() { return mouse; }
	static const Gamepad& Gamepad() { return gamepad; }
};
