#pragma once

float SignNotZero(float v)
{
    return (v >= 0.0f) ? 1.0f : -1.0f;
}

float2 OctEncode(float3 n)
{
    n = normalize(n);
    float invL1 = 1.0f / max(1e-8f, (abs(n.x) + abs(n.y) + abs(n.z)));
    n *= invL1;

    float2 e = n.xy;
    if (n.z < 0.0f)
    {
        float2 s = float2(SignNotZero(e.x), SignNotZero(e.y));
        e = (1.0f - abs(e.yx)) * s;
    }
    return e; // [-1,1]
}

float3 OctDecode(float2 e)
{
    float3 n = float3(e.x, e.y, 1.0f - abs(e.x) - abs(e.y));
    if (n.z < 0.0f)
    {
        float2 s = float2(SignNotZero(n.x), SignNotZero(n.y));
        n.xy = (1.0f - abs(n.yx)) * s;
    }
    return normalize(n);
}