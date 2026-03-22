#pragma once

#include "IN_Meshlet.hlsli"
#include "IN_Camera.hlsli"

struct Payload
{
    uint baseMeshlet;
    uint meshletCount;
};

struct MS2PS
{
    float4 pos : SV_Position;
};

cbuffer CameraCB : register(b1)
{
    LightCameraData lightCamera;
};

cbuffer DefaultCB : register(b2)
{
    uint meshletGroupCount;
    uint meshletGroupBufferIndex;
    uint meshletBufferIndex;
    uint meshletVertexIndexBufferIndex;
    uint meshletTriangleBufferIndex;
    uint meshVertexBufferIndex;
    uint hizTextureIndex;
    uint hizMipCount;
    uint hizWidth;
    uint hizHeight;
}
