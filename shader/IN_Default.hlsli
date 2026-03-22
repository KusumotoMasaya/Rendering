#pragma once

#include "IN_Meshlet.hlsli"
#include "IN_Texture.hlsli"
#include "IN_Camera.hlsli"

struct Payload
{
    uint baseMeshlet;
    uint meshletCount;
};

struct MS2PS
{
    float4 svPos : SV_Position;
    float4 clipPos : CLIPPOSITION0;
    float4 noJitterClipPos : CLIPPOSITION1;
    float4 noJitterPrevClipPos : PREVCLIPPOSITION0;
    float3 viewPos : VIEWPOSITION0;
    float3 viewNormal : VIEWNORMAL0;
    float3 viewTangent : VIEWTANGENT0;
    float3 viewBitangent : VIEWBITANGENT0;
    float2 uv : TEXCOORD0;
    nointerpolation uint albedoTextureIndex : TEXCOORD1;
    nointerpolation uint normalTextureIndex : TEXCOORD2;
    nointerpolation uint emissiveTextureIndex : TEXCOORD3;
    nointerpolation uint metallicRoughnessTextureIndex : TEXCOORD4;
    nointerpolation uint buildingID : TEXCOORD5;
    nointerpolation uint windowGroupID : TEXCOORD6;
};

cbuffer CameraCB : register(b1)
{
    CameraData camera;
};

cbuffer DefaultCB : register(b2)
{
    uint textureBufferIndex;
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
    uint interiorBufferIndex;
}
