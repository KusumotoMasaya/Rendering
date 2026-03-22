#include "core/directx/DX12Renderer.h"
#include <sl.h>

// ===== 内部モジュール =====
#include "core/Window.h"

bool DX12::Renderer::Initialize()
{

#ifdef _DEBUG
	//デバッグレイヤー
	if (!debugLayer.Create()) return false;
	if (!debugLayer.Enable()) return false;
#endif

	//デバイス
	if (!device.Create()) return false;

	if (SL_FAILED(res, slSetD3DDevice(device))) return false;

#ifdef _DEBUG
	auto CallBackFunc = [](D3D12_MESSAGE_CATEGORY category, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID id, LPCSTR description, void* context)
		{
			switch (severity)
			{
			case D3D12_MESSAGE_SEVERITY_CORRUPTION:
				Debug::Assert(false, String::Make("D3D12 CORRUPTION: {}", description).string());
				break;
			case D3D12_MESSAGE_SEVERITY_ERROR:
				Debug::Log(String::Make("D3D12 ERROR: {}", description).string(), Debug::COLOR_CODE::RED);
				break;
			case D3D12_MESSAGE_SEVERITY_WARNING:
				Debug::Log(String::Make("D3D12 WARNING: {}", description).string(), Debug::COLOR_CODE::YELLOW);
				break;
			case D3D12_MESSAGE_SEVERITY_INFO:
				Debug::Log(String::Make("D3D12 INFO: {}", description).string(), Debug::COLOR_CODE::CYAN);
				break;
			case D3D12_MESSAGE_SEVERITY_MESSAGE:
				Debug::Log(String::Make("D3D12 MESSAGE: {}", description).string(), Debug::COLOR_CODE::WHITE);
				break;
			}
		};
	//インフォキュー
	if (!infoQueue.Create(device)) return false;
	if (!infoQueue.Register(CallBackFunc)) return false;

	//デバッグデバイス
	if (!debugDevice.Create(device)) return false;
#endif

	//ファクトリ
	if (!factory.Create()) return false;


	//ディスクリプタ
	if (!descHeap[D3D12_DESCRIPTOR_HEAP_TYPE_RTV]		 .Create(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV,			16,		D3D12_DESCRIPTOR_HEAP_FLAG_NONE))			return false;
	if (!descHeap[D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV].Create(device, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,	1024, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE)) return false;
	if (!descHeap[D3D12_DESCRIPTOR_HEAP_TYPE_DSV]		 .Create(device, D3D12_DESCRIPTOR_HEAP_TYPE_DSV,			16,		D3D12_DESCRIPTOR_HEAP_FLAG_NONE))			return false;
	if (!descHeap[D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER]	 .Create(device, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER,		1,		D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE)) return false;

	//コマンドキュー
	if (!commandQueue[D3D12_COMMAND_LIST_TYPE_DIRECT] .Create(L"DirectQueue",	device, D3D12_COMMAND_LIST_TYPE_DIRECT))	return false;
	if (!commandQueue[D3D12_COMMAND_LIST_TYPE_COMPUTE].Create(L"ComputeQueue",	device, D3D12_COMMAND_LIST_TYPE_COMPUTE))	return false;
	if (!commandQueue[D3D12_COMMAND_LIST_TYPE_COPY]   .Create(L"CopyQueue",		device, D3D12_COMMAND_LIST_TYPE_COPY))		return false;

	//スワップチェーン
	if (!swapChain.Create(
		factory,
		commandQueue[D3D12_COMMAND_LIST_TYPE_DIRECT],
		Window::GetHandle(), 
        DXGI_FORMAT_R8G8B8A8_UNORM,
        Window::GetWidth(), Window::GetHeight()
        )) return false;

	//レンダーターゲットビュー（RTV）
	for (UINT bufferNum = 0; bufferNum < BackBufferCount; ++bufferNum) {
		if (!backBuffer[bufferNum].Get(String::Make(L"BackBuffer {}", bufferNum), swapChain, bufferNum)) return false;
		if (!descHeap[D3D12_DESCRIPTOR_HEAP_TYPE_RTV].Allocate(backBuffer[bufferNum])) return false;
		if (!descHeap[D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV].Allocate(backBuffer[bufferNum])) return false;
	}

	//ビューポート
	viewports.Add(static_cast<FLOAT>(Window::GetWidth()), static_cast<FLOAT>(Window::GetHeight()));

	//シザー矩形
	scissorRects.Add(Window::GetWidth(), Window::GetHeight());

	//デプスステンシル（Zバッファ
	for (UINT i = 0; i < BackBufferCount; ++i)
	{
		//コマンドアロケータ
		if (!clearAllocator[i].Create(String::Make(L"ClearAllocator{}", i), device)) return false;
		
		//コマンドリスト
		if (!clearList[i].Create1(String::Make(L"ClearList{}", i), device)) return false;
		
	}

	RWStructuredBufferBase::Initialize(device);
	DynamicShaderResourceBase::Initialize(device);
	ConstantBufferBase::Initialize(device);
	StaticShaderResourceBase::Initialize(device);
	VertexBufferBase::Initialize(device);
	IndexBufferBase::Initialize(device);

    return true;
}

bool DX12::Renderer::Finalize()
{

	return true;
}