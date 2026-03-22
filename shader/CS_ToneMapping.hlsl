// 参考
// [日本語] (ACES Filmic Tonemapping のまとめサイト) https://scrapbox.io/0b5vr/ACES_Filmic_Tonemapping
// [英語] (ACES Filmic Tone Mapping Curve の近似コード) https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/
// [日本語] (リニア色空間とsRGB色空間について) https://tech.cygames.co.jp/archives/2339/?utm_source=chatgpt.com

#include "IN_Common.hlsli"

#define TGX 16
#define TGY 16
#define TGZ 1

cbuffer ToneMappingConstantsCB : register(b1)
{
    uint inputIndex;
    uint outputIndex;
};

cbuffer ToneMappingParametersCB : register(b2)
{
    float exposureEV;
};

// ------------------------------
// Helpers
// ------------------------------
// SDR encode (linear -> sRGB)
float3 LinearToSRGB(float3 x)
{
   float3 srgb;
    srgb.r = (x.r <= 0.0031308f) ? (x.r * 12.92f) : (1.055f * pow(x.r, 1.0f / 2.4f) - 0.055f);
    srgb.g = (x.g <= 0.0031308f) ? (x.g * 12.92f) : (1.055f * pow(x.g, 1.0f / 2.4f) - 0.055f);
    srgb.b = (x.b <= 0.0031308f) ? (x.b * 12.92f) : (1.055f * pow(x.b, 1.0f / 2.4f) - 0.055f);
    return srgb;
}

float3 ACESFilm(float3 x)
{
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

[numthreads(TGX, TGY, TGZ)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    if (dtid.x >= scene.outputWidth || dtid.y >= scene.outputHeight)
        return;

    uint2 pixel = dtid.xy;

    Texture2D<float4> inputTex = ResourceDescriptorHeap[inputIndex];
    RWTexture2D<float4> outputTex = ResourceDescriptorHeap[outputIndex];

    float3 hdr = inputTex[pixel].rgb;

    float3 x = max(hdr * exp2(exposureEV), 0.0f);

    float3 tm = ACESFilm(x);

    float3 ldr = LinearToSRGB(tm);

    outputTex[pixel] = float4(ldr, 1.0);
}
