// 参考
// 実装に関して
// [日本語]（UnityでRayｍarchingを用いてVolumetricFogを実装する）https://zenn.dev/minaduki/articles/ab9b6aa709b6fa
// [英語] (Noise Generator) https://noisegen.bubblebirdstudio.com/

#include "IN_Common.hlsli"
#include "IN_Camera.hlsli"
#include "IN_Light.hlsli"
#include "IN_Texture.hlsli"

#define TGX 16
#define TGY 16
#define TGZ 1

cbuffer CameraCB : register(b1)
{
    CameraData camera;
};

cbuffer VolumetricConstantsCB : register(b2)
{
    uint mode;
    uint inputIndexA;
    uint inputIndexB;
    uint outputIndex;

    uint pointLightBufferIndex;
    uint pointLightCount;

    uint spotLightBufferIndex;
    uint spotLightCount;

    uint tileLightCountBufferIndex;
    uint tilePointLightIndexBufferIndex;
    uint tileSpotLightIndexBufferIndex;

    uint tileCountX;
    uint tileCountY;
    uint tileSize;
    uint maxLightsPerTile;
    
    uint textureBufferIndex;
    uint noise3DTextureBufferIndex;
};

cbuffer VolumetricParametersCB : register(b3)
{
    float density;
    float anisoG;
    float maxDistance;
    float scatteringScale;
    uint stepCount;
    float densityScatter;
    float densityAbsorb;
    float noiseWorldScale;
    float noiseStrength;
    float noiseTimeScale;
    float2 windPadding;
    float3 windDir;
    float windStrength;
};

SamplerState samp : register(s0);

float3 ReconstructViewPosition(uint2 pixel, float viewZ)
{
    float2 uv = (pixel + 0.5f) / float2(scene.renderWidth, scene.renderHeight);

    float2 ndc;
    ndc.x = uv.x * 2.0f - 1.0f;
    ndc.y = 1.0f - uv.y * 2.0f;

    float3 viewPos;
    viewPos.x = ndc.x * viewZ / camera.noJitterProjectionMatrix[0][0];
    viewPos.y = ndc.y * viewZ / camera.noJitterProjectionMatrix[1][1];
    viewPos.z = viewZ;
    return viewPos;
}

uint HashU32(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

float Hash01(uint2 p, uint seed)
{
    uint h = HashU32(p.x ^ HashU32(p.y + 0x9e3779b9u + seed * 0x85ebca6bu));
    return (h & 0x00FFFFFFu) / 16777216.0f; // [0,1)
}

float HGPhase(float cosTheta, float g)
{
    float gg = clamp(g, -0.99f, 0.99f);
    float g2 = gg * gg;

    float denom = 1.0f + g2 - 2.0f * gg * cosTheta;
    denom = max(denom, 1e-6f);

    float inv = rsqrt(denom);
    float inv3 = inv * inv * inv;

    return (1.0f - g2) * inv3 * (1.0f / (4.0f * PI));
}
float DensityMaskFromNoiseTex3D(Texture3D<float> noiseTex, float3 worldPos, float timeSeconds)
{
    float3 p = worldPos * max(noiseWorldScale, 1e-6f);

    float3 wdir = windDir;
    wdir = (dot(wdir, wdir) > 1e-6f) ? normalize(wdir) : float3(1, 0, 0);
    p += wdir * (timeSeconds * windStrength);

    // 少し縦漂い
    p += float3(0.0f, 0.35f, 0.0f) * (timeSeconds * windStrength * 0.2f);

    // 0..1 に折り返し
    float3 uvw = frac(p);
    
    float n = noiseTex.SampleLevel(samp, uvw, 0);
    
    float m = 1.0f + (n * 2.0f - 1.0f) * noiseStrength;
    return clamp(m, 0.0f, 2.0f);
}

float Luma(float3 c)
{
    return dot(c, float3(0.2125f, 0.7154f, 0.0721f));
}

[numthreads(TGX, TGY, TGZ)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    // mode 0: half-res fog build
    if (mode == 0)
    {
        if (dtid.x >= scene.renderWidth || dtid.y >= scene.renderHeight)
            return;

        uint2 pixel = dtid.xy;

        float2 renderSize = float2(scene.renderWidth, scene.renderHeight);
        float2 outputSize = float2(scene.outputWidth, scene.outputHeight);

        // half -> full（比率写像）
        float2 scale = outputSize / renderSize;
        uint2 fullPix = uint2((float2(pixel) + 0.5f) * scale);
        fullPix = min(fullPix, renderSize - 1);

        Texture2D<float> depthTex = ResourceDescriptorHeap[inputIndexA];
        float viewZ = depthTex.Load(int3(pixel, 0));

        float endViewZ = (viewZ < 1e-6f) ? max(maxDistance, 0.0f) : min(viewZ, max(maxDistance, 0.0f));

        // view ray dir
        float3 viewPosZ1 = ReconstructViewPosition(pixel, 1.0f);
        float3 viewDir = normalize(viewPosZ1); // view space

        float endT = endViewZ / max(viewDir.z, 1e-4f);
        float dt = endT / (float) max(stepCount, 1u);

        // jitter
        float j = Hash01(pixel, scene.frameIndex);
        float t = dt * j;

        float3 worldCameraPos = mul(float4(0.0f, 0.0f, 0.0f, 1.0f), camera.invViewMatrix).xyz;
        float3 worldDir = mul(viewDir, (float3x3) camera.invViewMatrix);
        
        float3 worldPos = worldCameraPos + worldDir * t;
        float curViewZ = viewDir.z * t;
        
        float3 worldStep = worldDir * dt;
        float viewZStep = viewDir.z * dt;

        // 点→カメラ（位相関数用）
        float3 V = -worldDir;

        float3 accum = 0.0.xxx;
        float trans = 1.0f;

        StructuredBuffer<PointLightData> pointLights = ResourceDescriptorHeap[pointLightBufferIndex];
        StructuredBuffer<SpotLightData> spotLights = ResourceDescriptorHeap[spotLightBufferIndex];
        StructuredBuffer<TileLightCount> tileLightCounts = ResourceDescriptorHeap[tileLightCountBufferIndex];
        StructuredBuffer<uint> tilePointLightIndices = ResourceDescriptorHeap[tilePointLightIndexBufferIndex];
        StructuredBuffer<uint> tileSpotLightIndices = ResourceDescriptorHeap[tileSpotLightIndexBufferIndex];
        StructuredBuffer<TextureData> textureBuffer = ResourceDescriptorHeap[textureBufferIndex];
        TextureData noise3DTextureBuffer = textureBuffer[noise3DTextureBufferIndex];
        Texture3D<float> noise3DTex = ResourceDescriptorHeap[noise3DTextureBuffer.descriptorHeapIndex];
        RWTexture2D<float4> outputTex = ResourceDescriptorHeap[outputIndex];

        uint tileX = min(pixel.x / tileSize, tileCountX - 1);
        uint tileY = min(pixel.y / tileSize, tileCountY - 1);
        uint tileIndex = tileY * tileCountX + tileX;
        TileLightCount tileCounts = tileLightCounts[tileIndex];
        if (tileCounts.pointCount == 0 && tileCounts.spotCount == 0)
        {
            outputTex[pixel] = float4(0.0f, 0.0f, 0.0f, 0.0f);
            return;
        }

        float timeSeconds = scene.elapsedTime * max(noiseTimeScale, 0.0f);

        [loop]
        for (uint i = 0; i < stepCount; ++i)
        {
            if (curViewZ > endViewZ)
                break;

            float3 stepScatter = 0.0.xxx;
            float3 stepLight = 0.0.xxx;

            // Point
            [loop]
            for (uint pi = 0; pi < min(tileCounts.pointCount, maxLightsPerTile); ++pi)
            {
                uint pointIndex = tilePointLightIndices[tileIndex * maxLightsPerTile + pi];
                if (pointIndex >= pointLightCount)
                    continue;

                PointLightData p = pointLights[pointIndex];

                float3 toLight = p.position - worldPos;
                float dist = length(toLight);

                if (dist <= 1e-4f || dist > p.radius)
                    continue;

                float3 L = toLight / dist; // 点→光

                float attenuation = saturate(1.0f - dist / p.radius);
                float intensity = p.intensity * attenuation * attenuation;

                float cosTheta = dot(L, V);
                float phase = HGPhase(cosTheta, anisoG);

                // 影なし
                stepScatter += p.color * intensity * phase;
                stepLight += p.color * intensity;
            }

            // Spot
            [loop]
            for (uint si = 0; si < min(tileCounts.spotCount, maxLightsPerTile); ++si)
            {
                uint spotIndex = tileSpotLightIndices[tileIndex * maxLightsPerTile + si];
                if (spotIndex >= spotLightCount)
                    continue;

                SpotLightData s = spotLights[spotIndex];

                float3 toLight = s.position - worldPos;
                float dist = length(toLight);

                if (dist <= 1e-4f || dist > s.radius)
                    continue;

                float3 L = toLight / dist; // 点→光
                float3 spotDir = normalize(s.direction);

                float cosThetaSpot = dot(-L, spotDir);
                float cosOuter = s.cosOuterAngle;

                if (cosThetaSpot <= cosOuter)
                    continue;

                float cone = saturate((cosThetaSpot - cosOuter) / max(1.0f - cosOuter, 1e-3f));

                float attenuation = saturate(1.0f - dist / s.radius);
                float intensity = s.intensity * attenuation * attenuation * cone * cone;

                float cosTheta = dot(L, V);
                float phase = HGPhase(cosTheta, anisoG);

                stepScatter += s.color * intensity * phase;
                stepLight += s.color * intensity;
            }
            
            // その点がどれだけ照らされてるか（線形輝度）
            float illum = Luma(stepLight);
            float th = max(density, 0.0f);
            float lm = saturate((illum - th) * max(scatteringScale, 1e-6f));
            
            lm = lm * lm * (3.0f - 2.0f * lm);
            
            if (lm <= 1e-4f)
            {
                worldPos += worldStep;
                curViewZ += viewZStep;
                continue;
            }
            
            float mask = DensityMaskFromNoiseTex3D(noise3DTex, worldPos, timeSeconds);
            
            float sigmaS = densityScatter * mask * lm;
            float sigmaA = densityAbsorb * mask * lm;
            float sigmaT = sigmaS + sigmaA;

            accum += trans * (sigmaS * stepScatter) * dt;

            // 減衰は sigmaT（消散）で
            trans *= exp(-sigmaT * dt);


            if (trans < 1e-3f)
                break;
            
            worldPos += worldStep;
            curViewZ += viewZStep;
        }
        
        outputTex[pixel] = float4(accum, 1.0f - trans);
        return;
    }

    // mode 1: full-res compose (add)
    if (mode == 1)
    {
        if (dtid.x >= scene.outputWidth || dtid.y >= scene.outputHeight)
            return;

        uint2 pixel = dtid.xy;
        float2 uv = (pixel + 0.5f) / float2(scene.outputWidth, scene.outputHeight);

        Texture2D<float4> fogVolumeTex = ResourceDescriptorHeap[inputIndexA];
        float4 fogVolume = fogVolumeTex.SampleLevel(samp, uv, 0);

        Texture2D<float4> sceneColorTex = ResourceDescriptorHeap[inputIndexB];
        float3 sceneColor = sceneColorTex.SampleLevel(samp, uv, 0).rgb;

        RWTexture2D<float4> outputTex = ResourceDescriptorHeap[outputIndex];

        float3 outColor = fogVolume.rgb + sceneColor * (1.0f - fogVolume.a);
        outputTex[pixel] = float4(outColor, 1.0f);
        return;
    }
}
