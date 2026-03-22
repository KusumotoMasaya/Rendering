#pragma once
#include "core/directx/DX12Object.h"

class DeferredLighter
{
private:
    inline static constexpr UINT ConstantCount = 20;
    inline static constexpr UINT GroupSize = 16;
    inline static DX12::RenderTarget lightingTarget;
    inline static DX12::RootSignature rootSignature;
    inline static DX12::ComputePipelineState pipelineState;

	inline static UINT diffuseHDRTextureBufferIndex = static_cast<UINT>(-1);
	inline static UINT specularHDRTextureBufferIndex = static_cast<UINT>(-1);
	inline static UINT brdfTextureBufferIndex = static_cast<UINT>(-1);

public:
    static bool Initialize();
    static DX12::RenderTarget& Lighting(UINT backBufferIndex, DX12::CommandList& commandList);
    static DX12::RenderTarget& GetLightingTarget() { return lightingTarget; }
};
