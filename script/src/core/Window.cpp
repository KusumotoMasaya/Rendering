#include "core/Window.h"

// ===== サードパーティ =====
#include "third_party/imgui/imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// ウィンドウプロシージャ
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {

    if (ImGui_ImplWin32_WndProcHandler(hwnd, uMsg, wParam, lParam))
        return 0;

    switch (uMsg)
    {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_PAINT:
        ValidateRect(hwnd, NULL);
        return 0;
    case WM_CLOSE:  // 「x」ボタンが押されたら
    {
        int res = MessageBox(NULL, L"終了しますか？", L"確認", MB_OKCANCEL);
        if (res == IDOK) {
            DestroyWindow(hwnd);  // 「WM_DESTROY」メッセージを送る
        }
    }
    return 0;
    case WM_ACTIVATE:
        // フォーカスを失ったら false、復帰したら true
        isAppActive = (LOWORD(wParam) != WA_INACTIVE);
        return 0;
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
            isAppActive = false;
        else if (wParam == SIZE_RESTORED || wParam == SIZE_MAXIMIZED)
            isAppActive = true;
        return 0;
    case WM_KEYDOWN: //キー入力があったメッセージ
        if (LOWORD(wParam) == VK_ESCAPE) { //入力されたキーがESCAPEなら
            PostMessage(hwnd, WM_CLOSE, wParam, lParam);//「WM_CLOSE」を送る
        }
        return 0;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

bool Window::Initialize(HINSTANCE hInstance, int nShowCmd, int windowWidth, int windowHeight)
{
	width = windowWidth;
	height = windowHeight;

	// ウィンドウクラスの登録
	WNDCLASSEX wcex = {};
	wcex.cbSize = sizeof(WNDCLASSEX);
	wcex.style = CS_HREDRAW | CS_VREDRAW;
	wcex.lpfnWndProc = WindowProc;
	wcex.hInstance = hInstance;
#ifndef DEVELOPMENT
	wcex.hCursor = nullptr;
#else
	wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
#endif
	wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
	wcex.lpszClassName = L"DX12WindowClass";
	wcex.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);	// 背景色を黒に設定

	RegisterClassEx(&wcex);

	// ウィンドウの作成
	hwnd = CreateWindow(
		wcex.lpszClassName,
		L"DX12 Window",
		WS_POPUP,
		CW_USEDEFAULT, CW_USEDEFAULT,
		width, height,
		NULL, NULL,
		hInstance,
		NULL
	);

	if (ShowWindow(hwnd, nShowCmd)) return false;

	if (!UpdateWindow(hwnd)) return false;

#ifndef DEVELOPMENT
	::SetCursor(nullptr);
	::ShowCursor(FALSE);
#endif

	return true;
}
