#include "IN_Common.hlsli"
#include "IN_SkyBox.hlsli"
#include "IN_Texture.hlsli"

SamplerState samp : register(s0);

struct PSOutput
{
    float4 albedo : SV_Target0;
    float2 normal : SV_Target1;
    float4 emissive : SV_Target2;
    float2 motion : SV_Target3;
    float depth : SV_Target4;
};

PSOutput main(VS2PS i) : SV_TARGET
{
    PSOutput output;
    
    StructuredBuffer<TextureData> textureBuffer = ResourceDescriptorHeap[textureBufferIndex];
    TextureData skyBoxTextureData = textureBuffer[skyboxTextureIndex];
    TextureCube skyBox = ResourceDescriptorHeap[skyBoxTextureData.descriptorHeapIndex];
    
    float3 albedo = skyBox.Sample(samp, normalize(i.dir)).rgb;
    output.albedo.rgb = albedo;
    output.albedo.a = 0.0f;         // metalic
    output.emissive.rgb = albedo;
    output.emissive.a = 1.0f;       // roughness
    output.normal = float2(0.0f, 0.0f);

    output.motion = float2(0.0f, 0.0f);
    output.depth = FarZ;
    
    return output;
}
