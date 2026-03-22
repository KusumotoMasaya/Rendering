#include "IN_Common.hlsli"
#include "IN_Camera.hlsli"

#define TGX 256
#define TGY 1
#define TGZ 1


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

cbuffer RainConstantsCB : register(b2)
{
    uint mode;
    uint particleBufferIndex;
    uint aliveIndexBufferIndex;
    uint counterBufferIndex;

    uint argsBufferIndex;
    uint maxParticleCount;
    uint indexCountPerInstance;

    uint depthBufferIndex;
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

uint HashU32(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float RandomFloat(inout uint state)
{
    state = HashU32(state + 0x9e3779b9u);
    return (state & 0x00FFFFFFu) / 16777216.0f;
}

float3 RandomVector(inout uint state)
{
    return float3(RandomFloat(state), RandomFloat(state), RandomFloat(state));
}

void UpdateParticles(uint index)
{
    if (index >= maxParticleCount)
    {
        return;
    }

    RWStructuredBuffer<Particle> particles = ResourceDescriptorHeap[particleBufferIndex];
    AppendStructuredBuffer<uint> aliveIndices = ResourceDescriptorHeap[aliveIndexBufferIndex];

    Particle p = particles[index];

    uint seed = (p.seed == 0) ? (index + 1u) * 1664525u + 1013904223u : p.seed;
    seed ^= scene.frameIndex * 747796405u;

    float3 wdir = windDirection;
    if (dot(wdir, wdir) < 1e-6f)
    {
        wdir = float3(1.0f, 0.0f, 0.0f);
    }
    wdir = normalize(wdir);

    bool respawn = (p.life <= 0.0f);
    float3 toCamera = p.position - cameraPos;
    respawn |= abs(toCamera.x) > spawnHalfSize.x;
    respawn |= abs(toCamera.z) > spawnHalfSize.z;
    respawn |= toCamera.y < -spawnHalfSize.y;
    respawn |= toCamera.y > spawnHalfSize.y;

    if (respawn)
    {
        float3 rand = RandomVector(seed);
        float3 offset = (rand * 2.0f - 1.0f) * spawnHalfSize;
        p.position = cameraPos + offset;
        p.velocity = float3(0.0f, -fallSpeed, 0.0f);
        p.velocity += wdir * windStrength * 0.2f;
        p.life = 1.0f + RandomFloat(seed) * 0.5f;
        p.type = seed & 3u;
    }

    p.velocity += gravity * scene.deltaTime;
    p.velocity += wdir * windStrength * scene.deltaTime;
    p.position += p.velocity * scene.deltaTime;
    p.life = max(0.0f, p.life - scene.deltaTime);
    p.seed = seed;

    bool hit = false;
    if (p.life > 0.0f)
    {
        float4 viewPos = mul(float4(p.position, 1.0f), camera.viewMatrix);
        if (viewPos.z > 0.0f)
        {
            float4 clip = mul(viewPos, camera.projectionMatrix);
            if (clip.w > 1e-5f)
            {
                float2 uv = float2(clip.x, clip.y) / clip.w;
                uv = uv * float2(0.5f, -0.5f) + 0.5f;

                if (all(uv >= 0.0f.xx) && all(uv <= 1.0f.xx))
                {
                    uint2 pixel = uint2(uv * float2(scene.renderWidth, scene.renderHeight));
                    pixel.x = min(pixel.x, scene.renderWidth - 1);
                    pixel.y = min(pixel.y, scene.renderHeight - 1);

                    Texture2D<float> depthTex = ResourceDescriptorHeap[depthBufferIndex];
                    float sceneViewZ = depthTex.Load(int3(pixel, 0));

                    if (sceneViewZ > 1e-4f && viewPos.z >= (sceneViewZ - collisionBias))
                    {
                        p.life = 0.0f;
                        hit = true;

                    }
                }
            }
        }
    }

    particles[index] = p;

    if (!hit)
    {
        float drawRoll = RandomFloat(seed);
        if (drawRoll <= amount)
        {
            aliveIndices.Append(index);
        }
    }
}

void BuildArgs()
{
    ByteAddressBuffer counterBuffer = ResourceDescriptorHeap[counterBufferIndex];
    RWByteAddressBuffer argsBuffer = ResourceDescriptorHeap[argsBufferIndex];

    uint aliveCount = counterBuffer.Load(0);

    argsBuffer.Store(0, indexCountPerInstance);
    argsBuffer.Store(4, aliveCount);
    argsBuffer.Store(8, 0);
    argsBuffer.Store(12, 0);
    argsBuffer.Store(16, 0);
}

[numthreads(TGX, TGY, TGZ)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    if (mode == 0)
    {
        UpdateParticles(dispatchThreadId.x);
    }
    else if (mode == 1)
    {
        if (dispatchThreadId.x == 0)
        {
            BuildArgs();
        }
    }
}
