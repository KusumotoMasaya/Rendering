#include "IN_Common.hlsli"
#include "IN_Camera.hlsli"
#include "IN_Light.hlsli"
#include "IN_Texture.hlsli"

SamplerState samp : register(s0);

cbuffer CameraCB : register(b1)
{
    CameraData camera;
};

cbuffer RainDrawCB : register(b2)
{
    uint particleBufferIndex;
    uint aliveIndexBufferIndex;
    uint textureBufferIndex;
    uint pointCv0TextureIndex;
    uint pointCv20TextureIndex;
    uint pointCv40TextureIndex;
    uint pointCv60TextureIndex;
    uint pointCv80TextureIndex;
    uint envCv0TextureIndex;
    uint envCv20TextureIndex;
    uint envCv40TextureIndex;
    uint envCv60TextureIndex;
    uint envCv80TextureIndex;
    uint pointLightBufferIndex;
    uint spotLightBufferIndex;
    uint pointLightCount;
    uint spotLightCount;
};

cbuffer RainParametersCB : register(b3)
{
    float3 gravity;
    float windStrength;
    float3 windDirection;

    float3 cameraPos;
    float fallSpeed;

    float3 spawnHalfSize;
    float amount;

    float collisionBias;
    float spawnWidth;
    float spawnDepth;
    float spawnHeight;

    float streakWidth;
    float streakLengthBase;
    float streakLengthScale;
    float alphaScale;

    float colorScale;
    float envAlphaScale;
    float envColorScale;
    float envTintR;

    float envTintG;
    float envTintB;
};

struct VS2PS
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
    float3 rainDir : TEXCOORD2;
    nointerpolation uint seed : TEXCOORD3;
};

uint HashSeed(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

void GetCvBlend(float viewTheta, out uint cvIndexA, out uint cvIndexB, out float k)
{
    float clampedTheta = clamp(viewTheta, 0.0f, 80.0f);
    float scaled = clampedTheta / 20.0f;
    uint baseIndex = (uint)min(floor(scaled), 4.0f);
    cvIndexA = baseIndex;
    cvIndexB = min(baseIndex + 1, 4u);
    k = saturate(scaled - baseIndex);
}

Texture2DArray GetCvTexture(uint cvIndex, StructuredBuffer<TextureData> textureBuffer)
{
    uint textureIndex = pointCv0TextureIndex;
    if (cvIndex == 1u)
        textureIndex = pointCv20TextureIndex;
    else if (cvIndex == 2u)
        textureIndex = pointCv40TextureIndex;
    else if (cvIndex == 3u)
        textureIndex = pointCv60TextureIndex;
    else if (cvIndex == 4u)
        textureIndex = pointCv80TextureIndex;

    TextureData texData = textureBuffer[textureIndex];
    return ResourceDescriptorHeap[texData.descriptorHeapIndex];
}

Texture2DArray GetEnvCvTexture(uint cvIndex, StructuredBuffer<TextureData> textureBuffer)
{
    uint textureIndex = envCv0TextureIndex;
    if (cvIndex == 1u)
        textureIndex = envCv20TextureIndex;
    else if (cvIndex == 2u)
        textureIndex = envCv40TextureIndex;
    else if (cvIndex == 3u)
        textureIndex = envCv60TextureIndex;
    else if (cvIndex == 4u)
        textureIndex = envCv80TextureIndex;

    TextureData texData = textureBuffer[textureIndex];
    return ResourceDescriptorHeap[texData.descriptorHeapIndex];
}

float SampleRainSlice(Texture2DArray tex, float2 uv, uint sliceIndex)
{
    return tex.Sample(samp, float3(uv, (float)sliceIndex)).r;
}

float SampleRainLight(Texture2DArray tex, float2 uv, uint oscIndex, float thetaLight, float phi)
{
    float clampedTheta = clamp(thetaLight, -90.0f, 90.0f);
    float vScaled = (clampedTheta + 90.0f) / 20.0f;
    uint v0 = (uint)min(floor(vScaled), 9.0f);
    uint v1 = min(v0 + 1, 9u);
    float t = saturate(vScaled - v0);

    float clampedPhi = clamp(phi, 10.0f, 170.0f);
    float hScaled = (clampedPhi - 10.0f) / 20.0f;
    uint h0 = (uint)min(floor(hScaled), 8.0f);
    uint h1 = min(h0 + 1, 8u);
    float u = saturate(hScaled - h0);

    uint slice00 = ((v0 * 9u + h0) * 10u + oscIndex);
    uint slice10 = ((v1 * 9u + h0) * 10u + oscIndex);
    uint slice01 = ((v0 * 9u + h1) * 10u + oscIndex);
    uint slice11 = ((v1 * 9u + h1) * 10u + oscIndex);

    float s00 = SampleRainSlice(tex, uv, slice00);
    float s10 = SampleRainSlice(tex, uv, slice10);
    float s01 = SampleRainSlice(tex, uv, slice01);
    float s11 = SampleRainSlice(tex, uv, slice11);

    float sV0 = lerp(s00, s10, t);
    float sV1 = lerp(s01, s11, t);
    return lerp(sV0, sV1, u);
}

float SampleEnv(Texture2DArray tex, float2 uv, uint oscIndex)
{
    return tex.Sample(samp, float3(uv, (float)oscIndex)).r;
}

float3 EvaluateRainLight(
    float3 worldPos,
    float3 viewDir,
    float3 rainDir,
    float2 uv,
    uint oscIndex,
    Texture2DArray texA,
    Texture2DArray texB,
    float cvBlend,
    bool isSpot,
    uint lightIndex,
    StructuredBuffer<PointLightData> pointLights,
    StructuredBuffer<SpotLightData> spotLights)
{
    float3 toLight = 0.0f.xxx;
    float3 lightColor = 0.0f.xxx;
    float intensity = 0.0f;

    if (!isSpot)
    {
        if (lightIndex >= pointLightCount)
            return 0.0f.xxx;
        PointLightData light = pointLights[lightIndex];
        toLight = light.position - worldPos;
        lightColor = light.color;
        float dist = length(toLight);
        if (dist <= 1e-4f || dist > light.radius)
            return 0.0f.xxx;
        float attenuation = saturate(1.0f - dist / light.radius);
        intensity = light.intensity * attenuation * attenuation;
        toLight /= dist;
    }
    else
    {
        if (lightIndex >= spotLightCount)
            return 0.0f.xxx;
        SpotLightData light = spotLights[lightIndex];
        toLight = light.position - worldPos;
        lightColor = light.color;
        float dist = length(toLight);
        if (dist <= 1e-4f || dist > light.radius)
            return 0.0f.xxx;
        float3 lightDir = toLight / dist;
        float3 spotDir = normalize(light.direction);
        float cosTheta = dot(-lightDir, spotDir);
        float cosOuter = light.cosOuterAngle;
        if (cosTheta <= cosOuter)
            return 0.0f.xxx;
        float cone = saturate((cosTheta - cosOuter) / max(1.0f - cosOuter, 1e-3f));
        float attenuation = saturate(1.0f - dist / light.radius);
        intensity = light.intensity * attenuation * attenuation * cone;
        toLight = lightDir;
    }

    float3 R = normalize(-rainDir);
    float thetaLight = degrees(asin(clamp(dot(toLight, R), -1.0f, 1.0f)));

    float3 vProj = viewDir - R * dot(viewDir, R);
    float vProjLen = length(vProj);
    if (vProjLen < 1e-4f)
    {
        float3 fallback = abs(R.y) < 0.99f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
        vProj = normalize(cross(R, fallback));
    }
    else
    {
        vProj /= vProjLen;
    }

    float3 lProj = toLight - R * dot(toLight, R);
    float lProjLen = length(lProj);
    if (lProjLen < 1e-4f)
    {
        lProj = vProj;
    }
    else
    {
        lProj /= lProjLen;
    }

    float phi = degrees(acos(clamp(dot(vProj, lProj), -1.0f, 1.0f)));

    float sA = SampleRainLight(texA, uv, oscIndex, thetaLight, phi);
    float sB = SampleRainLight(texB, uv, oscIndex, thetaLight, phi);
    float s = lerp(sA, sB, cvBlend);
    return lightColor * (intensity * s);
}

float4 main(VS2PS input) : SV_Target0
{
    StructuredBuffer<TextureData> textureBuffer = ResourceDescriptorHeap[textureBufferIndex];
    StructuredBuffer<PointLightData> pointLights = ResourceDescriptorHeap[pointLightBufferIndex];
    StructuredBuffer<SpotLightData> spotLights = ResourceDescriptorHeap[spotLightBufferIndex];

    float3 cameraPos = camera.invViewMatrix[3].xyz;
    float3 viewDir = normalize(cameraPos - input.worldPos);
    float3 rainDir = normalize(input.rainDir);
    float3 R = normalize(-rainDir);

    float viewTheta = degrees(asin(clamp(dot(viewDir, R), -1.0f, 1.0f)));
    uint cvIndexA;
    uint cvIndexB;
    float cvBlend;
    GetCvBlend(viewTheta, cvIndexA, cvIndexB, cvBlend);

    Texture2DArray texA = GetCvTexture(cvIndexA, textureBuffer);
    Texture2DArray texB = GetCvTexture(cvIndexB, textureBuffer);
    Texture2DArray envTexA = GetEnvCvTexture(cvIndexA, textureBuffer);
    Texture2DArray envTexB = GetEnvCvTexture(cvIndexB, textureBuffer);

    uint oscIndex = HashSeed(input.seed) % 10u;
    float baseA = SampleEnv(envTexA, input.uv, oscIndex);
    float baseB = SampleEnv(envTexB, input.uv, oscIndex);
    float base = lerp(baseA, baseB, cvBlend);

    float3 rainContribution = 0.0f.xxx;

    [loop]
    for (uint i = 0; i < pointLightCount; ++i)
    {
        rainContribution += EvaluateRainLight(
            input.worldPos,
            viewDir,
            rainDir,
            input.uv,
            oscIndex,
            texA,
            texB,
            cvBlend,
            false,
            i,
            pointLights,
            spotLights);
    }

    [loop]
    for (uint i = 0; i < spotLightCount; ++i)
    {
        rainContribution += EvaluateRainLight(
            input.worldPos,
            viewDir,
            rainDir,
            input.uv,
            oscIndex,
            texA,
            texB,
            cvBlend,
            true,
            i,
            pointLights,
            spotLights);
    }

    float baseAlpha = saturate(base * envAlphaScale);
    float lightTerm = max(max(rainContribution.r, rainContribution.g), rainContribution.b);
    float alpha = saturate(baseAlpha + lightTerm * alphaScale);
    float3 baseColor = float3(envTintR, envTintG, envTintB) * (base * envColorScale);
    float3 lightColor = rainContribution * colorScale;
    float3 color = baseColor + lightColor;
    return float4(color, alpha);
}
