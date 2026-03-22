#include "core/Application.h"

// ===== 内部モジュール =====
#include "core/Scene.h"
#include "core/Window.h"
#include "core/utility/Input.h"
#include "core/utility/Chrono.hpp"
#include "core/TextureManager.h"

// ===== 標準ライブラリ =====
#include <core/MeshletRenderer.h>
#include <core/DeferredLighter.h>
#include <core/TileLightCuller.h>
#include <core/HiZBuilder.h>
#include <core/CSMRenderer.h>
#include <core/Bloomer.h>
#include <core/ToneMapper.h>
#include <core/Reflector.h>
#include <core/VolumetricFogger.h>
#include <core/GlobalIlluminator.h>
#include <core/ImGuiManager.h>
#include <core/SkyBox.h>
#include <core/Rain.h>
#include <core/StreamLineManager.h>
#include <core/DLSS.h>
#include <sl.h>

#pragma comment(lib, "winmm.lib")

namespace
{
	bool IsGPUUploadHeapSupported(ID3D12Device* device)
	{
		D3D12_FEATURE_DATA_D3D12_OPTIONS16 options16 = {};
		if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS16, &options16, sizeof(options16))))
		{
			return options16.GPUUploadHeapSupported;
		}
		return false;
	}

	bool IsMeshShaderSupported(ID3D12Device* device)
	{
		D3D12_FEATURE_DATA_D3D12_OPTIONS7 options7 = {};
		if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7, &options7, sizeof(options7))))
		{
			return options7.MeshShaderTier != D3D12_MESH_SHADER_TIER_NOT_SUPPORTED;
		}
		return false;
	}

	// マルチGPU環境は非対応
	bool IsDLSSSupported(IDXGIFactory* factory)
	{
		Microsoft::WRL::ComPtr<IDXGIAdapter> adapter{};
		uint32_t i = 0;
		while (factory->EnumAdapters(i, &adapter) != DXGI_ERROR_NOT_FOUND)
		{
			DXGI_ADAPTER_DESC desc{};
			if (SUCCEEDED(adapter->GetDesc(&desc)))
			{
				sl::AdapterInfo adapterInfo{};
				adapterInfo.deviceLUID = (uint8_t*)&desc.AdapterLuid;
				adapterInfo.deviceLUIDSizeInBytes = sizeof(LUID);
				if (SL_FAILED(result, slIsFeatureSupported(sl::kFeatureDLSS, adapterInfo)))
				{
					return false;
				}
				else
				{
					return true;
				}
			}
			i++;
		}

		return false;
	}
}

bool Application::Initialize(HINSTANCE hInstance, int nShowCmd)
{
	if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
	{
		return false;
	}

	// 高DPI(Windows Settingの拡大・縮小)を無効化
	// https://qiita.com/craftware/items/084509634308c132a11d
	if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
	{
		SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
	}

	// ウィンドウ
	{
		if (!Window::Initialize(
			hInstance,
			nShowCmd,
			GetSystemMetrics(SM_CXSCREEN),
			GetSystemMetrics(SM_CYSCREEN)
		)) return false;
	}

	if (!Input::Initialize(hInstance, Window::GetHandle())) return false;

	
	StreamLineManager::Initialize();

	if (!DX12::Renderer::Initialize()) return false;

	if (!IsGPUUploadHeapSupported(DX12::Renderer::GetDevice()))
	{
		MessageBox(
			nullptr,
			L"D3D12_GPU_UPLOAD_HEAP is not supported. Please update your GPU driver.",
			L"警告",
			MB_OK | MB_ICONERROR
		);
		return false;
	}

	if (!IsMeshShaderSupported(DX12::Renderer::GetDevice()))
	{
		MessageBox(
			nullptr,
			L"MeshShader is not supported.",
			L"警告",
			MB_OK | MB_ICONERROR
		);
		return false;
	}

	if (!IsDLSSSupported(DX12::Renderer::GetFactory()))
	{
		MessageBox(
			nullptr,
			L"DLSS is not supported.",
			L"警告",
			MB_OK | MB_ICONERROR
		);
		return false;
	}

	TextureManager::Initialize();

	Scene::Initialize();

#ifdef DEVELOPMENT
	ImGuiManager::Initialize();
#endif

	DLSS::Initialize();
	MeshletRenderer::Initialize();
	SkyBox::Initialize();
	DeferredLighter::Initialize();
	GlobalIlluminator::Initialize();
	Reflector::Initialize();
	VolumetricFogger::Initialize();
	Rain::Initialize();
	TileLightCuller::Initialize();
	HiZBuilder::Initialize();
	CSMRenderer::Initialize();
	Bloomer::Initialize();
	ToneMapper::Initialize();

	TextureManager::Setup();
	return true;
}

void Application::Run()
{
	worker = std::thread(&Application::Worker);

	MainLoop();
}

void Application::MainLoop()
{
	// フレーム間隔をマイクロ秒単位で定義
	constexpr int FPS = 60;
	constexpr auto frameInterval = std::chrono::microseconds(1'000'000 / FPS);
	auto nextFrameTime = std::chrono::steady_clock::now() + frameInterval;

	// FPS 計測用
	auto fpsTimer = std::chrono::steady_clock::now();
	int frameCount = 0;

	// 最初のフレーム用にワーカーへ録画依頼を出す
	{
		UINT startBackBufferIndex = DX12::Renderer::GetSwapChain()->GetCurrentBackBufferIndex();
		std::lock_guard<std::mutex> lk(mutex);
		for (UINT i = 0; i < AheadBufferCount; ++i) {
			recordRequests[(startBackBufferIndex + i) % BackBufferCount] = true;
		}
	}
	cv.notify_one();

	MSG msg = {};
	while (msg.message != WM_QUIT)
	{
		// 新たにメッセージがあれば
		if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
		{
			// ウィンドウプロシージャにメッセージを送る
			TranslateMessage(&msg);
			DispatchMessage(&msg);

			// 「WM_QUIT」メッセージを受け取ったらループを抜ける
			if (msg.message == WM_QUIT) {
				break;
			}
		}

		if (!isAppActive)
		{
			// 非アクティブ時は少し休んで次ループ
			Sleep(50);
			continue;
		}

		UINT idx = DX12::Renderer::GetSwapChain()->GetCurrentBackBufferIndex();

		// 1. ワーカーが idx 用のコマンド録画を終えているか待機
		{
			std::unique_lock<std::mutex> lk(mutex);
			cv.wait(lk, [&]() {
				return recordReady[idx];    // ワーカーが recordReady[idx] = true にしたら抜ける
				});
			recordReady[idx] = false;       // フラグをクリア
		}

		// 2. コマンドを実行
		DX12::Renderer::GetCommandQueue(D3D12_COMMAND_LIST_TYPE_DIRECT).Execute(idx);
		DX12::Renderer::GetCommandQueue(D3D12_COMMAND_LIST_TYPE_COMPUTE).Execute(idx);
		DX12::Renderer::GetCommandQueue(D3D12_COMMAND_LIST_TYPE_COPY).Execute(idx);

		// 3. Present を呼ぶ（DWM 合成待ちあり）
		if (FAILED(DX12::Renderer::GetSwapChain()->Present(0, 0))) break;

//#ifdef DEVELOPMENT
		// FPS 計測
		frameCount++;
		auto now = std::chrono::steady_clock::now();
		auto elapsed = now - fpsTimer;
		if (elapsed >= std::chrono::seconds(1))
		{
			double fps = frameCount / std::chrono::duration<double>(elapsed).count();
			std::wstring msg = L"FPS: " + std::to_wstring(fps) + L"\n";
			OutputDebugString(msg.c_str());
			frameCount = 0;
			fpsTimer = now;
		}
//#endif

		// 4. 次のフレームまで待機
		std::this_thread::sleep_until(nextFrameTime);
		nextFrameTime += frameInterval;

		// 5. 次フレーム用の録画を、ワーカーへ依頼
		{
			std::lock_guard<std::mutex> lk(mutex);
			recordRequests[(idx + AheadBufferCount) % BackBufferCount] = true;
		}
		cv.notify_one();
	}

	// ループを抜けたらスレッドを停止して join
	workerRunning = false;
	{
		// ワーカーが wait を抜けられるように、いずれかのフラグを立てて notify
		std::lock_guard<std::mutex> lk(mutex);
		for (UINT i = 0; i < BackBufferCount; i++) {
			recordRequests[i] = true;
			recordReady[i] = true;
		}
	}
	cv.notify_all();
	if (worker.joinable()) {
		worker.join();
	}

	for (auto type : { D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_TYPE_COMPUTE, D3D12_COMMAND_LIST_TYPE_COPY })
	{
		auto& cq = DX12::Renderer::GetCommandQueue(type);
		cq.Flash();
		cq.WaitForFlash();
	}
}

void Application::Finalize()
{
	TextureManager::Finalize();

	CoUninitialize();
}

void Application::Worker()
{
	bool firstUse[BackBufferCount];
	for (UINT i = 0; i < BackBufferCount; ++i)
		firstUse[i] = true;

	while (workerRunning)
	{
		UINT idxToRecord = UINT(-1);

		// 1. メインスレッドから「録画すべき idx」を待つ
		{
			std::unique_lock<std::mutex> lk(mutex);
			cv.wait(lk, [&]()
			{
				if (!workerRunning) return true;
				for (UINT i = 0; i < BackBufferCount; i++)
				{
					if (recordRequests[i])
					{
						idxToRecord = i;
						return true;
					}
				}
				return false;
			});
			if (!workerRunning) break;
			recordRequests[idxToRecord] = false;
		}

		// 初回フレームならフェンス待ちをスキップ
		if (firstUse[idxToRecord])
		{
			firstUse[idxToRecord] = false;
		}
		else
		{
			// 2. GPU が idxToRecord を使い終わるまでフェンス待ち
			DX12::Renderer::GetCommandQueue(D3D12_COMMAND_LIST_TYPE_DIRECT).WaitForFrame(idxToRecord);
			DX12::Renderer::GetCommandQueue(D3D12_COMMAND_LIST_TYPE_COMPUTE).WaitForFrame(idxToRecord);
			DX12::Renderer::GetCommandQueue(D3D12_COMMAND_LIST_TYPE_COPY).WaitForFrame(idxToRecord);
		}

		Chrono::Update();

		// 3. 描画コマンドをためる
		{
			Input::Update();

			Scene::Update(idxToRecord);
		}

		// 4. ワーカーが idxToRecord 用のコマンド録画を終えたことをメインスレッドに通知
		{
			std::lock_guard<std::mutex> lk(mutex);
			recordReady[idxToRecord] = true;
		}
		cv.notify_one();
	}

}
