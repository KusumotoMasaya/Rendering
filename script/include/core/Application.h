#pragma once

// ===== 内部モジュール =====
#include "core/directx/DX12Renderer.h"

// ===== 標準ライブラリ =====
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

class Application
{
private:
	static void MainLoop();
	static void Worker();

	inline static std::atomic_bool workerRunning = true;
	inline static std::condition_variable cv;
	inline static std::mutex mutex;
	inline static std::thread worker;

	inline static bool recordRequests[BackBufferCount] = {};
	inline static bool recordReady[BackBufferCount] = {};

public:
	static bool Initialize(HINSTANCE hinstance, int nShowCmd);
	static void Run();
	static void Finalize();
};



