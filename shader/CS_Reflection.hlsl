// 参考
// https://zenn.dev/mebiusbox/articles/43ecf1bb12831c

#include "IN_Common.hlsli"
#include "IN_Camera.hlsli"
#include "IN_Normal.hlsli"

#define TGX 16
#define TGY 16
#define TGZ 1

cbuffer CameraCB : register(b1)
{
    CameraData camera;
};

cbuffer ReflectConstantsCB : register(b2)
{
    uint sceneColorIndex;
    uint albedoIndex;
    uint normalIndex;
    uint emissiveIndex;
    uint depthIndex;
    uint outputIndex;
};

cbuffer ReflectParametersCB : register(b3)
{
    float thickness;
    float stride;
    float traceMaxDist;
    float strideGrowth;
    float strideMax;
    float edgeFadePixels;
    float distFadeStartNorm;
    float distFadeEndNorm;
    uint maxSteps;
    uint binarySearchSteps;
};

SamplerState samp : register(s0);

float SmoothStep01(float x)
{
    x = saturate(x);
    return x * x * (3.0f - 2.0f * x);
}

float SmoothStep(float a, float b, float x)
{
    float t = (x - a) / max(1e-6f, (b - a));
    return SmoothStep01(t);
}

float ComputeStep(float t)
{
    float stepVal = max(stride, t * strideGrowth);
    stepVal = min(stepVal, strideMax);
    return stepVal;
}

float3 ReconstructViewPosition(uint2 pixel, float viewZ)
{
    float2 uv = (pixel + 0.5f) / float2(scene.renderWidth, scene.renderHeight);

    float2 ndc;
    ndc.x = uv.x * 2.0f - 1.0f;
    ndc.y = 1.0f - uv.y * 2.0f;
    
    ndc -= camera.jitterNdc;

    float3 viewPos;
    viewPos.x = ndc.x * viewZ / camera.projectionMatrix[0][0];
    viewPos.y = ndc.y * viewZ / camera.projectionMatrix[1][1];
    viewPos.z = viewZ;
    return viewPos;
}

bool ProjectViewToUV(float3 viewPos, out float2 uv)
{
    float4 clip = mul(float4(viewPos, 1.0f), camera.projectionMatrix);
    if (clip.w <= 1e-6f)
    {
        uv = 0.0.xx;
        return false;
    }

    float2 ndc = clip.xy / clip.w;
    uv.x = ndc.x * 0.5f + 0.5f;
    uv.y = 0.5f - ndc.y * 0.5f;

    return (uv.x >= 0.0f && uv.x <= 1.0f && uv.y >= 0.0f && uv.y <= 1.0f);
}

float DistanceFade(float t)
{
    float dist = saturate(t / max(1e-6f, traceMaxDist));
    return 1.0f - SmoothStep(distFadeStartNorm, distFadeEndNorm, dist);
}

float EdgeFade(float2 uv)
{
    float2 a = uv;
    float2 b = 1.0f.xx - uv;
    float m = min(min(a.x, a.y), min(b.x, b.y));

    float minDim = (float) min(scene.renderWidth, scene.renderHeight);
    float edgeScale = minDim / max(1.0f, edgeFadePixels);

    return SmoothStep01(m * edgeScale);
}

float3 Fresnel(float cosTheta, float3 F0)
{
    float m = saturate(1.0 - cosTheta);
    float m2 = m * m;
    float m5 = m2 * m2 * m;
    return F0 + (1.0 - F0) * m5;
}

bool TraceSSR(
    Texture2D<float> depthTex,
    float3 viewOrigin,
    float3 viewDir,
    out float2 hitUV,
    out float hitT
)
{
    hitUV = 0.0.xx;
    hitT = 0.0f;

    float tPrev = 0.0f;
    float t = stride;

    [loop]
    for (uint i = 0; i < maxSteps; ++i)
    {
        if (t > traceMaxDist)
            break;

        float3 p = viewOrigin + viewDir * t;

        float2 uv;
        if (!ProjectViewToUV(p, uv))
            break;

        float viewZ = depthTex.SampleLevel(samp, uv, 0).r;
        if (viewZ <= 1e-6f)
        {
            tPrev = t;
            t += ComputeStep(t);
            continue;
        }

        if (p.z >= (viewZ - thickness))
        {
            float a = tPrev;
            float b = t;

            float2 bestUV = uv;
            float bestT = t;

            [loop]
            for (uint k = 0; k < binarySearchSteps; ++k)
            {
                float mid = 0.5f * (a + b);
                float3 pm = viewOrigin + viewDir * mid;

                float2 uvm;
                if (!ProjectViewToUV(pm, uvm))
                {
                    b = mid;
                    continue;
                }

                float z = depthTex.SampleLevel(samp, uvm, 0).r;

                if (pm.z >= (z - thickness))
                {
                    bestUV = uvm;
                    bestT = mid;
                    b = mid;
                }
                else
                {
                    a = mid;
                }
            }

            hitUV = bestUV;
            hitT = bestT;
            return true;
        }

        tPrev = t;
        t += ComputeStep(t);
    }

    return false;
}

[numthreads(TGX, TGY, TGZ)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    if (dtid.x >= scene.renderWidth || dtid.y >= scene.renderHeight)
        return;

    uint2 pixel = dtid.xy;

    Texture2D<float4> sceneColorTex = ResourceDescriptorHeap[sceneColorIndex];
    float3 sceneColor = sceneColorTex.Load(int3(pixel, 0)).rgb;

    RWTexture2D<float4> outputTex = ResourceDescriptorHeap[outputIndex];
    
    // GBuffer
    // Depth
    Texture2D<float> depthTex = ResourceDescriptorHeap[depthIndex];
    float depth = depthTex.Load(int3(pixel, 0));
    if (depth <= 1e-6f)
    {
        outputTex[pixel] = float4(sceneColor, 1.0f);
        return;
    }
    
    // Emissive（a: roughness）
    Texture2D<float4> emissiveTex = ResourceDescriptorHeap[emissiveIndex];
    float roughness = emissiveTex.Load(int3(pixel, 0)).a;
    
    // Normal（octahedral encoding）
    Texture2D<float2> normalTex = ResourceDescriptorHeap[normalIndex];
    float2 encN = normalTex.Load(int3(pixel, 0));
    float3 viewNormal = normalize(OctDecode(encN));
    
    float3 viewPos = ReconstructViewPosition(pixel, depth);
    float3 viewDir = normalize(-viewPos);
    
    float3 R = reflect(-viewDir, viewNormal);

    float3 origin = viewPos + viewNormal * thickness;

    float2 hitUV;
    float hitT;
    bool hit = TraceSSR(depthTex, origin, R, hitUV, hitT);
    if (!hit)
    {
        outputTex[pixel] = float4(sceneColor, 1.0f);
        return;
    }
    
        
    // Albedo（rgb: baseColor, a: metallic）
    Texture2D<float4> albedoTex = ResourceDescriptorHeap[albedoIndex];
    float4 sampledAlbedo = albedoTex.Load(int3(pixel, 0));
    float3 baseColor = sampledAlbedo.rgb;
    float metallic = sampledAlbedo.a;

    // 破綻を隠すためのフェードを計算
    float distFade = DistanceFade(hitT);
    float edgeFade = EdgeFade(hitUV);
    float weight = edgeFade * distFade * (1.0f - roughness);

    // Fresnel
    float NdotV = saturate(dot(viewNormal, viewDir));
    float3 F0 = lerp(BaseF0, baseColor, metallic);
    float3 fresnel = Fresnel(NdotV, F0);
    
    float3 refl = sceneColorTex.SampleLevel(samp, hitUV, 0).rgb;
    float3 outColor = lerp(sceneColor, refl, weight * fresnel);
    
    outputTex[pixel] = float4(outColor, 1.0f);
    
    return;
}
