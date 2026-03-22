#pragma once
#include <DirectXMath.h>

#include "core/directx/DX12Object.h"

class ToneMapper
{
    inline static constexpr UINT GroupSize = 16;
    inline static constexpr UINT ConstantCount = 2;
    struct Parameters
    {
        float exposureEV = -1.0f;
    };
    inline static DX12::RenderTarget toneMappingTarget;
    inline static DX12::RootSignature rootSignature;
    inline static DX12::ComputePipelineState pipelineState;
    inline static DX12::ConstantBuffer<Parameters> parameters;

public:
    static bool Initialize();
    static DX12::RenderTarget& Map(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget);
    static DX12::RenderTarget& GetToneMappingTarget() { return toneMappingTarget; }
    struct ParameterData
    {
        float exposureEV = -1.0f;
    };
    static ParameterData GetParameterData();
    static void ApplyParameterData(const ParameterData& data);
};
