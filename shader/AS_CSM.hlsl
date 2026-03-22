#include "IN_Common.hlsli"
#include "IN_CSM.hlsli"

//------------------------------
// 画素座標でHi-Z比較（mip指定）
//------------------------------
inline bool HiZIsOccludedAtPixel(
    float2 pixelMip0, // mip0 のピクセル座標
    float depthTest, // reversed-Z: 0=far, 1=near (非線形)
    Texture2D<float2> hizTexture,
    uint hizWidth, uint hizHeight,
    uint mip
)
{
    float mipScale = exp2(-(float) mip);
    float2 mipPx = pixelMip0 * mipScale;

    float mipW = max((float) (hizWidth >> mip), 1.0f);
    float mipH = max((float) (hizHeight >> mip), 1.0f);

    if (mipPx.x < 0.0f || mipPx.y < 0.0f || mipPx.x > (mipW - 1.0f) || mipPx.y > (mipH - 1.0f))
    {
        return false;
    }

    uint2 coord = (uint2) floor(mipPx);

    float2 hizDepth = hizTexture.Load(int3(coord, mip));
    float hizMinDepth = hizDepth.x;

    float depthBiased = asfloat(min(asuint(depthTest) + (6 + mip * 3), asuint(1.0f)));

    // reversed-Z: 格納された最小深度（最も遠い）が depthTest より大きければ遮蔽。
    return (hizMinDepth >= depthBiased);
}

//------------------------------------------
// XYそれぞれで投影半径(px)を推定（楕円対応）
//------------------------------------------
inline float2 MeshletCalculateScreenRadiusPixelsXY(float4 centerVS, float radius, float2 screenSize)
{
    // X方向
    float3 pxVS = centerVS.xyz + float3(radius, 0, 0);
    float3 nxVS = centerVS.xyz - float3(radius, 0, 0);
    float4 pxC = mul(float4(pxVS, 1.0f), lightCamera.projectionMatrix);
    float4 nxC = mul(float4(nxVS, 1.0f), lightCamera.projectionMatrix);
    float2 pxN = pxC.xy / pxC.w;
    float2 nxN = nxC.xy / nxC.w;
    float2 pxP = (float2(pxN.x, -pxN.y) * 0.5f + 0.5f) * screenSize;
    float2 nxP = (float2(nxN.x, -nxN.y) * 0.5f + 0.5f) * screenSize;
    float diamX = length(pxP - nxP);

    // Y方向
    float3 pyVS = centerVS.xyz + float3(0, radius, 0);
    float3 nyVS = centerVS.xyz - float3(0, radius, 0);
    float4 pyC = mul(float4(pyVS, 1.0f), lightCamera.projectionMatrix);
    float4 nyC = mul(float4(nyVS, 1.0f), lightCamera.projectionMatrix);
    float2 pyN = pyC.xy / pyC.w;
    float2 nyN = nyC.xy / nyC.w;
    float2 pyP = (float2(pyN.x, -pyN.y) * 0.5f + 0.5f) * screenSize;
    float2 nyP = (float2(nyN.x, -nyN.y) * 0.5f + 0.5f) * screenSize;
    float diamY = length(pyP - nyP);

    return 0.5f * float2(diamX, diamY); // radius px (x,y)
}

//--------------------------------------
// Hi-Z でのオクルージョン判定（9点）
// 中心 + 上下左右 + 斜め4
//--------------------------------------
inline bool MeshletIsOccludedByHiZ(
    Bounds bounds,
    Texture2D<float2> hizTexture,
    uint hizWidth,
    uint hizHeight,
    uint hizMipCount
)
{
    float4 centerWS = float4(bounds.center, 1.0f);
    float4 centerVS4 = mul(centerWS, lightCamera.viewMatrix);
    float3 centerVS = centerVS4.xyz;

    float centerLen = length(centerVS);
    if (centerLen <= bounds.radius)
    {
        return false;
    }

    float4 centerClip = mul(centerVS4, lightCamera.projectionMatrix);
    if (centerClip.w <= 0.0f)
        return false;

    float3 dirToCamera = centerVS / centerLen;
    float3 nearestVS = centerVS - dirToCamera * bounds.radius;
    float4 nearestClip = mul(float4(nearestVS, 1.0f), lightCamera.projectionMatrix);
    if (nearestClip.w <= 0.0f)
        return false;

    // DepthStencil と同じ非線形 0..1（reversed-Z）深度で比較
    float depthTest = saturate(nearestClip.z / nearestClip.w);

    float2 centerNDC = centerClip.xy / centerClip.w;

    float2 screenSize = float2(hizWidth, hizHeight);
    float2 centerPixels = (float2(centerNDC.x, -centerNDC.y) * 0.5f + 0.5f) * screenSize;

    // 投影半径(px)をXY別に計算
    float2 rPx = MeshletCalculateScreenRadiusPixelsXY(centerVS4, bounds.radius, screenSize);

    // mip選択は大きい方の直径で
    float diameterMax = max(2.0f * rPx.x, 2.0f * rPx.y);
    diameterMax = max(diameterMax, 1.0f);

    float maxMip = (hizMipCount > 0) ? float(hizMipCount - 1) : 0.0f;
    float mipLevelBase = floor(log2(diameterMax));
    float mipLevel = clamp(mipLevelBase - 2.0f, 0.0f, maxMip);
    uint mip = (uint) mipLevel;

    // 上下左右（スクリーン座標：y+ は下方向）
    float2 offR = float2(+rPx.x, 0);
    float2 offL = float2(-rPx.x, 0);
    float2 offD = float2(0, +rPx.y);
    float2 offU = float2(0, -rPx.y);

    // 斜め4（円周寄り：sqrt(2)で正規化）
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
    // --- 1) スフィアのフラスラムカリング ---
    float4 center = float4(b.center, 1.0);
    float radius = b.radius;

    [unroll]
    for (uint i = 0; i < 6; ++i)
    {
        if (dot(lightCamera.frustumPlanes[i], center) < -radius)
        {
            return false;
        }
    }
    
    // --- 2) オクルージョンカリング ---
    Texture2D<float2> hiZTexture = ResourceDescriptorHeap[hizTextureIndex];
    
    return !MeshletIsOccludedByHiZ(
        b,
        hiZTexture,
        hizWidth,
        hizHeight,
        hizMipCount
    );
}

Bounds MakeBoundsFromGroup(MeshletGroup group)
{
    Bounds b;
    b.center = group.center;
    b.radius = group.radius;
    b.coneApex = group.center;
    b.coneAxis = group.coneAxis;
    b.coneCutoff = group.coneCutoff;
    b.cones8 = 0;
    return b;
}

[numthreads(1, 1, 1)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    StructuredBuffer<MeshletGroup> groups = ResourceDescriptorHeap[meshletGroupBufferIndex];

    Payload payload = (Payload) 0;
    uint dispatchMeshlets = 0;

    uint groupIndex = dtid.x;

    if (groupIndex < meshletGroupCount)
    {
        MeshletGroup group = groups[groupIndex];

        payload.baseMeshlet = group.baseMeshlet;
        payload.meshletCount = group.meshletCount;

        Bounds bounds = MakeBoundsFromGroup(group);
       
        bool visible = IsVisible(bounds);

        dispatchMeshlets = visible ? group.meshletCount : 0;
    }
    else
    {
        dispatchMeshlets = 0;
    }
    
    DispatchMesh(dispatchMeshlets, 1, 1, payload);
}
