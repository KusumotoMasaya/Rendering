#pragma once

#include "IN_Camera.hlsli"

struct VS2PS
{
    float4 pos : SV_POSITION;
    float3 dir : TEXCOORD0; // キューブマップ参照方向
};

cbuffer CameraCB : register(b1)
{
    CameraData camera;
};

cbuffer SkyBoxCB : register(b2)
{
    uint textureBufferIndex;
    uint skyboxTextureIndex;
};
