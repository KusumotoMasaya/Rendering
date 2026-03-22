#pragma once
#include "core/directx/DX12Object.h"

class Reflector
{
private:
    inline static DX12::RenderTarget reflectTarget;
    inline static DX12::RootSignature rootSignature;
    inline static DX12::ComputePipelineState pipelineState;
    struct Parameters
    {
        float thickness = 0.05f;
        float stride = 0.15f;
        float traceMaxDist = 250.0f;
        float strideGrowth = 0.02f;
        float strideMax = 1.25f;
        float edgeFadePixels = 64.0f;
        float distFadeStartNorm = 0.70f;
        float distFadeEndNorm = 1.00f;
        UINT maxSteps = 384u;
        UINT binarySearchSteps = 5u;
    };
    inline static DX12::ConstantBuffer<Parameters> parameters;

public:
    inline static constexpr UINT ConstantCount = 6;
    inline static constexpr UINT GroupSize = 16;

    struct ParameterData
    {
        float thickness = 0.05f;
        float stride = 0.15f;
        float traceMaxDist = 250.0f;
        float strideGrowth = 0.02f;
        float strideMax = 1.25f;
        float edgeFadePixels = 64.0f;
        float distFadeStartNorm = 0.70f;
        float distFadeEndNorm = 1.00f;
        UINT maxSteps = 384u;
        UINT binarySearchSteps = 5u;
    };

    static bool Initialize();
    static DX12::RenderTarget& Composite(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget);
    static DX12::RenderTarget& GetReflectTarget() { return reflectTarget; }

    static ParameterData GetParameterData();
    static void ApplyParameterData(const ParameterData& data);
};
