#pragma once
#include "core/directx/DX12Object.h"

class GlobalIlluminator
{
private:
    inline static DX12::RenderTarget illuminateTarget;


    inline static DX12::RenderTarget rawIlluminateTarget;

    inline static DX12::RenderTarget giEighth;
    inline static DX12::RenderTarget giSixteenth;
    inline static DX12::RenderTarget giSixteenthBlur;
    inline static DX12::RenderTarget giEighthBlur;
    inline static DX12::RenderTarget giQuarterBlur;
    inline static DX12::RenderTarget giHalfBlur;

    inline static DX12::RenderTarget denoisedTarget;

    inline static DX12::RenderTarget giHistoryA;
    inline static DX12::RenderTarget giHistoryB;
    inline static bool historyPing = false;

    inline static DX12::RootSignature rootSignature;
    inline static DX12::ComputePipelineState pipelineState;

    struct Parameters
    {
        float stepSize = 0.2f;
        float maxDistance = 20.0f;
        float thickness = 0.1f;
        float tMin = 0.05f;
        UINT  maxSteps = 64;
        float normalOffset = 0.02f;
        float giIntensity = 1.0f;
        float rayMissFallback = 0.0f;
        float temporalAlpha = 0.1f;
        float temporalDepthThreshold = 0.1f;
        float _padTemporal[2] = { 0.0f, 0.0f };
    };

    inline static DX12::ConstantBuffer<Parameters> parameters;
    inline static UINT blueNoiseTextureBufferIndex = static_cast<UINT>(-1);

public:
    inline static constexpr UINT ConstantCount = 12;
    inline static constexpr UINT GroupSize = 16;

    struct ParameterData
    {
        float stepSize = 0.2f;
        float maxDistance = 20.0f;
        float thickness = 0.1f;
        float tMin = 0.05f;
        UINT  maxSteps = 64;
        float normalOffset = 0.02f;
        float giIntensity = 1.0f;
        float rayMissFallback = 0.0f;
        float temporalAlpha = 0.1f;
        float temporalDepthThreshold = 0.1f;
    };

    static bool Initialize();
    static DX12::RenderTarget& Illuminate(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget);

    static DX12::RenderTarget& GetIlluminateTarget() { return illuminateTarget; }
    static DX12::RenderTarget& GetDenoisedTarget() { return denoisedTarget; }
    static DX12::RenderTarget& GetRawIlluminateTarget() { return rawIlluminateTarget; }
    static DX12::RenderTarget& GetHistoryTarget() { return historyPing ? giHistoryB : giHistoryA; }

    // デバッグ用
    static DX12::RenderTarget& GetEighthTarget() { return giEighth; }
    static DX12::RenderTarget& GetSixteenthTarget() { return giSixteenth; }
    static DX12::RenderTarget& GetSixteenthBlurTarget() { return giSixteenthBlur; }
    static DX12::RenderTarget& GetEighthBlurTarget() { return giEighthBlur; }
    static DX12::RenderTarget& GetQuarterBlurTarget() { return giQuarterBlur; }
    static DX12::RenderTarget& GetHalfBlurTarget() { return giHalfBlur; }

    static ParameterData GetParameterData();
    static void ApplyParameterData(const ParameterData& data);
};
