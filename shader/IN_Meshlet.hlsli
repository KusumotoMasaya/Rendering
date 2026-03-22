#pragma once

struct Bounds
{
    float3 center;
    float radius;
    float3 coneApex;
    float3 coneAxis;
    float coneCutoff;
    int cones8;
};

struct Mesh
{
    uint vertexOffset;
    uint triangleOffset;
    uint vertexCount;
    uint triangleCount;
};

struct MeshletGroup
{
    uint baseMeshlet;
    uint meshletCount;
    float3 center;
    float radius;
    // コーン情報は保持のみ（カリングでは未使用）
    float3 coneAxis;
    float coneCutoff;
};

struct Meshlet
{
    Bounds bounds;
    Mesh mesh;
    uint albedoTextureIndex;
    uint normalTextureIndex;
    uint emissiveTextureIndex;
    uint metallicRoughnessTextureIndex;
};

struct MeshletVertex
{
    float3 position;
    float3 normal;
    float2 uv;
    float4 tangent;
    uint buildingID;
    uint windowGroupID;
};

struct MeshletTriangle
{
    uint i0;
    uint i1;
    uint i2;
};

static const uint MAX_MESHLET_VERTICES = 64;
static const uint MAX_MESHLET_TRIANGLES = 124;