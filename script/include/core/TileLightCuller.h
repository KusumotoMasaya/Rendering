#pragma once
#include "core/directx/DX12Object.h"

class TileLightCuller
{
public:
	struct TileLightCount
	{
		UINT pointCount;
		UINT spotCount;
	};

private:
	inline static constexpr UINT ConstantCount = 11;
	inline static constexpr UINT TileSize = 16;
	inline static constexpr UINT MaxLightsPerTile = 256;
    inline static DX12::RootSignature rootSignature;
    inline static DX12::ComputePipelineState pipelineState;

	inline static DX12::RWStructuredBuffer<TileLightCount> tileLightCountBuffer;
	inline static DX12::RWStructuredBuffer<UINT>	tilePointLightIndexBuffer;
	inline static DX12::RWStructuredBuffer<UINT>	tileSpotLightIndexBuffer;

public:
    static bool Initialize();
    static void Cull(UINT backBufferIndex, DX12::CommandList& commandList);

	static constexpr UINT GetTileSize() { return TileSize; }
	static constexpr UINT GetMaxLightsPerTile() { return MaxLightsPerTile; }
	static DX12::RWStructuredBuffer<TileLightCount>& GetTileLightCountBuffer() { return tileLightCountBuffer; }
	static DX12::RWStructuredBuffer<UINT>& GetTilePointLightIndexBuffer() { return tilePointLightIndexBuffer; }
	static DX12::RWStructuredBuffer<UINT>& GetTileSpotLightIndexBuffer() { return tileSpotLightIndexBuffer; }
};
