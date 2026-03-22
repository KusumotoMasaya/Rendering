// ===== 内部モジュール =====
#include "core/Application.h"

int main()
{
#ifdef _DEBUG
	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

#ifdef _CONSOLE
    SetConsoleOutputCP(CP_UTF8);
#endif
    
    HINSTANCE hInstance = GetModuleHandle(nullptr);

    STARTUPINFO si{};
    ::GetStartupInfo(&si);
    int nShowCmd = si.wShowWindow;
    if (nShowCmd == 0) {
        nShowCmd = SW_SHOW;
    }

	if (Application::Initialize(hInstance, nShowCmd)) {
		Application::Run();
	}

	Application::Finalize();

	return 0;
}

