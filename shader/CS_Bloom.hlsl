// 参考
// soft knee に関して
// [日本語] (Knee Curve と Soft Knee) https://light11.hatenadiary.com/entry/2018/02/15/011155
// [日本語] (川瀬式グレアエフェクト(1)) https://project-asura.com/articles/d3d11/d3d11_010.html
// [日本語] (Kawase Blur) https://qiita.com/UWATechnology/items/4a7b6c72335a902103ba

#include "IN_Common.hlsli"

#define TGX 16
#define TGY 16
#define TGZ 1

SamplerState samp : register(s0);

cbuffer BloomConstantsCB : register(b1)
{
    uint mode;
    uint inputIndexA;
    uint inputIndexB;
    uint outputIndex;
    uint dstWidth;
    uint dstHeight;
    uint srcWidth;
    uint srcHeight;
    uint srcMip;
    uint dstMip;
};

cbuffer BloomParametersCB : register(b2)
{
    float intensity;
    float threshold;
    float softThreshold;
    float offsetPx;
};

float Luma(float3 c)
{
    return dot(c, float3(0.2125f, 0.7154f, 0.0721f));
}

float SoftKnee(float source)
{
    float knee = softThreshold * threshold;

    float a = min(knee * 2.0f, max(0.0f, source - threshold + knee));

    // 参考サイトは 4 * knee * 0.0001f となっているが、おそらく間違い
    float soft = (a * a) / max(4 * knee, 1e-6f);

    return max(source - threshold, soft) / max(source, 1e-4f);
}

float3 ApplyThreshold(float3 c)
{
    return c * SoftKnee(Luma(c));
}

[numthreads(TGX, TGY, TGZ)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    if (dtid.x >= dstWidth || dtid.y >= dstHeight)
        return;

    Texture2D<float4> inputTexA = ResourceDescriptorHeap[inputIndexA];
    RWTexture2D<float4> outputTex = ResourceDescriptorHeap[outputIndex];

    uint2 coord = dtid.xy;

    // mode 0: Extract
    if (mode == 0)
    {
        float3 c = inputTexA.Load(int3(coord, srcMip)).rgb;
        float3 b = ApplyThreshold(c);
        outputTex[coord] = float4(b, 1.0);
        return;
    }

    // mode 1: Downsample
    if (mode == 1)
    {
        float2 uv = (float2(coord) + 0.5f) / float2(dstWidth, dstHeight);
        float2 duv = offsetPx / float2(srcWidth, srcHeight);

        float3 c = 0.0f;
        c += inputTexA.Sample(samp, uv + float2(duv.x, duv.y)).rgb;
        c += inputTexA.Sample(samp, uv + float2(duv.x, -duv.y)).rgb;
        c += inputTexA.Sample(samp, uv + float2(-duv.x, duv.y)).rgb;
        c += inputTexA.Sample(samp, uv + float2(-duv.x, -duv.y)).rgb;

        outputTex[coord] = float4(c * 0.25f, 1.0);
        return;
    }

    // mode 2: Upsample-add (Kawase 4-tap)
    if (mode == 2)
    {
        
        float2 uv = (float2(coord) + 0.5f) / float2(dstWidth, dstHeight);
        float2 duv = offsetPx / float2(srcWidth, srcHeight);
        
        float3 up = 0.0f;
        up += inputTexA.Sample(samp, uv + float2(duv.x, duv.y)).rgb;
        up += inputTexA.Sample(samp, uv + float2(duv.x, -duv.y)).rgb;
        up += inputTexA.Sample(samp, uv + float2(-duv.x, duv.y)).rgb;
        up += inputTexA.Sample(samp, uv + float2(-duv.x, -duv.y)).rgb;
        up *= 0.25f;
        
        Texture2D<float4> inputTexB = ResourceDescriptorHeap[inputIndexB];
        float3 baseColor = inputTexB.Sample(samp, uv).rgb;
        outputTex[coord] = float4(baseColor + up, 1.0f);
        
        return;
    }

    // mode 3: Composite
    if (mode == 3)
    {
        Texture2D<float4> inputTexB = ResourceDescriptorHeap[inputIndexB];
        float3 hdr = inputTexA[coord].rgb + inputTexB[coord].rgb * intensity;
        outputTex[coord] = float4(hdr, 1.0f);
        return;
    }
}
