#pragma once

// ===== 内部モジュール =====
#include "core/directx/DX12Resource.h"
#include "core/directx/DX12Struct.h"

// ===== サードパーティ =====
#include <Windows.h> // dxcapi.h の前にインクルードする必要がある
#include <dxcapi.h>

// ===== 標準ライブラリ =====
#include <mutex>

using Microsoft::WRL::ComPtr;

namespace DX12
{
	
	template<typename T>
	class Object
	{
	protected:
		ComPtr<T> ptr = nullptr;

		Object() = default;

	public:
		T* operator->() { return ptr.Get(); }
		operator T* () { return ptr.Get(); }
		T** operator&() { return ptr.GetAddressOf(); }

		// コピーの禁止
		Object(const Object&) = delete;
		Object& operator=(const Object&) = delete;

		void Set(ComPtr<T> newPtr) { ptr = newPtr; }
		ComPtr<T> Get() { return ptr; }

	};

	class Device : public Object<ID3D12Device4>
	{
	public:
		bool Create();
	};

	class InfoQueue : public Object<ID3D12InfoQueue1>
	{
	public:
		bool Create(ID3D12Device* device);
		bool Register(D3D12MessageFunc callBackFunc);
	};

	class CommandAllocator : public Object<ID3D12CommandAllocator>
	{
	public:
		bool Create(LPCWSTR name, ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT);
	};

	class CommandList : public Object<ID3D12GraphicsCommandList6>
	{	
	public:
		bool Create(LPCWSTR name, ID3D12Device* device, ID3D12CommandAllocator* commandAllocator, D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT);
		bool Create1(LPCWSTR name, ID3D12Device4* device, D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT);
	};

	class DebugLayer : public Object<ID3D12Debug6>
	{
	public:
		bool Create();
		bool Enable();
	};

	class DebugDevice : public Object<ID3D12DebugDevice>
	{
	public:
		bool Create(ID3D12Device* device);
		bool Report();
	};

	class Factory : public Object<IDXGIFactory6>
	{
	public:
		bool Create();
	};

	class Fence : public Object<ID3D12Fence>
	{
	public:
		bool Create(ID3D12Device* device, UINT64 initialValue = 0);
	};

	class CommandQueue : public Object<ID3D12CommandQueue>
	{
	private:
		std::mutex mtx;
		Fence fence;
		UINT64 fenceValues[BackBufferCount];
		UINT64 nextFenceValue = 0;
		HANDLE event = nullptr;
		UINT64 flashValue = 0;
		
		std::vector<ComPtr<ID3D12CommandList>> commandLists[BackBufferCount];

	public:
		~CommandQueue() {
			if (event) CloseHandle(event);
		}

		bool Create(LPCWSTR name, ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT);

		void Submit(UINT backBufferIndex, CommandList& commandList);
		bool Execute(UINT backBufferIndex);
		bool WaitForFrame(UINT backBufferIndex);
		bool Flash();
		bool WaitForFlash();
		bool WaitForExecute();
	};

	class DescriptorHeap : public Object<ID3D12DescriptorHeap>
	{
	private:
		D3D12_DESCRIPTOR_HEAP_TYPE type = {};
		D3D12_CPU_DESCRIPTOR_HANDLE startCPUHandle = {};
		D3D12_GPU_DESCRIPTOR_HANDLE startGPUHandle = {};
		INT offset = 0;
		UINT descSize = 0;
		UINT incSize = 0;

	public:
		D3D12_CPU_DESCRIPTOR_HANDLE GetStartCPUHandle() const { return startCPUHandle; }
		D3D12_GPU_DESCRIPTOR_HANDLE GetStartGPUHandle() const { return startGPUHandle; }

		bool Create(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE Type, UINT NumDescriptors, D3D12_DESCRIPTOR_HEAP_FLAGS Flags);

		template <typename T>
		bool Allocate(AppendStructuredBuffer<T>& aur);
		template <typename T>
		bool Allocate(RWStructuredBuffer<T>& rwsr);
		template <typename T>
		bool Allocate(ConstantBuffer<T>& cb);
		template <typename T>
		bool Allocate(DynamicShaderResource<T>& dsr);
		template <typename T>
		bool Allocate(StaticShaderResource<T>& ssr);
		bool Allocate(RenderTarget& rt);
        bool Allocate(Texture& at);
        bool Allocate(DepthStencil& ds);

		UINT GetOffset() const { return offset; }
		UINT GetIncrementSize() const { return incSize; }

		[[deprecated("StepOffsetはImGui初期化時、ImGui用のディスクリプタを確保するときに使用するものです。ほかの用途では使用しないようにすること。")]]
		void StepOffset(UINT size = 1) { offset += size; }
	};

	class SwapChain : public Object<IDXGISwapChain4>
	{
	public:
		bool Create(IDXGIFactory6* factory, ID3D12CommandQueue* commandQueue, HWND hwnd, DXGI_FORMAT format, UINT width, UINT height);
		bool SetHDR();

		DXGI_SWAP_CHAIN_DESC1 GetDesc() { DXGI_SWAP_CHAIN_DESC1 desc = {}; ptr->GetDesc1(&desc); return desc; }
	};

	class Blob : public Object<ID3DBlob>
	{
	public:
		ID3DBlob** ReleaseAndGetAddressOf() { return ptr.ReleaseAndGetAddressOf(); }
	};

	class RootSignature : public Object<ID3D12RootSignature>
	{
	private:
		Blob blob;

	public:
		bool Serialize(RootParameters rootParameters, StaticSamplers staticSamplers = StaticSamplers::null());

		bool Create(ID3D12Device* device);
	};

	class Shader : public Object<IDxcBlob>
	{
	public:
		bool Compile(LPCWSTR fileName, LPCWSTR entryPoint, LPCWSTR target, LPCWSTR macros = nullptr);
	};

	class GraphicsPipelineState : public Object<ID3D12PipelineState>
	{
	public:
		bool Create(
			ID3D12Device* device,
			IDxcBlob* vs,
			IDxcBlob* ps,
			InputElements inputElements,
			ID3D12RootSignature* rootSignature,
			const DXGI_FORMAT* rtvFormats,
			UINT numRenderTargets,
			D3D12_PRIMITIVE_TOPOLOGY_TYPE primitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
			const D3D12_RASTERIZER_DESC* rasterizerDesc = nullptr,
			const D3D12_BLEND_DESC* blendDesc = nullptr,
			const D3D12_DEPTH_STENCIL_DESC* depthStencilDesc = nullptr
		);
	};

	class ComputePipelineState : public Object<ID3D12PipelineState>
	{
	public:
		bool Create(
			ID3D12Device* device,
			IDxcBlob* cs,
			ID3D12RootSignature* rootSignature
		);
	};

	class MeshShaderPipelineState : public Object<ID3D12PipelineState>
	{
	public:
		bool Create(
			ID3D12Device2* device,
			IDxcBlob* as,
			IDxcBlob* ms,
			IDxcBlob* ps,
			ID3D12RootSignature* rootSignature,
			DXGI_FORMAT* rtvFormats,
			UINT numRenderTargets
		);
	};

	class DepthOnlyPipelineState : public Object<ID3D12PipelineState>
	{
	public:
		bool Create(
			ID3D12Device2* device,
			IDxcBlob* as,
			IDxcBlob* ms,
			ID3D12RootSignature* rootSignature
		);
	};

	class CommandSignature : public Object<ID3D12CommandSignature>
	{
	public:
		bool Create(ID3D12Device* device, ID3D12RootSignature* rootSignature, D3D12_INDIRECT_ARGUMENT_DESC* args, UINT argCount, UINT byteStride);
	};
	
}

#include "core/directx/DX12Object.inl"
