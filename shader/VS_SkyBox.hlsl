#include "IN_Common.hlsli"
#include "IN_SkyBox.hlsli"

struct IA2VS
{
    float3 pos : POSITION;
};

VS2PS main(IA2VS input)
{
    VS2PS output;

    // viewの平行移動成分を潰す（回転のみ）
    float3 viewPos = mul(input.pos, (float3x3)camera.viewMatrix);
    output.pos = mul(float4(viewPos.xyz, 1.0f), camera.projectionMatrix);
    
    output.dir = input.pos;

    return output;
}