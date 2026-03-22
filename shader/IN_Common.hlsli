#pragma once

static const float PI = 3.14159265359f;
static const float3 BaseF0 = float3(0.04f, 0.04f, 0.04f);

struct SceneData
{
    uint renderWidth;
    uint renderHeight;
    uint outputWidth;
    uint outputHeight;
    uint frameIndex;
    float deltaTime;
    float elapsedTime;
    float padding;
};

cbuffer SceneCB : register(b0)
{
    SceneData scene;
}
