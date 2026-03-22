#pragma once
#include "core/directx/DX12Object.h"

class HiZBuilder
{
private:
	inline static constexpr UINT ConstantCount = 10;
        inline static constexpr UINT GroupSize = 16;
        inline static DX12::RootSignature rootSignature;
        inline static DX12::ComputePipelineState pipelineState;

public:
        static void Initialize();
        static void Build(UINT backBufferIndex, DX12::DepthStencil& depthStencil, DX12::RenderTarget& hiZTexture, DX12::CommandList& commandList);

};

