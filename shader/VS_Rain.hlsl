#include "IN_Common.hlsli"
#include "IN_Camera.hlsli"

struct Particle
{
    float3 position;
    float life;
    float3 velocity;
    float padding;
    uint seed;
    uint type;
    uint pad0;
    uint pad1;
};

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

struct IA2VS
{
    float2 pos : POSITION;
    float2 uv : TEXCOORD0;
    uint instanceID : SV_InstanceID;
};

struct VS2PS
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
    float3 rainDir : TEXCOORD2;
    nointerpolation uint seed : TEXCOORD3;
};

VS2PS main(IA2VS input)
{
    VS2PS output;

    StructuredBuffer<Particle> particles = ResourceDescriptorHeap[particleBufferIndex];
    StructuredBuffer<uint> aliveIndices = ResourceDescriptorHeap[aliveIndexBufferIndex];

    uint particleIndex = aliveIndices[input.instanceID];
    Particle p = particles[particleIndex];

    float3 dir = normalize(p.velocity);

    float speed = length(p.velocity);
    float streakLength = streakLengthBase + speed * streakLengthScale;

    float3 camRight = normalize(camera.invViewMatrix[0].xyz);
    float3 camUp = normalize(camera.invViewMatrix[1].xyz);

    float3 side = cross(dir, camUp);
    float sideLen = length(side);
    if (sideLen < 1e-5f)
    {
        side = camRight;
    }
    else
    {
        side /= sideLen;
    }

    float2 local = input.pos;
    float3 worldPos = p.position + side * (local.x * streakWidth) + dir * (local.y * streakLength);

    float4 viewPos = mul(float4(worldPos, 1.0f), camera.viewMatrix);
    output.pos = mul(viewPos, camera.noJitterProjectionMatrix);
    output.uv = input.uv;
    output.worldPos = worldPos;
    output.rainDir = dir;
    output.seed = p.seed;

    return output;
}
