#include "IN_Common.hlsli"
#include "IN_Default.hlsli"

#define TGX 32
#define TGY 1
#define TGZ 1

inline bool HiZIsOccludedAtPixel(
    float2 pixelMip0,
    float depthTest,
    Texture2D<float2> hizTexture,
    uint hizWidth, uint hizHeight,
    uint mip)
{
    float mipScale = exp2(-(float) mip);
    float2 mipPx = pixelMip0 * mipScale;

    float mipW = max((float) (hizWidth >> mip), 1.0f);
    float mipH = max((float) (hizHeight >> mip), 1.0f);

    float2 clamped = clamp(mipPx, 0.0f.xx, float2(mipW - 1.0f, mipH - 1.0f));
    uint2 coord = (uint2) floor(clamped);

    float2 hizDepth = hizTexture.Load(int3(coord, mip));
    float hizMinDepth = hizDepth.x;

    float depthBiased = asfloat(min(asuint(depthTest) + (4 + mip * 2), asuint(1.0f)));

    return (hizMinDepth >= depthBiased);
}

inline float2 MeshletCalculateScreenRadiusPixelsXY(float4 centerVS, float radius, float2 screenSize)
{
    float3 pxVS = centerVS.xyz + float3(radius, 0, 0);
    float3 nxVS = centerVS.xyz - float3(radius, 0, 0);
    float4 pxC = mul(float4(pxVS, 1.0f), camera.projectionMatrix);
    float4 nxC = mul(float4(nxVS, 1.0f), camera.projectionMatrix);
    float2 pxN = pxC.xy / pxC.w;
    float2 nxN = nxC.xy / nxC.w;
    float2 pxP = (float2(pxN.x, -pxN.y) * 0.5f + 0.5f) * screenSize;
    float2 nxP = (float2(nxN.x, -nxN.y) * 0.5f + 0.5f) * screenSize;
    float diamX = length(pxP - nxP);

    float3 pyVS = centerVS.xyz + float3(0, radius, 0);
    float3 nyVS = centerVS.xyz - float3(0, radius, 0);
    float4 pyC = mul(float4(pyVS, 1.0f), camera.projectionMatrix);
    float4 nyC = mul(float4(nyVS, 1.0f), camera.projectionMatrix);
    float2 pyN = pyC.xy / pyC.w;
    float2 nyN = nyC.xy / nyC.w;
    float2 pyP = (float2(pyN.x, -pyN.y) * 0.5f + 0.5f) * screenSize;
    float2 nyP = (float2(nyN.x, -nyN.y) * 0.5f + 0.5f) * screenSize;
    float diamY = length(pyP - nyP);

    return 0.5f * float2(diamX, diamY);
}

inline bool MeshletIsOccludedByHiZ(
    Bounds bounds,
    Texture2D<float2> hizTexture,
    uint hizWidth,
    uint hizHeight,
    uint hizMipCount)
{
    float4 centerWS = float4(bounds.center, 1.0f);
    float4 centerVS4 = mul(centerWS, camera.viewMatrix);
    float3 centerVS = centerVS4.xyz;

    float centerLen = length(centerVS);
    if (centerLen <= bounds.radius)
    {
        return false;
    }

    float4 centerClip = mul(centerVS4, camera.projectionMatrix);
    if (centerClip.w <= 0.0f)
        return false;

    float3 dirToCamera = centerVS / centerLen;
    float3 nearestVS = centerVS - dirToCamera * bounds.radius;
    float4 nearestClip = mul(float4(nearestVS, 1.0f), camera.projectionMatrix);
    if (nearestClip.w <= 0.0f)
        return false;

    float depthTest = saturate(nearestClip.z / nearestClip.w);

    float2 centerNDC = centerClip.xy / centerClip.w;

    float2 screenSize = float2(hizWidth, hizHeight);
    float2 centerPixels = (float2(centerNDC.x, -centerNDC.y) * 0.5f + 0.5f) * screenSize;

    float2 rPx = MeshletCalculateScreenRadiusPixelsXY(centerVS4, bounds.radius, screenSize);

    float diameterMax = max(2.0f * rPx.x, 2.0f * rPx.y);
    diameterMax = max(diameterMax, 1.0f);

    float maxMip = (hizMipCount > 0) ? float(hizMipCount - 1) : 0.0f;
    float mipLevelBase = floor(log2(diameterMax));
    float mipLevel = clamp(mipLevelBase - 1.0f, 0.0f, maxMip);
    uint mip = (uint) mipLevel;

    float2 offR = float2(+rPx.x, 0);
    float2 offL = float2(-rPx.x, 0);
    float2 offD = float2(0, +rPx.y);
    float2 offU = float2(0, -rPx.y);

    const float invSqrt2 = 0.70710678f;
    float2 d = rPx * invSqrt2;
    float2 offRU = float2(+d.x, -d.y);
    float2 offLU = float2(-d.x, -d.y);
    float2 offRD = float2(+d.x, +d.y);
    float2 offLD = float2(-d.x, +d.y);

    bool oC = HiZIsOccludedAtPixel(centerPixels, depthTest, hizTexture, hizWidth, hizHeight, mip);
    bool oR = HiZIsOccludedAtPixel(centerPixels + offR, depthTest, hizTexture, hizWidth, hizHeight, mip);
    bool oL = HiZIsOccludedAtPixel(centerPixels + offL, depthTest, hizTexture, hizWidth, hizHeight, mip);
    bool oU = HiZIsOccludedAtPixel(centerPixels + offU, depthTest, hizTexture, hizWidth, hizHeight, mip);
    bool oD = HiZIsOccludedAtPixel(centerPixels + offD, depthTest, hizTexture, hizWidth, hizHeight, mip);

    bool oRU = HiZIsOccludedAtPixel(centerPixels + offRU, depthTest, hizTexture, hizWidth, hizHeight, mip);
    bool oLU = HiZIsOccludedAtPixel(centerPixels + offLU, depthTest, hizTexture, hizWidth, hizHeight, mip);
    bool oRD = HiZIsOccludedAtPixel(centerPixels + offRD, depthTest, hizTexture, hizWidth, hizHeight, mip);
    bool oLD = HiZIsOccludedAtPixel(centerPixels + offLD, depthTest, hizTexture, hizWidth, hizHeight, mip);

    return (oC && oR && oL && oU && oD && oRU && oLU && oRD && oLD);
}

bool IsVisible(Bounds b)
{
    float4 center = float4(b.center, 1.0);
    float radius = b.radius;

    [unroll]
    for (uint i = 0; i < 6; ++i)
    {
        if (dot(camera.frustumPlanes[i], center) < -radius)
        {
            return false;
        }
    }

    Texture2D<float2> hiZTexture = ResourceDescriptorHeap[hizTextureIndex];

    bool occluded = MeshletIsOccludedByHiZ(
        b,
        hiZTexture,
        hizWidth,
        hizHeight,
        hizMipCount
    );

    return !occluded;
}

// ファイルスコープ
groupshared uint gsVertexCount;
groupshared uint gsTriangleCount;
groupshared uint gsMeshletIndex;

[outputtopology("triangle")]
[numthreads(TGX, TGY, TGZ)]
void main(
    uint3 gid : SV_GroupID,
    uint tid : SV_GroupIndex,
    in payload Payload payload,
    out vertices MS2PS verts[MAX_MESHLET_VERTICES],
    out indices uint3 tris[MAX_MESHLET_TRIANGLES])
{
    StructuredBuffer<Meshlet> meshlets = ResourceDescriptorHeap[meshletBufferIndex];
    StructuredBuffer<uint> meshletVertexIndices = ResourceDescriptorHeap[meshletVertexIndexBufferIndex];
    StructuredBuffer<MeshletTriangle> meshletTriangles = ResourceDescriptorHeap[meshletTriangleBufferIndex];
    StructuredBuffer<MeshletVertex> meshVertices = ResourceDescriptorHeap[meshVertexBufferIndex];

    if (tid == 0)
    {
        gsVertexCount = 0;
        gsTriangleCount = 0;
        gsMeshletIndex = payload.baseMeshlet + gid.x;

        if (gid.x < payload.meshletCount)
        {
            Meshlet m = meshlets[gsMeshletIndex];
            if (IsVisible(m.bounds))
            {
                uint vc = m.mesh.vertexCount;
                uint pc = m.mesh.triangleCount;

                if (pc == 0)
                    vc = 0;

                gsVertexCount = vc;
                gsTriangleCount = pc;
            }
        }
    }

    GroupMemoryBarrierWithGroupSync();

    SetMeshOutputCounts(gsVertexCount, gsTriangleCount);

    GroupMemoryBarrierWithGroupSync();

    if (gsVertexCount == 0 || gsTriangleCount == 0)
        return;

    Meshlet meshlet = meshlets[gsMeshletIndex];

    for (uint i = tid; i < gsVertexCount; i += TGX)
    {
        uint vertexIndex = meshletVertexIndices[meshlet.mesh.vertexOffset + i];
        MeshletVertex v = meshVertices[vertexIndex];

        float4 position = float4(v.position, 1.0);
        float4 viewPos = mul(position, camera.viewMatrix);
        float4 clipPos = mul(viewPos, camera.projectionMatrix);
        float4 noJitterClipPos = mul(viewPos, camera.noJitterProjectionMatrix);
        float4 prevViewPos = mul(position, camera.prevViewMatrix);
        float4 noJitterPrevClipPos = mul(prevViewPos, camera.noJitterProjectionMatrix);
        verts[i].svPos = clipPos;
        verts[i].clipPos = clipPos;
        verts[i].noJitterClipPos = noJitterClipPos;
        verts[i].noJitterPrevClipPos = noJitterPrevClipPos;
        verts[i].viewPos = viewPos.xyz;

        float3x3 V = (float3x3) camera.viewMatrix;

        float3 N = normalize(mul(v.normal, V));

        float3 T = mul(v.tangent.xyz, V);
        T = normalize(T - N * dot(N, T));
        float3 B = normalize(cross(N, T) * v.tangent.w);

        verts[i].viewNormal = N;
        verts[i].viewTangent = T;
        verts[i].viewBitangent = B;

        verts[i].uv = v.uv;

        verts[i].albedoTextureIndex = meshlet.albedoTextureIndex;
        verts[i].normalTextureIndex = meshlet.normalTextureIndex;
        verts[i].emissiveTextureIndex = meshlet.emissiveTextureIndex;
        verts[i].metallicRoughnessTextureIndex = meshlet.metallicRoughnessTextureIndex;
        verts[i].buildingID = v.buildingID;
        verts[i].windowGroupID = v.windowGroupID;
    }

    for (uint i = tid; i < gsTriangleCount; i += TGX)
    {
        MeshletTriangle t = meshletTriangles[meshlet.mesh.triangleOffset + i];
        tris[i] = uint3(t.i0, t.i1, t.i2);
    }
}
