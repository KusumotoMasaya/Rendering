// 参考
// [日本語] (オクルージョンカリングについての画像付き解説) https://darakemonodarake.hatenablog.jp/entry/2014/12/17/000422

#include "IN_Common.hlsli"

#define TGX 16
#define TGY 16
#define TGZ 1

cbuffer HiZConstantsCB : register(b1)
{
    uint srcTextureIndex;
    uint dstTextureIndex;
    uint srcSlice;
    uint srcWidth;
    uint srcHeight;
    uint dstWidth;
    uint dstHeight;
    uint useDepth;
    uint isOddSrcWidth;
    uint isOddSrcHeight;
};

[numthreads(TGX, TGY, TGZ)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    if (dtid.x >= dstWidth || dtid.y >= dstHeight)
    {
        return;
    }

    Texture2DArray<float2> srcTexture = ResourceDescriptorHeap[srcTextureIndex];
    RWTexture2D<float2> dstTexture = ResourceDescriptorHeap[dstTextureIndex];

    uint2 destCoord = dtid.xy;
    uint2 baseCoord = (useDepth == 1) ? destCoord : destCoord * 2;

    uint srcW = max(srcWidth, 1u);
    uint srcH = max(srcHeight, 1u);
    uint2 srcClamp = uint2(srcW - 1u, srcH - 1u);

    // mip0 はハードウェア DepthStencil の値をそのままコピー（フィルタリングなし）
    if (useDepth == 1)
    {
        float depth = srcTexture.Load(int4(baseCoord, srcSlice, 0)).r;
        dstTexture[destCoord] = float2(depth, depth);
        return;
    }

    const uint2 offsets[4] =
    {
        uint2(0, 0),
        uint2(1, 0),
        uint2(0, 1),
        uint2(1, 1)
    };

    // reversed-Z で利用するため、最小（最遠）と最大（最も手前）の両方を保持する
    float minDepth = 1.0f;
    float maxDepth = 0.0f;
    [unroll]
    for (uint i = 0; i < 4; ++i)
    {
        uint2 sampleCoord = baseCoord + offsets[i];
        sampleCoord = min(sampleCoord, srcClamp);
        float2 sampleDepth = srcTexture.Load(int4(sampleCoord, srcSlice, 0));

        minDepth = min(minDepth, sampleDepth.x);
        maxDepth = max(maxDepth, sampleDepth.y);
    }

    if (isOddSrcWidth && dtid.x == dstWidth - 1)
    {
        const uint2 offsets[2] =
        {
            uint2(2, 0),
            uint2(2, 1)
        };
        
        [unroll]
        for (uint i = 0; i < 2; ++i)
        {
            uint2 sampleCoord = baseCoord + offsets[i];
            sampleCoord = min(sampleCoord, srcClamp);
            float2 sampleDepth = srcTexture.Load(int4(sampleCoord, srcSlice, 0));

            minDepth = min(minDepth, sampleDepth.x);
            maxDepth = max(maxDepth, sampleDepth.y);
        }
    }

    if (isOddSrcHeight && dtid.y == dstHeight - 1)
    {
        const uint2 offsets[2] =
        {
            uint2(0, 2),
            uint2(1, 2)
        };
        
        [unroll]
        for (uint i = 0; i < 2; ++i)
        {
            uint2 sampleCoord = baseCoord + offsets[i];
            sampleCoord = min(sampleCoord, srcClamp);
            float2 sampleDepth = srcTexture.Load(int4(sampleCoord, srcSlice, 0));

            minDepth = min(minDepth, sampleDepth.x);
            maxDepth = max(maxDepth, sampleDepth.y);
        }
    }

    if (isOddSrcWidth && isOddSrcHeight && (dtid.x == dstWidth - 1 && dtid.y == dstHeight - 1))
    {
        const uint2 offsets[1] =
        {
            uint2(2, 2)
        };
        
        [unroll]
        for (uint i = 0; i < 1; ++i)
        {
            uint2 sampleCoord = baseCoord + offsets[i];
            sampleCoord = min(sampleCoord, srcClamp);
            float2 sampleDepth = srcTexture.Load(int4(sampleCoord, srcSlice, 0));

            minDepth = min(minDepth, sampleDepth.x);
            maxDepth = max(maxDepth, sampleDepth.y);
        }
    }

    dstTexture[destCoord] = float2(minDepth, maxDepth);
}
