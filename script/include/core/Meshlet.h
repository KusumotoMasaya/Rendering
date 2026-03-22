#pragma once
#include "third_party/meshoptimizer/meshoptimizer.h"
#include <DirectXMath.h>

struct Meshlet
{
public:
meshopt_Bounds bounds;
meshopt_Meshlet meshlet;
UINT albedoTextureIndex = static_cast<UINT>(-1);
UINT normalTextureIndex = static_cast<UINT>(-1);
UINT emissiveTextureIndex = static_cast<UINT>(-1);
UINT metallicRoughnessTextureIndex = static_cast<UINT>(-1);
};

struct MeshletGroup
{
uint32_t baseMeshlet;
uint32_t meshletCount;
DirectX::XMFLOAT3 center;
float radius;
// 将来のコーンカリング用に保持する。現在の判定では未使用。
DirectX::XMFLOAT3 coneAxis;
float coneCutoff;
};