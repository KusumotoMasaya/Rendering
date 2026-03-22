// Bloomer.h�iBloom�̂ݍŏ��\���j
#pragma once
#include <DirectXMath.h>
#include "core/directx/DX12Object.h"

class Bloomer
{
private:
    struct Parameters
    {
        float intensity = 0.8f;
        float threshold = 1.0f;
        float softThreshold = 0.5f;
        float offsetPx = 0.5f; // 16B align
    };

    inline static DX12::RenderTarget bloomTarget;
    inline static DX12::RenderTarget scratchTarget;
    inline static DX12::RootSignature rootSignature;
    inline static DX12::ComputePipelineState pipelineState;
    inline static DX12::ConstantBuffer<Parameters> parameters;

    inline static constexpr UINT ConstantCount = 10;
    inline static constexpr UINT GroupSize = 16;

public:
    struct ParameterData
    {
        float intensity = 0.8f;
        float threshold = 1.0f;
        float softThreshold = 0.5f;
    };

    static bool Initialize();
    static DX12::RenderTarget& Bloom(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget);
    static DX12::RenderTarget& GetBloomTarget() { return bloomTarget; }
	static DX12::RenderTarget& GetScratchTarget() { return scratchTarget; }

    static ParameterData GetParameterData();
    static void ApplyParameterData(const ParameterData& data);
};
