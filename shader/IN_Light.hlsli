#pragma once

static const uint CascadeCount = 3;

struct Cascade
{
    row_major float4x4 lightViewMatrix;
    row_major float4x4 lightProjectionMatrix;
    float splitNear;
    float splitFar;
    float2 padding;
};

struct PointLightData
{
    float3 position;
    float radius;
    float3 color;
    float intensity;
};

struct SpotLightData
{
    float3 position;
    float radius;
    float3 direction;
    float cosOuterAngle;
    float3 color;
    float intensity;
};

struct DirectionalLightData
{
    float3 direction;
    float intensity;
    float3 color;
    uint csmResourceDescriptorHeapIndex;
    Cascade cascades[CascadeCount];
};

struct AmbientLightData
{
    float3 color;
    float intensity;
};

struct TileLightCount
{
    uint pointCount;
    uint spotCount;
};
