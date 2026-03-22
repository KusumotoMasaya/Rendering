#pragma once

// ===== 内部モジュール =====
#include "core/directx/DX12Settings.h"
#include "core/utility/Unit.h"

// ===== サードパーティ =====
#include <d3dx12.h>
#include <dxgi1_6.h>
#include <wrl.h>

// ===== 標準ライブラリ =====
#include <cassert>
#include <array>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <type_traits>
#include <utility>

using Microsoft::WRL::ComPtr;

namespace DX12
{
	class RenderTarget
	{
		friend class DescriptorHeap;
	protected:
		ComPtr<ID3D12Resource> ptr;
		std::vector<D3D12_RESOURCE_STATES> subresourceStates;

		FLOAT clearColor[4] = { 0,0,0,0 };

		UINT rtvResourceDescriptorHeapIndex = 0;
		D3D12_CPU_DESCRIPTOR_HANDLE rtvCPUHandle = {};
		D3D12_GPU_DESCRIPTOR_HANDLE rtvGPUHandle = {};

		// SRV は1個
		std::vector<UINT> srvResourceDescriptorHeapIndices{};
		std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> srvCPUHandles{};
		std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> srvGPUHandles{};

		// UAV は mip ごと
		std::vector<UINT> uavResourceDescriptorHeapIndices{};               
		std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> uavCPUHandles{};           
		std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> uavGPUHandles{};           

	public:
		bool Create(
			LPCWSTR name,
			ID3D12Device* device,
			DXGI_FORMAT format,
			UINT64 width, 
			UINT height,
			FLOAT clearColor[4],
			UINT16 mipLevels = 1,
			UINT16 arraySize = 1
		);

		bool Clone(RenderTarget& rt);

		D3D12_RESOURCE_STATES GetState(UINT subresource = 0) const 
		{
			return subresourceStates[subresource];
		}

		std::vector<D3D12_RESOURCE_STATES>& GetStates() { return subresourceStates; }

		void SetStates(D3D12_RESOURCE_STATES state, UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES) 
		{ 
			if (subresource == D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
			{
				std::fill(subresourceStates.begin(), subresourceStates.end(), state);
			}
			else
			{
				subresourceStates[subresource] = state;
			}
		}

		FLOAT* GetClearColor() { return clearColor; }
		UINT64 GetWidth() const { return ptr->GetDesc().Width; }
		UINT GetHeight() const { return ptr->GetDesc().Height; }
		UINT16 GetDepthOrArraySize() const { return ptr->GetDesc().DepthOrArraySize; }
		UINT16 GetMipLevels() const { return ptr->GetDesc().MipLevels; }
		DXGI_FORMAT GetFormat() const { return ptr->GetDesc().Format; }

		UINT RTVResourceDescriptorHeapIndex() const { return rtvResourceDescriptorHeapIndex; }
		const auto& GetRTVCPUHandle() const { return rtvCPUHandle; }
		const auto& GetRTVGPUHandle() const { return rtvGPUHandle; }

		UINT SRVResourceDescriptorHeapIndex(UINT subresource = 0) const { return srvResourceDescriptorHeapIndices[subresource]; }
		const auto& GetSRVCPUHandle(UINT subresource = 0) const { return srvCPUHandles[subresource]; }
		const auto& GetSRVGPUHandle(UINT subresource = 0) const { return srvGPUHandles[subresource]; }

		UINT UAVResourceDescriptorHeapIndex(UINT subresource = 0) const { return uavResourceDescriptorHeapIndices[subresource]; }
		const auto& GetUAVCPUHandle(UINT subresource = 0) const { return uavCPUHandles[subresource]; }
		const auto& GetUAVGPUHandle(UINT subresource = 0) const { return uavGPUHandles[subresource]; }

		ComPtr<ID3D12Resource> operator->() const { return ptr; }
		operator ID3D12Resource* () const { return ptr.Get(); }
	};

	class BackBuffer : public RenderTarget
	{
	public:
		bool Get(LPCWSTR name, IDXGISwapChain4* swapChain, UINT buffer);
	};

	class ConstantBufferBase
	{
		friend class Renderer;
	private:
		static bool Initialize(ID3D12Device* device);

	protected:
		inline static constexpr UINT64 BufferSize = 100_MB;
		static_assert(BufferSize <= 4_GB, "CBV_BUFFER_SIZE_MAX must be greater than or equal to 4 GB");
		static_assert(BufferSize % 256 == 0, "CBV_BUFFER_SIZE_MAX must be a multiple of 256 bytes");

        inline static ComPtr<ID3D12Resource> ptrs[BackBufferCount];
        inline static BYTE* mappeds[BackBufferCount];
        inline static UINT byteCounter = 0;

		ConstantBufferBase() = default;
	};

	template <typename T>
	class ConstantBuffer : public ConstantBufferBase
	{
		friend class DescriptorHeap;
	private:
		UINT sizeInBytes = 0;
		UINT byteOffset = 0;
		UINT resourceDescriptorHeapIndices[BackBufferCount] = {};
		T data{};

	public:
		ConstantBuffer() = default;
		bool Create(ID3D12Device* device);

		operator T& () { return data; }
		operator const T& () const { return data; }
		T* operator->() { return &data; }
		const T* operator->() const { return &data; }
		void operator=(const T& value) { data = value; }
		void Setup(UINT backBufferIndex) { std::memcpy(mappeds[backBufferIndex] + byteOffset, &data, sizeof(T)); }
		UINT GetSizeInBytes() const { return sizeInBytes; }
		const D3D12_GPU_VIRTUAL_ADDRESS GetGPUVirtualAddress(UINT backBufferIndex) const { return ptrs[backBufferIndex]->GetGPUVirtualAddress() + byteOffset; }
		UINT ResourceDescriptorHeapIndex(UINT backBufferIndex) const { return resourceDescriptorHeapIndices[backBufferIndex]; }
	};

	template <typename T>
	class AppendStructuredBuffer
	{
		friend class DescriptorHeap;
	private:
		ComPtr<ID3D12Resource> buffer;
		ComPtr<ID3D12Resource> counter;
		UINT numElements = 0;
		bool usesCounter = false;
		bool isRaw = false;

		D3D12_CPU_DESCRIPTOR_HANDLE srvCPUHandle = {};
		D3D12_GPU_DESCRIPTOR_HANDLE srvGPUHandle = {};
		UINT srvResourceDescriptorHeapIndex = 0;

		D3D12_CPU_DESCRIPTOR_HANDLE uavCPUHandle = {};
		D3D12_GPU_DESCRIPTOR_HANDLE uavGPUHandle = {};
		UINT uavResourceDescriptorHeapIndex = 0;

		D3D12_CPU_DESCRIPTOR_HANDLE counterSrvCPUHandle = {};
		D3D12_GPU_DESCRIPTOR_HANDLE counterSrvGPUHandle = {};
		UINT counterSrvResourceDescriptorHeapIndex = 0;

		D3D12_CPU_DESCRIPTOR_HANDLE counterUavCPUHandle = {};
		D3D12_GPU_DESCRIPTOR_HANDLE counterUavGPUHandle = {};
		UINT counterUavResourceDescriptorHeapIndex = 0;

	public:
		bool Create(ID3D12Device* device, UINT numElements, bool useCounter = true, bool raw = false);

		UINT GetNumElements() const { return numElements; }
		ID3D12Resource* GetResource() const { return buffer.Get(); }
		ID3D12Resource* GetCounterResource() const { return counter.Get(); }
		bool UsesCounter() const { return usesCounter; }

		UINT SRVResourceDescriptorHeapIndex() const { return srvResourceDescriptorHeapIndex; }
		UINT UAVResourceDescriptorHeapIndex() const { return uavResourceDescriptorHeapIndex; }
		UINT CounterSRVResourceDescriptorHeapIndex() const { return counterSrvResourceDescriptorHeapIndex; }
		UINT CounterUAVResourceDescriptorHeapIndex() const { return counterUavResourceDescriptorHeapIndex; }

		const D3D12_CPU_DESCRIPTOR_HANDLE& GetSRVCPUHandle() const { return srvCPUHandle; }
		const D3D12_GPU_DESCRIPTOR_HANDLE& GetSRVGPUHandle() const { return srvGPUHandle; }
		const D3D12_CPU_DESCRIPTOR_HANDLE& GetUAVCPUHandle() const { return uavCPUHandle; }
		const D3D12_GPU_DESCRIPTOR_HANDLE& GetUAVGPUHandle() const { return uavGPUHandle; }
		const D3D12_CPU_DESCRIPTOR_HANDLE& GetCounterSRVCPUHandle() const { return counterSrvCPUHandle; }
		const D3D12_GPU_DESCRIPTOR_HANDLE& GetCounterSRVGPUHandle() const { return counterSrvGPUHandle; }
		const D3D12_CPU_DESCRIPTOR_HANDLE& GetCounterUAVCPUHandle() const { return counterUavCPUHandle; }
		const D3D12_GPU_DESCRIPTOR_HANDLE& GetCounterUAVGPUHandle() const { return counterUavGPUHandle; }
	};

	class RWStructuredBufferBase
	{
		friend class Renderer;
	protected:
		inline static constexpr UINT64 BufferSize = 100_MB;
		inline static UINT64 offset = 0;
		inline static ComPtr<ID3D12Heap> heap = {};

		static bool Initialize(ID3D12Device* device);
	};

	template <typename T>
	class RWStructuredBuffer : RWStructuredBufferBase
	{
		friend class DescriptorHeap;
	private:
		ComPtr<ID3D12Resource> ptr;
		UINT numElements = 0;
		UINT srvResourceDescriptorHeapIndex = 0;
		UINT uavResourceDescriptorHeapIndex = 0;
		D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;

	public:
		bool Create(UINT numElements);

		D3D12_RESOURCE_STATES GetState() const { return state; }
		void SetState(D3D12_RESOURCE_STATES state) { this->state = state; }

		UINT GetNumElements() const { return numElements; }
		UINT SRVResourceDescriptorHeapIndex() const { return srvResourceDescriptorHeapIndex; }
		UINT UAVResourceDescriptorHeapIndex() const { return uavResourceDescriptorHeapIndex; }

		operator ID3D12Resource*() const { return ptr.Get(); }
	};

	class DynamicShaderResourceBase
	{
		friend class Renderer;
	private:
		static bool Initialize(ID3D12Device* device);

	protected:
		DynamicShaderResourceBase() = default;

		inline static constexpr UINT64 BufferSize = 100_MB;
		inline static ComPtr<ID3D12Resource> ptrs[BackBufferCount];
		inline static BYTE* mappeds[BackBufferCount];
		inline static UINT64 byteCounter = 0;
		inline static UINT bufferCount = 0;
	};

	/// @brief 頻繁に更新されるシェーダーリソース
	/// @tparam T リソースの型
	template <typename T>
	class DynamicShaderResource : public DynamicShaderResourceBase
	{
		static_assert(sizeof(T) % 4 == 0, "DynamicShaderResource element size (sizeof(T)) must be a multiple of 4 bytes");

		friend class DescriptorHeap;
	private:
		UINT stride = 0;
		UINT numElements = 0;
		UINT64 byteOffset = 0;
		std::vector<T> data;
		UINT resourceDescriptorHeapIndices[BackBufferCount] = {};

	public:
		bool Create(UINT numElements, UINT stride = 0);

		DynamicShaderResource& operator=(const std::vector<T>& values)
		{
			if (values.size() > numElements) {
				assert("GPUUploadShaderResource size mismatch.");
				return *this;
			}

			std::copy(values.begin(), values.end(), data.begin());
			if (values.size() < data.size())
			{
				std::fill(data.begin() + values.size(), data.end(), T{});
			}

			return *this;
		}

		T& operator[](size_t i)
		{
			if (i >= numElements) {
				assert("GPUUploadShaderResource index out of range.");
				return data[0]; // 例外処理として最初の要素を返す
			}

			return data[i];
		}

		std::vector<T>* operator->() { return data; }

		void Setup(UINT backBufferIndex)
		{
			if (stride == 0)
			{
				std::memcpy(mappeds[(backBufferIndex) % BackBufferCount] + byteOffset, data.data(), numElements * sizeof(T));
			}
			{
				UINT totalSize = numElements * stride;
				std::vector<BYTE> tempData(totalSize);
				for (UINT i = 0; i < numElements; ++i)
				{
					std::memcpy(
						tempData.data() + i * stride,
						reinterpret_cast<const BYTE*>(&data[i]),
						stride
					);
				}

				// mappeds には一気にコピー
				std::memcpy(
					mappeds[backBufferIndex % BackBufferCount] + byteOffset,
					tempData.data(),
					totalSize
				);
			}
		}

		UINT GetNumElements() const { return numElements; }
		UINT ResourceDescriptorHeapIndex(UINT currentBackBufferIndex) const { return resourceDescriptorHeapIndices[currentBackBufferIndex]; }

	};

	class StaticShaderResourceBase
	{
		friend class Renderer;
	private:
		static bool Initialize(ID3D12Device* device);

	protected:
		StaticShaderResourceBase() = default;

		inline static constexpr UINT64 BufferSize = 1_GB;
		inline static ComPtr<ID3D12Resource> ptr = nullptr;
		inline static BYTE* mapped = nullptr;
		inline static UINT64 byteCounter = 0;
	};

	/// @brief 静的なシェーダーリソース
	/// @tparam T リソースの型
	template <typename T>
	class StaticShaderResource : public StaticShaderResourceBase
	{
		friend class DescriptorHeap;
	private:
		UINT64 byteOffset = 0;	// このリソースの開始オフセット
		UINT numElements = 0;
		UINT resourceDescriptorHeapIndex = 0;

		size_t elementOffset = 0;	// どれだけの要素を追加済みか

	public:
		bool Create(UINT numElements);

		StaticShaderResource& operator=(const std::vector<T>& values)
		{
			if (values.size() != numElements) {
				assert("StaticShaderResource size mismatch.");
				return *this;
			}

			std::memcpy(mapped + byteOffset, values.data(), numElements * sizeof(T));
			return *this;
		}

		void Add(const T& value)
		{
			if (elementOffset >= static_cast<size_t>(numElements))
			{
				assert(false && "StaticShaderResource::Add called with no remaining capacity.");
				return;
			}

			const size_t remaining = static_cast<size_t>(numElements) - elementOffset;
			if (1 > remaining)
			{
				assert(false && "StaticShaderResource capacity exceeded.");
				return;
			}

			std::memcpy(
				mapped + static_cast<size_t>(byteOffset) + elementOffset * sizeof(T),
				&value,
				sizeof(T));

			++elementOffset;
		}

		void Add(const std::vector<T>& values)
		{
			if (values.empty())
			{
				return;
			}

			if (elementOffset >= static_cast<size_t>(numElements))
			{
				assert(false && "StaticShaderResource::Add called with no remaining capacity.");
				return;
			}

			const size_t remaining = static_cast<size_t>(numElements) - elementOffset;
			if (values.size() > remaining)
			{
				assert(false && "StaticShaderResource capacity exceeded.");
				return;
			}

			std::memcpy(
				mapped + static_cast<size_t>(byteOffset) + elementOffset * sizeof(T),
				values.data(),
				values.size() * sizeof(T));

			elementOffset += values.size();
		}

		D3D12_GPU_VIRTUAL_ADDRESS GetGPUVirtualAddress() const
		{
			return ptr->GetGPUVirtualAddress() + byteOffset;
		}

		UINT GetNumElements() const { return numElements; }
		UINT ResourceDescriptorHeapIndex() const { return resourceDescriptorHeapIndex;	 }
	};

	class Texture
	{
		friend class DescriptorHeap;
	private:
		inline static UINT counter = 0;
		std::string					name;
		ComPtr<ID3D12Resource>      ptr;      // PlacedResource
		UINT64                      heapOffset;    // PlacedResource のオフセット
		UINT						textureIndex = counter++;
		UINT                        resourceDescriptorHeapIndex = 0;
		D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = {};

	public:
		Texture(std::string name, const ComPtr<ID3D12Resource>& ptr, const UINT64 heapOffset) : name(name), ptr(ptr), heapOffset(heapOffset) {}

		ComPtr<ID3D12Resource> operator->() const { return ptr; }
		operator ID3D12Resource* () const { return ptr.Get(); }

		auto GetName() const { return name; }
		UINT GetTextureIndex() const { return textureIndex; }
		UINT ResourceDescriptorHeapIndex() const { return resourceDescriptorHeapIndex; }
		D3D12_GPU_DESCRIPTOR_HANDLE GetGPUHandle() const { return gpuHandle; }

		UINT64	GetWidth()  const { return ptr->GetDesc().Width; }
		UINT	GetHeight() const { return ptr->GetDesc().Height; }
	};

	class DepthStencil
	{
		friend class DescriptorHeap;
	private:
		ComPtr<ID3D12Resource> ptr;
		std::vector<D3D12_RESOURCE_STATES> subresourceStates;

		// SRV
		std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> srvCPUHandles;
		std::vector<UINT> srvResourceDescriptorHeapIndices;

		// DSV
		std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> dsvCPUHandles;
		std::vector<UINT> dsvResourceDescriptorHeapIndices;

	public:
		bool Create(
			LPCWSTR name, 
			ID3D12Device* device,
			UINT64 width,
			UINT height,
			UINT16 arraySize = (UINT16)1u,
			FLOAT clearColor = 1.0f
		);

		D3D12_RESOURCE_STATES GetState(UINT subresource = 0) const
		{
			return subresourceStates[subresource];
		}

		std::vector<D3D12_RESOURCE_STATES>& GetStates() { return subresourceStates; }

		void SetStates(D3D12_RESOURCE_STATES state, UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
		{
			if (subresource == D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
			{
				std::fill(subresourceStates.begin(), subresourceStates.end(), state);
			}
			else
			{
				subresourceStates[subresource] = state;
			}
		}

		UINT64 GetWidth()  const { return ptr->GetDesc().Width; }
		UINT   GetHeight() const { return ptr->GetDesc().Height; }
		UINT16 GetDepthOrArraySize() const { return ptr->GetDesc().DepthOrArraySize; }

		// SRV
		const D3D12_CPU_DESCRIPTOR_HANDLE& GetSRVCPUHandle(UINT slice = 0) const { return srvCPUHandles[slice]; }
		UINT SRVResourceDescriptorHeapIndex(UINT slice = 0) const { return srvResourceDescriptorHeapIndices[slice]; }

		// DSV（slice指定。CSM用途なら必ずsliceを渡す）
		const D3D12_CPU_DESCRIPTOR_HANDLE& GetDSVCPUHandle(UINT slice = 0) const { return dsvCPUHandles[slice]; }
		UINT DSVResourceDescriptorHeapIndex(UINT slice = 0) const { return dsvResourceDescriptorHeapIndices[slice]; }

		ComPtr<ID3D12Resource> operator->() const { return ptr; }
		operator ID3D12Resource*() const { return ptr.Get(); }
	};

	class VertexBufferBase
	{
		friend class Renderer;
	private:
		static bool Initialize(ID3D12Device* device);

	protected:
		inline static constexpr UINT64 BufferSize = 100_MB;

		inline static ComPtr<ID3D12Resource> ptr = nullptr;
		inline static BYTE* mapped = nullptr;
		inline static UINT64 byteCounter = 0;
	};

	template <typename T>
	class VertexBuffer : public VertexBufferBase
	{
	private:
		D3D12_VERTEX_BUFFER_VIEW view = {};
		UINT64 byteOffset = 0;
		UINT size = 0;

	public:
		bool Create(UINT size);

		template <size_t N>
		VertexBuffer& operator=(const T(&values)[N])
		{ 	
			Debug::Assert(N == size, "Vertex count mismatch");
			std::memcpy(mapped + byteOffset, values, view.SizeInBytes);
			return *this;
		}

		VertexBuffer& operator=(const std::vector<T>& values) 
		{
			Debug::Assert(values.size() == size, "Vertex count mismatch");
			std::memcpy(mapped + byteOffset, values.data(), view.SizeInBytes);
			return *this; 
		}

		const D3D12_VERTEX_BUFFER_VIEW& View() const { return view; }
		UINT Size() const { return size; }
	};

	class IndexBufferBase
	{
		friend class Renderer;
	private:
		static bool Initialize(ID3D12Device* device);

	protected:
		inline static constexpr UINT64 BufferSize = 100_MB;

		inline static ComPtr<ID3D12Resource> ptr = nullptr;
		inline static BYTE* mapped = nullptr;
		inline static UINT64 byteCounter = 0;
	};

	template <typename T>
	class IndexBuffer : public IndexBufferBase
	{
	private:
		D3D12_INDEX_BUFFER_VIEW view = {};
		UINT64 byteOffset = 0;
		UINT size = 0;

	public:
		bool Create(ID3D12Device* device, UINT size);

		template <size_t N>
		IndexBuffer& operator=(const T(&values)[N])
		{ 	
			Debug::Assert(N == size, "Index count mismatch");
			std::memcpy(mapped + byteOffset, values, view.SizeInBytes);
			return *this;
		}

		IndexBuffer& operator=(const std::vector<T>& values) 
		{
			Debug::Assert(values.size() == size, "Index count mismatch");
			std::memcpy(mapped + byteOffset, values.data(), view.SizeInBytes);
			return *this; 
		}

		const D3D12_INDEX_BUFFER_VIEW& View() const { return view; }
		UINT Size() const { return size; }
	};

}

#include "core/directx/DX12Resource.inl"
