#pragma once
#include "core/directx/DX12Object.h"
#include <DirectXMath.h>
#include <cstddef>

class VolumetricFogger
{
private:
    struct Parameters
    {
        float density = 0.025f;                // 0.01〜0.08 あたりで調整
        float anisoG = 0.75f;                  // 前方散乱（筋が出やすい）
        float maxDistance = 400.0f;            // 伸ばし過ぎると汚い
        float scatteringScale = 1.0f;
        UINT steps = 64u;
        float densityScatter = 0.05f;
        float densityAbsorb = 0.01f;
        float noiseWorldScale = 0.03f;
        float noiseStrength = 0.60f;
        float noiseTimeScale = 1.00f;
        float padding = 0.0f;
        float windPadding = 0.0f;
        DirectX::XMFLOAT3 windDirection = DirectX::XMFLOAT3{ 1.0f, 0.0f, 0.0f };
        float windStrength = 1.0f;
    };

    static_assert(sizeof(Parameters) == 64);
    static_assert(offsetof(Parameters, density) == 0);
    static_assert(offsetof(Parameters, anisoG) == 4);
    static_assert(offsetof(Parameters, maxDistance) == 8);
    static_assert(offsetof(Parameters, scatteringScale) == 12);
    static_assert(offsetof(Parameters, steps) == 16);
    static_assert(offsetof(Parameters, densityScatter) == 20);
    static_assert(offsetof(Parameters, densityAbsorb) == 24);
    static_assert(offsetof(Parameters, noiseWorldScale) == 28);
    static_assert(offsetof(Parameters, noiseStrength) == 32);
    static_assert(offsetof(Parameters, noiseTimeScale) == 36);
    static_assert(offsetof(Parameters, padding) == 40);
    static_assert(offsetof(Parameters, windPadding) == 44);
    static_assert(offsetof(Parameters, windDirection) == 48);
    static_assert(offsetof(Parameters, windStrength) == 60);

    inline static DX12::RenderTarget fogTarget;
    inline static DX12::RenderTarget fogVolumeTarget;
    inline static DX12::RootSignature rootSignature;
    inline static DX12::ComputePipelineState pipelineState;
    inline static DX12::ConstantBuffer<Parameters> parameters;

	inline static UINT noise3DTextureBufferIndex = static_cast<UINT>(-1);

public:
    inline static constexpr UINT ConstantCount = 17;
    inline static constexpr UINT GroupSize = 16;

    struct ParameterData
    {
        float density = 0.025f;
        float anisoG = 0.75f;
        float maxDistance = 400.0f;
        float scatteringScale = 1.0f;
        UINT steps = 64u;
        float densityScatter = 0.05f;
        float densityAbsorb = 0.01f;
        float noiseWorldScale = 0.03f;
        float noiseStrength = 0.60f;
        float noiseTimeScale = 1.00f;
        DirectX::XMFLOAT3 windDirection = DirectX::XMFLOAT3{ 1.0f, 0.0f, 0.0f };
        float windStrength = 1.0f;
    };

    static bool Initialize();
    static DX12::RenderTarget& Render(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget);

    static DX12::RenderTarget& GetFogTarget() { return fogTarget; }
	static DX12::RenderTarget& GetFogVolumeTarget() { return fogVolumeTarget; }

    static ParameterData GetParameterData();
    static void ApplyParameterData(const ParameterData& data);
};
