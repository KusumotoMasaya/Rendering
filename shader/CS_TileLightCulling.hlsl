#include "IN_Common.hlsli"
#include "IN_Light.hlsli"
#include "IN_Camera.hlsli"

#define TGX 16
#define TGY 16
#define TGZ 1

cbuffer CameraCB : register(b1)
{
    CameraData camera;
};

cbuffer LightCullingConstantsCB : register(b2)
{
    uint pointLightCount;
    uint spotLightCount;
    uint pointLightBufferIndex;
    uint spotLightBufferIndex;
    uint tileCountBufferIndex;
    uint tilePointLightIndexBufferIndex;
    uint tileSpotLightIndexBufferIndex;
    uint tileCountX;
    uint tileCountY;
    uint tileSize;
    uint maxLightsPerTile;
}

float2 ProjectToScreen(float3 viewPosition)
{
    float2 ndc;
    ndc.x = (viewPosition.x * camera.projectionMatrix[0][0]) / viewPosition.z;
    ndc.y = (viewPosition.y * camera.projectionMatrix[1][1]) / viewPosition.z;

    float2 screen;
    screen.x = (ndc.x * 0.5f + 0.5f) * (float) scene.renderWidth;
    screen.y = (-ndc.y * 0.5f + 0.5f) * (float) scene.renderHeight;
    return screen;
}

float2 ProjectToScreenSafe(float3 viewPosition)
{
    float z = max(viewPosition.z, NearZ + 1e-3f);
    return ProjectToScreen(float3(viewPosition.x, viewPosition.y, z));
}

float ComputeScreenRadius(float3 viewPosition, float radius)
{
    float z = max(viewPosition.z, NearZ + 1e-3f);
    float radiusX = abs(radius * camera.projectionMatrix[0][0] / z) * (float) scene.renderWidth * 0.5f;
    float radiusY = abs(radius * camera.projectionMatrix[1][1] / z) * (float) scene.renderHeight * 0.5f;
    return max(radiusX, radiusY);
}

// 点ライト用（球のスクリーンAABB）
bool SphereIntersectsTile(float3 worldPosition, float radius, uint2 tileMin, uint2 tileMax)
{
    float3 viewPosition = mul(float4(worldPosition, 1.0f), camera.viewMatrix).xyz;

    // +Z前方。球がnearに届かないなら確実に寄与しない
    if (viewPosition.z + radius <= NearZ)
        return false;

    float2 screenCenter = ProjectToScreenSafe(viewPosition);
    float screenRadius = ComputeScreenRadius(viewPosition, radius);

    float2 minBound = screenCenter - screenRadius;
    float2 maxBound = screenCenter + screenRadius;

    if (maxBound.x < tileMin.x || minBound.x > tileMax.x)
        return false;
    if (maxBound.y < tileMin.y || minBound.y > tileMax.y)
        return false;
    return true;
}

// view空間で、axis（正規化済み）から直交基底を作る
void BuildOrthonormalBasis(float3 axis, out float3 u, out float3 v)
{
    float3 a = (abs(axis.z) < 0.999f) ? float3(0, 0, 1) : float3(0, 1, 0);
    u = normalize(cross(a, axis));
    v = cross(axis, u);
}

// cos から tan を復元（cosOuterAngle=cos 前提）
float TanFromCos(float cosA)
{
    cosA = saturate(cosA);
    float sinA = sqrt(saturate(1.0f - cosA * cosA));
    return sinA / max(cosA, 1e-4f);
}

// スポットライト：コーン投影AABBでタイル判定（+Z前方 / reversed-ZでもXYは同じ）
bool SpotConeIntersectsTile_Projected(SpotLightData light, uint2 tileMin, uint2 tileMax)
{
    // view 空間へ
    float3 viewPos = mul(float4(light.position, 1.0f), camera.viewMatrix).xyz;

    // direction は「ライトが照らす向き」(light -> scene)
    float3 viewDir = mul(float4(light.direction, 0.0f), camera.viewMatrix).xyz;

    float dirLen2 = dot(viewDir, viewDir);
    if (dirLen2 < 1e-8f)
        return true; // 壊れてるなら保守的に残す

    viewDir *= rsqrt(dirLen2);

    float range = max(light.radius, 0.0f);
    if (range <= 1e-6f)
        return false;

    // +Z前方。コーン軸の先端と底が両方とも z<=0 なら背面側に全てある
    float3 baseCenter0 = viewPos + viewDir * range;
    if (max(viewPos.z, baseCenter0.z) <= 1e-4f)
        return false;

    // nearより手前に全く届かないなら確実に寄与しない
    if (max(viewPos.z, baseCenter0.z) + 0.0f <= NearZ && viewPos.z + range <= NearZ)
        return false;

    // 極端に広いスポットは tan が爆発するので球カリングにフォールバック（保守的で安全）
    const float kWideSpotCos = 0.01f; // outer ≈ 89.4deg
    float cosOuter = saturate(light.cosOuterAngle);
    if (cosOuter <= kWideSpotCos)
    {
        return SphereIntersectsTile(light.position, light.radius, tileMin, tileMax);
    }

    float tanOuter = TanFromCos(cosOuter);

    // コーン底面（range先）
    float3 baseCenter = viewPos + viewDir * range;
    float baseRadius = range * tanOuter;

    // 直交基底
    float3 u, v;
    BuildOrthonormalBasis(viewDir, u, v);

    // 投影点（apex + 円周4点）
    float2 p0 = ProjectToScreenSafe(viewPos);

    float3 b0 = baseCenter + u * baseRadius;
    float3 b1 = baseCenter - u * baseRadius;
    float3 b2 = baseCenter + v * baseRadius;
    float3 b3 = baseCenter - v * baseRadius;

    float2 p1 = ProjectToScreenSafe(b0);
    float2 p2 = ProjectToScreenSafe(b1);
    float2 p3 = ProjectToScreenSafe(b2);
    float2 p4 = ProjectToScreenSafe(b3);

    float2 minB = min(p0, min(p1, min(p2, min(p3, p4))));
    float2 maxB = max(p0, max(p1, max(p2, max(p3, p4))));

    // 画面外の時は早期除外（ただし ProjectToScreenSafe が保守的なので多少の誤差は許容）
    if (maxB.x < 0.0f || minB.x > (float) (scene.renderWidth - 1))
        return false;
    if (maxB.y < 0.0f || minB.y > (float) (scene.renderHeight - 1))
        return false;

    // tile AABB overlap
    if (maxB.x < (float) tileMin.x || minB.x > (float) tileMax.x)
        return false;
    if (maxB.y < (float) tileMin.y || minB.y > (float) tileMax.y)
        return false;

    return true;
}

[numthreads(TGX, TGY, TGZ)]
void main(uint3 groupID : SV_GroupID, uint groupIndex : SV_GroupIndex)
{
    StructuredBuffer<PointLightData> pointLights = ResourceDescriptorHeap[pointLightBufferIndex];
    StructuredBuffer<SpotLightData> spotLights = ResourceDescriptorHeap[spotLightBufferIndex];

    RWStructuredBuffer<TileLightCount> tileLightCounts = ResourceDescriptorHeap[tileCountBufferIndex];
    RWStructuredBuffer<uint> tilePointLightIndices = ResourceDescriptorHeap[tilePointLightIndexBufferIndex];
    RWStructuredBuffer<uint> tileSpotLightIndices = ResourceDescriptorHeap[tileSpotLightIndexBufferIndex];

    // 1スレッド/タイル（現状設計のまま）
    if (groupIndex != 0)
        return;

    if (groupID.x >= tileCountX || groupID.y >= tileCountY)
        return;

    uint tileIndex = groupID.y * tileCountX + groupID.x;

    uint2 tileMin = uint2(groupID.xy) * tileSize;
    uint2 tileMax = min(tileMin + tileSize - 1, uint2(scene.renderWidth - 1, scene.renderHeight - 1));

    TileLightCount tileCount;
    tileCount.pointCount = 0;
    tileCount.spotCount = 0;

    // Point（球のスクリーンAABB）
    [loop]
    for (uint i = 0; i < pointLightCount; ++i)
    {
        if (tileCount.pointCount >= maxLightsPerTile)
            break;

        PointLightData light = pointLights[i];
        if (SphereIntersectsTile(light.position, light.radius, tileMin, tileMax))
        {
            tilePointLightIndices[tileIndex * maxLightsPerTile + tileCount.pointCount] = i;
            tileCount.pointCount++;
        }
    }

    // Spot（コーン投影AABB）
    [loop]
    for (uint i = 0; i < spotLightCount; ++i)
    {
        if (tileCount.spotCount >= maxLightsPerTile)
            break;

        SpotLightData light = spotLights[i];

        if (SpotConeIntersectsTile_Projected(light, tileMin, tileMax))
        {
            tileSpotLightIndices[tileIndex * maxLightsPerTile + tileCount.spotCount] = i;
            tileCount.spotCount++;
        }
    }

    tileLightCounts[tileIndex] = tileCount;
}
