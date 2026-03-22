#pragma once

// ===== 内部モジュール =====
#include "core/directx/DX12Object.h"

namespace DX12
{
	class Renderer
	{
	private:
		inline static Device device;
		inline static InfoQueue infoQueue;
		inline static DebugLayer debugLayer;
		inline static DebugDevice debugDevice;
		inline static Factory factory;
		inline static DescriptorHeap descHeap[D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES];
		inline static CommandQueue commandQueue[D3D12_COMMAND_LIST_TYPE_COPY + 1];
		inline static CommandAllocator  clearAllocator[BackBufferCount];
		inline static CommandList  clearList[BackBufferCount];
		inline static SwapChain swapChain;
		inline static BackBuffer backBuffer[BackBufferCount];
		inline static Viewports viewports;
		inline static ScissorRects scissorRects;

		// コンストラクタ
		Renderer() = default;

	public:
		static bool Initialize();
		static bool Finalize();

		static CommandQueue& GetCommandQueue(D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT) 
		{
			if (type == D3D12_COMMAND_LIST_TYPE_BUNDLE)
				return commandQueue[D3D12_COMMAND_LIST_TYPE_DIRECT];
			else
				return commandQueue[type];
		}

		static Device& GetDevice() { return device; };
		static Factory& GetFactory() { return factory; };
		static DescriptorHeap& GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) { return descHeap[Type]; }

		static Viewports& GetViewports() { return viewports; }
		static ScissorRects& GetScissorRects() { return scissorRects; }

		static SwapChain& GetSwapChain() { return swapChain; }

		static BackBuffer& GetBackBuffer(UINT backBufferIndex) { return backBuffer[backBufferIndex]; }
	};
}

