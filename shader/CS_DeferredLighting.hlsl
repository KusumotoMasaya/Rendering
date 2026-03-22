// 参考
// [日本語] (unreal公式 : PBRとIBLについて) https://cdn2.unrealengine.com/Resources/files/2013SiggraphPresentationsNotes-26915738.pdf
// [日本語] (unrealをもとにしたIBLの画像付き解説) https://qiita.com/emadurandal/items/b2ae09c5cc1b3da821c8

#include "IN_Common.hlsli"
#include "IN_Light.hlsli"
#include "IN_Camera.hlsli"
#include "IN_Normal.hlsli"
#include "IN_Texture.hlsli"

#define TGX 16
#define TGY 16
#define TGZ 1

cbuffer CameraCB : register(b1)
{
    CameraData camera;
};

cbuffer DirectionalLightCB : register(b2)
{
    DirectionalLightData directionalLight;
};

cbuffer AmbientLightCB : register(b3)
{
    AmbientLightData ambientLight;
};

cbuffer LightingConstantsCB : register(b4)
{
    uint albedoIndex;
    uint normalIndex;
    uint emissiveIndex;
    uint depthIndex;
    uint outputIndex;
    uint pointLightBufferIndex;
    uint spotLightBufferIndex;
    uint tileCountBufferIndex;
    uint tilePointLightBufferIndex;
    uint tileSpotLightBufferIndex;
    uint pointLightCount;
    uint spotLightCount;
    uint tileCountX;
    uint tileCountY;
    uint tileSize;
    uint maxLightsPerTile;
    uint textureBufferIndex;
    uint diffuseHDRTextureBufferIndex;
    uint specularHDRTextureBufferIndex;
    uint brdfTextureBufferIndex;
};

SamplerState samp : register(s0);

float GeometryTerm(float NdotX, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;

    return NdotX / (NdotX * (1.0f - k) + k);
}

float Geometry(float NdotL, float NdotV, float roughness)
{
    return GeometryTerm(NdotL, roughness) * GeometryTerm(NdotV, roughness);
}

float3 Fresnel(float cosTheta, float3 F0)
{
    float m = saturate(1.0 - cosTheta);
    float m2 = m * m;
    float m5 = m2 * m2 * m;
    return F0 + (1.0 - F0) * m5;
}

float3 FresnelSchlickRoughness(float cosTheta, float3 F0, float roughness)
{
    return F0 + (max(1.0f - roughness, F0) - F0) * pow(1.0f - cosTheta, 5.0f);
}

float Distribution(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;

    float NdotH2 = NdotH * NdotH;
    float denom = NdotH2 * (a2 - 1.0f) + 1.0f;
    return a2 / max(PI * denom * denom, 1e-6f);
}

float3 EvaluatePBRLight(
    float3 N,
    float3 V,
    float3 L,
    float3 baseColor,
    float metallic,
    float roughness,
    float3 lightColor,
    float lightIntensity
)
{
    roughness = max(roughness, 0.04f);
    
    float3 H = normalize(V + L);

    float NdotL = saturate(dot(N, L));
    float NdotV = saturate(dot(N, V));
    float NdotH = saturate(dot(N, H));
    float VdotH = saturate(dot(V, H));

    float3 F0 = lerp(BaseF0, baseColor, metallic);

    float D = Distribution(NdotH, roughness);
    float G = Geometry(NdotL, NdotV, roughness);
    float3 F = Fresnel(VdotH, F0);

    float3 numerator = ((1.0f - F) * (1.0f - metallic)) * baseColor;
    float3 diffuse = numerator / PI;
    
    float3 specular = (D * G * F) / max(4.0f * NdotL * NdotV, 1e-4f);

    float3 radiance = lightColor * lightIntensity;

    return (diffuse + specular) * radiance * NdotL;
}

float3 PrefilterEnvMap(TextureCube specularCubeMap, float Roughness, float3 R)
{
    uint w, h, mipCount;
    specularCubeMap.GetDimensions(0, w, h, mipCount);
    float maxMip = (mipCount > 0) ? (float) (mipCount - 1) : 0.0f;
    float lod = (Roughness * Roughness) * maxMip;
    return specularCubeMap.SampleLevel(samp, normalize(R), lod).rgb;
}

float2 IntegrateBRDF(Texture2D brdfLUT, float Roughness, float NoV)
{
    return brdfLUT.SampleLevel(samp, float2(NoV, Roughness), 0.0f).rg;
}

float3 ApproximateSpecularIBL(TextureCube specularCubeMap, Texture2D brdfLUT, float3 SpecularColor, float Roughness, float3 N, float3 V)
{
    float NoV = saturate(dot(N, V));
    float3 R = reflect(-V, N);
    float3 PrefilteredColor = PrefilterEnvMap(specularCubeMap, Roughness, R);
    float2 EnvBRDF = IntegrateBRDF(brdfLUT, Roughness, NoV);
    return PrefilteredColor * (SpecularColor * EnvBRDF.x + EnvBRDF.y);
}

float3 IrradianceEnvMap(TextureCube diffuseCubeMap, float3 N)
{
    return diffuseCubeMap.SampleLevel(samp, N, 0.0f).rgb;
}

float3 ApproximateDiffuseIBL(
    TextureCube diffuseCubeMap,
    float3 baseColor,
    float metallic,
    float roughness,
    float3 N,
    float3 V,
    float3 F0
)
{
    float NoV = saturate(dot(N, V));

    float3 kS = FresnelSchlickRoughness(NoV, F0, roughness);
    float3 kD = (1.0f - kS) * (1.0f - metallic);

    float3 irradiance = IrradianceEnvMap(diffuseCubeMap, N);
    return irradiance * (baseColor / PI) * kD;
}

float3 IBL(
    float3 N,
    float3 V,
    float3 baseColor,
    float metallic,
    float roughness
)
{
    float3 F0 = lerp(BaseF0, baseColor, metallic);

    StructuredBuffer<TextureData> textureBuffer = ResourceDescriptorHeap[textureBufferIndex];
    TextureData diffuseHDRTextureBuffer = textureBuffer[diffuseHDRTextureBufferIndex];
    TextureCube<float4> diffuseCubeMap = ResourceDescriptorHeap[diffuseHDRTextureBuffer.descriptorHeapIndex];
    TextureData specularHDRTextureBuffer = textureBuffer[specularHDRTextureBufferIndex];
    TextureCube<float4> specularCubeMap = ResourceDescriptorHeap[specularHDRTextureBuffer.descriptorHeapIndex];
    TextureData brdfTextureBuffer = textureBuffer[brdfTextureBufferIndex];
    Texture2D<float4> brdfLUT = ResourceDescriptorHeap[brdfTextureBuffer.descriptorHeapIndex];

    float3 diffuseIBL = ApproximateDiffuseIBL(diffuseCubeMap, baseColor, metallic, roughness, N, V, F0);
    float3 specularIBL = ApproximateSpecularIBL(specularCubeMap, brdfLUT, F0, roughness, N, V);

    return diffuseIBL + specularIBL;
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

// ----------------------------- Lights -----------------------------
float3 EvaluatePointLightPBR(
    PointLightData light,
    float3 viewPos,
    float3 viewDir,
    float3 viewNormal,
    float3 baseColor,
    float metallic,
    float roughness
)
{
    float3 lightViewPos = mul(float4(light.position, 1.0f), camera.viewMatrix).xyz;
    float3 toLight = lightViewPos - viewPos;
    float dist = length(toLight);

    if (dist <= 1e-4f || dist > light.radius)
        return 0.0f.xxx;

    float3 toLightDir = toLight / dist;

    float attenuation = saturate(1.0f - dist / light.radius);
    float intensity = light.intensity * attenuation * attenuation;

    return EvaluatePBRLight(
        viewNormal, viewDir, toLightDir,
        baseColor, metallic, roughness,
        light.color, intensity
    );
}

float3 EvaluateSpotLightPBR(
    SpotLightData light,
    float3 viewPos,
    float3 viewDir,
    float3 viewNormal,
    float3 baseColor,
    float metallic,
    float roughness
)
{
    float3 lightViewPos = mul(float4(light.position, 1.0f), camera.viewMatrix).xyz;
    float3 toLight = lightViewPos - viewPos;
    float dist = length(toLight);

    if (dist <= 1e-4f || dist > light.radius)
        return 0.0f.xxx;

    float3 toLightDir = toLight / dist;

    float3 lightViewDir = normalize(mul(float4(-light.direction, 0.0f), camera.viewMatrix).xyz);
    
    float cosTheta = dot(toLightDir, lightViewDir);
    float cosOuter = light.cosOuterAngle;

    if (cosTheta <= cosOuter)
        return 0.0f.xxx;

    // 中心(θ=0, cosTheta=1) で1, 外角(θ=outerAngle, cosTheta=cosOuter) で0
    float cone = saturate((cosTheta - cosOuter) / max(1.0f - cosOuter, 1e-3f));

    float attenuation = saturate(1.0f - dist / light.radius);
    float intensity = light.intensity * attenuation * attenuation * cone;

    return EvaluatePBRLight(
        viewNormal, viewDir, toLightDir,
        baseColor, metallic, roughness,
        light.color, intensity
    );
}

uint GetCascadeIndex(float viewZ, Cascade cascades[CascadeCount])
{
    [unroll]
    for (uint i = 0; i < CascadeCount - 1; ++i)
    {
        if (viewZ < cascades[i].splitFar)
            return i;
    }
    return CascadeCount - 1;
}

float SampleShadow(
    DirectionalLightData light,
    float3 worldPos,
    float viewZ
)
{
    uint cascadeIndex = GetCascadeIndex(viewZ, light.cascades);

    float4 shadowPos = mul(float4(worldPos, 1.0f), light.cascades[cascadeIndex].lightViewMatrix);
    shadowPos = mul(shadowPos, light.cascades[cascadeIndex].lightProjectionMatrix);
    shadowPos /= shadowPos.w;

    float2 uv = shadowPos.xy * float2(0.5f, -0.5f) + 0.5f;
    float depth = shadowPos.z;

    if (uv.x < 0 || uv.x > 1 || uv.y < 0 || uv.y > 1)
        return 1.0f;

    Texture2DArray<float> csm = ResourceDescriptorHeap[light.csmResourceDescriptorHeapIndex];
    
    uint width, height, elements;
    csm.GetDimensions(width, height, elements);
    
    float visibility = 0.0f;
    float2 texel = 1.0f / float2(width, height);

    const float bias = 0.002f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float2 offset = float2(x, y) * texel;
            float mapDepth = csm.Sample(samp, float3(uv + offset, cascadeIndex)).r;

            // reversed-Z 想定：mapDepth > (depth+bias) なら遮蔽が手前 → 影（visibility=0）
            visibility += (mapDepth > depth + bias) ? 0.0f : 1.0f;
        }
    }

    return visibility / 9.0f;
}

float3 EvaluateDirectionalLightPBR(
    DirectionalLightData light,
    float3 viewPos,
    float3 viewDir,
    float3 viewNormal,
    float3 baseColor,
    float metallic,
    float roughness
)
{
    float3 lightViewDir = normalize(mul(-light.direction, (float3x3) camera.viewMatrix));

    float intensity = light.intensity;

    float3 worldPos = mul(float4(viewPos, 1.0f), camera.invViewMatrix).xyz;
    float visibility = SampleShadow(light, worldPos, viewPos.z);

    float3 lit = EvaluatePBRLight(
        viewNormal, viewDir, lightViewDir,
        baseColor, metallic, roughness,
        light.color, intensity
    );

    return lit * visibility;
}

float3 EvaluateAmbientLightPBR(
    AmbientLightData light,
    float3 baseColor,
    float metallic
)
{
    float3 kd = (1.0f - metallic) * baseColor;
    return kd * (light.color * light.intensity);
}

// ----------------------------- Main -----------------------------
[numthreads(TGX, TGY, TGZ)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    if (dtid.x >= scene.renderWidth || dtid.y >= scene.renderHeight)
        return;

    uint2 pixel = dtid.xy;
    
    // --- GBuffer ---
    // Albedo（rgb: Albedo, a: Metallic）
    Texture2D<float4> albedoTex = ResourceDescriptorHeap[albedoIndex];
    float4 sampledAlbedo = albedoTex.Load(int3(pixel, 0));
    float3 albedo = sampledAlbedo.rgb;
    float metallic = sampledAlbedo.a;

    // Normal（octahedral encoding）
    Texture2D<float2> normalTex = ResourceDescriptorHeap[normalIndex];
    float2 encN = normalTex.Load(int3(pixel, 0));
    float3 viewNormal = normalize(OctDecode(encN));
    float3 worldNormal = mul(viewNormal, (float3x3)camera.invViewMatrix);

    // Emissive（rgb: Emissive, a: Roughness）
    Texture2D<float4> emissiveTex = ResourceDescriptorHeap[emissiveIndex];
    float4 sampledEmissive = emissiveTex.Load(int3(pixel, 0));
    float3 emissive = sampledEmissive.rgb;
    float roughness = sampledEmissive.a;

    // Depth（view Z）
    Texture2D<float> depthTex = ResourceDescriptorHeap[depthIndex];
    float viewZ = depthTex.Load(int3(pixel, 0));
    float3 viewPos = ReconstructViewPosition(pixel, viewZ);
    float3 viewDir = normalize(-viewPos);
    float3 worldDir = mul(viewDir, (float3x3)camera.invViewMatrix);

    // --- Tiled light lists ---
    uint tileX = min(pixel.x / tileSize, tileCountX - 1);
    uint tileY = min(pixel.y / tileSize, tileCountY - 1);
    uint tileIndex = tileY * tileCountX + tileX;

    StructuredBuffer<TileLightCount> tileLightCounts = ResourceDescriptorHeap[tileCountBufferIndex];
    TileLightCount counts = tileLightCounts[tileIndex];

    float3 lighting = 0.0f.xxx;

    // Point
    StructuredBuffer<PointLightData> pointLights = ResourceDescriptorHeap[pointLightBufferIndex];
    StructuredBuffer<uint> tilePointLightIndices = ResourceDescriptorHeap[tilePointLightBufferIndex];
    for (uint i = 0; i < min(counts.pointCount, maxLightsPerTile); ++i)
    {
        uint li = tilePointLightIndices[tileIndex * maxLightsPerTile + i];
        lighting += EvaluatePointLightPBR(pointLights[li], viewPos, viewDir, viewNormal, albedo, metallic, roughness);
    }

    // Spot
    StructuredBuffer<SpotLightData> spotLights = ResourceDescriptorHeap[spotLightBufferIndex];
    StructuredBuffer<uint> tileSpotLightIndices = ResourceDescriptorHeap[tileSpotLightBufferIndex];
    for (uint i = 0; i < min(counts.spotCount, maxLightsPerTile); ++i)
    {
        uint li = tileSpotLightIndices[tileIndex * maxLightsPerTile + i];
        lighting += EvaluateSpotLightPBR(spotLights[li], viewPos, viewDir, viewNormal, albedo, metallic, roughness);
    }

    // Directional
    lighting += EvaluateDirectionalLightPBR(directionalLight, viewPos, viewDir, viewNormal, albedo, metallic, roughness);

    // Ambient
    lighting += EvaluateAmbientLightPBR(ambientLight, albedo, metallic);

    // IBL
    lighting += IBL(
        worldNormal, worldDir,
        albedo, metallic, roughness
    );
    
    RWTexture2D<float4> outputTex = ResourceDescriptorHeap[outputIndex];
    outputTex[pixel] = float4(lighting + emissive, 1.0f);
}
