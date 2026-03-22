#pragma once

static float NearZ = 1.0f;
static float FarZ = 2000.0f;

struct CameraData
{
    row_major matrix prevViewMatrix;
    row_major matrix prevInvViewMatrix;
    row_major matrix viewMatrix;
    row_major matrix invViewMatrix;
    row_major matrix projectionMatrix;
    row_major matrix invProjectionMatrix;
    row_major matrix noJitterProjectionMatrix;
    float2 jitterNdc;
    float2 prevJitterNdc;
    float4 frustumPlanes[6];
};

// Light 視点用カメラデータ
struct LightCameraData
{
    row_major matrix viewMatrix;
    row_major matrix invViewMatrix;
    row_major matrix projectionMatrix;
    row_major matrix invProjectionMatrix;
    row_major matrix viewProjectionMatrix;
    float4 frustumPlanes[6];
};
