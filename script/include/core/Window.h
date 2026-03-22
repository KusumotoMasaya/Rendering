#pragma once

// ===== サードパーティ =====
#include <Windows.h>

class Window
{
private:
	Window() = default;

	inline static HWND hwnd;
	inline static int width;
	inline static int height;

public:
	static bool Initialize(HINSTANCE hInstance, int nShowCmd, int windowWidth, int windowHeight);

	static HWND GetHandle() { return hwnd; }
	static int GetWidth() { return width; }
	static int GetHeight() { return height; }
};

inline bool isAppActive = true;
