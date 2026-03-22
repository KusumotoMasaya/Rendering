#pragma once

// ===== 内部モジュール =====
#include "core/directx/DX12Renderer.h"

// ===== 内部モジュール =====
#include "core/utility/hash_map.hpp"

// ===== サードパーティ =====
#include <DirectXTex.h>

// ===== 標準ライブラリ =====
#include <unordered_set>

constexpr UINT64 TextureHeapSize = 2000_MB;
constexpr UINT64 UploadHeapSize = 2000_MB;
constexpr UINT TextureCountMax = 256;

class TextureManager
{
private:
	inline static DX12::CommandAllocator commandAllocator;
	inline static DX12::CommandList commandList;

	inline static store_hash_map<std::filesystem::path, DX12::Texture*> textures;
	
	inline static std::mutex mutex;

	inline static ComPtr<ID3D12Heap> heap;
	inline static ComPtr<ID3D12Resource> uploadBuffer;

	inline static UINT64 heapOffset = 0;
	inline static UINT64 uploadHeapOffset = 0;

	inline static std::unordered_set<std::filesystem::path> loadingSet;

	inline static DX12::Texture* dummy;

	struct TextureBuffer
	{
		UINT resourceDeacriptorHeapIndex = static_cast<UINT>(-1);
		float factor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	};

	inline static DX12::StaticShaderResource<TextureBuffer> textureBuffer;

public:
	static bool Initialize();
	static void Setup();
	static void Finalize();
	static void DeleteUploadHeap();
	static UINT Load(const std::filesystem::path& path);
	static UINT LoadFromMemory(const std::filesystem::path& path, const uint8_t* data, size_t size, float factor[4]);
	static DX12::StaticShaderResource<TextureBuffer>& GetTextureBuffer() { return textureBuffer; }
};