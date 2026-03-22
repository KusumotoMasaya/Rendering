#pragma once
#include "core/directx/DX12Object.h"
#include <DirectXMath.h>

class SkyBox
{
private:
	inline static constexpr UINT ConstantCount = 2;
	inline static DX12::RootSignature rootSignature;
	inline static DX12::GraphicsPipelineState pipelineState;

	struct Vertex
	{
		DirectX::XMFLOAT3 position;
		DirectX::XMFLOAT3 normal;
	};

	using Index = unsigned short;

	inline static DX12::VertexBuffer<Vertex> vertexBuffer;
	inline static DX12::IndexBuffer<Index> indexBuffer;

	inline static UINT skyBoxTextureIndex = static_cast<UINT>(-1);


public:
	static bool Initialize();
	static void Render(UINT backBufferIndex, DX12::CommandList& commandList);
};

