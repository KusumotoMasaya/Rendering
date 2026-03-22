#pragma once

#include "core/directx/DX12Object.h"
#include "core/directx/DX12Resource.h"
#include <DirectXMath.h>

class Rain
{
public:
    struct Parameters
    {
        DirectX::XMFLOAT3 gravity = DirectX::XMFLOAT3{ 0.0f, -9.8f, 0.0f };

        float windStrength = 1.0f;
        DirectX::XMFLOAT3 windDirection = DirectX::XMFLOAT3{ 1.0f, 0.0f, 0.0f };
        float windDirectionPadding = 0.0f;

        DirectX::XMFLOAT3 cameraPos = DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f };
        float fallSpeed = 18.0f;

        DirectX::XMFLOAT3 spawnHalfSize = DirectX::XMFLOAT3{ 20.0f, 12.5f, 20.0f };
        float amount = 1.0f;

        float collisionBias = 0.05f;
        float spawnWidth = 40.0f;
        float spawnDepth = 40.0f;
        float spawnHeight = 25.0f;

        float streakWidth = 0.06f;
        float streakLengthBase = 0.3f;
        float streakLengthScale = 0.015f;
        float alphaScale = 1.5f;

        float colorScale = 1.0f;
        float envAlphaScale = 0.2f;
        float envColorScale = 0.2f;
        float envTintR = 0.6f;

        float envTintG = 0.7f;
        float envTintB = 0.85f;
    };

    struct ParameterData
    {
        float amount = 1.0f;
        float spawnWidth = 40.0f;
        float spawnDepth = 40.0f;
        float spawnHeight = 25.0f;
        float fallSpeed = 18.0f;
        DirectX::XMFLOAT3 gravity = DirectX::XMFLOAT3{ 0.0f, -9.8f, 0.0f };
        float collisionBias = 0.05f;
        float streakWidth = 0.06f;
        float streakLengthBase = 0.3f;
        float streakLengthScale = 0.015f;
        float alphaScale = 1.5f;
        float colorScale = 1.0f;
        float envAlphaScale = 0.2f;
        float envColorScale = 0.2f;
        float envTintR = 0.6f;
        float envTintG = 0.7f;
        float envTintB = 0.85f;
        DirectX::XMFLOAT3 windDirection = DirectX::XMFLOAT3{ 1.0f, 0.0f, 0.0f };
        float windStrength = 1.0f;
    };

    struct Vertex
    {
        DirectX::XMFLOAT2 position;
        DirectX::XMFLOAT2 uv;
    };

	using Index = unsigned short;

    struct Particle
    {
        DirectX::XMFLOAT3 position;
        float life;
        DirectX::XMFLOAT3 velocity;
        float padding;
        UINT seed;
        UINT type;
        UINT pad0;
        UINT pad1;
    };

    constexpr static UINT MaxParticleCount = 65536;
    constexpr static UINT UpdateGroupSize = 256;

    constexpr static UINT RainConstantCount = 8;
    constexpr static UINT DrawConstantCount = 17;

    inline static DX12::RootSignature computeRootSignature;
    inline static DX12::RootSignature drawRootSignature;
    inline static DX12::ComputePipelineState computePipelineState;
    inline static DX12::GraphicsPipelineState drawPipelineState;
    inline static DX12::CommandSignature commandSignature;

	inline static ComPtr<ID3D12Resource> zeroBuffer;

    inline static DX12::AppendStructuredBuffer<Particle> particleBuffer;
    inline static DX12::AppendStructuredBuffer<UINT> aliveIndexBuffer;
    inline static DX12::AppendStructuredBuffer<UINT> indirectArgsBuffer;
    inline static DX12::ConstantBuffer<Rain::Parameters> parameters;


    inline static UINT rainPointCv0TextureIndex = 0;
    inline static UINT rainPointCv20TextureIndex = 0;
    inline static UINT rainPointCv40TextureIndex = 0;
    inline static UINT rainPointCv60TextureIndex = 0;
    inline static UINT rainPointCv80TextureIndex = 0;
    inline static UINT rainEnvCv0TextureIndex = 0;
    inline static UINT rainEnvCv20TextureIndex = 0;
    inline static UINT rainEnvCv40TextureIndex = 0;
    inline static UINT rainEnvCv60TextureIndex = 0;
    inline static UINT rainEnvCv80TextureIndex = 0;

    inline static DX12::VertexBuffer<Vertex> vertexBuffer;
    inline static DX12::IndexBuffer<Index> indexBuffer;

    static bool Initialize();
    static void Render(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget);

    static ParameterData GetParameterData();
    static void ApplyParameterData(const ParameterData& data);
};
