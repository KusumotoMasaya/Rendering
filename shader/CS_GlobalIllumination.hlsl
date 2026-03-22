// ＳＳＧＩ
// [英語]（SSGIのコード＋画像付き解説）https://gamehacker1999.github.io/posts/SSGI/

#include "IN_Common.hlsli"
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

cbuffer GIConstantsCB : register(b2)
{
    uint mode;
    uint inputIndexA;
    uint inputIndexB;
    uint inputIndexC;
    uint outputIndex;
    uint inputIndexD;
    uint hizWidth;
    uint hizHeight;
    uint hizMipLevels; 
    uint textureBufferIndex;
    uint blueNoiseTextureBufferIndex;
    uint resetHistory;
};

cbuffer GIParametersCB : register(b3)
{
    float stepSize;
    float maxDistance;
    float thickness;
    float tMin;
    uint maxSteps;
    float normalOffset;
    float giIntensity;
    float rayMissFallback;
    float temporalAlpha;
    float temporalDepthThreshold;
    float2 _padTemporal;
};

// s0: linear（色/ノイズ/法線）
// s1: point（深度/HiZ用：推奨）
SamplerState sampLinear : register(s0);
SamplerState sampPoint : register(s1);

uint2 ClampPixelI(int2 p, uint w, uint h)
{
    int x = clamp(p.x, 0, (int) w - 1);
    int y = clamp(p.y, 0, (int) h - 1);
    return (uint2) int2(x, y);
}

float2 PixelToUV(uint2 pixel, uint w, uint h)
{
    return (pixel + 0.5f) / float2(w, h);
}

// 手動ビリニア（point sampler しか無い前提で Load 4回）
float4 SampleBilinear4(Texture2D<float4> tex, float2 uv, uint w, uint h)
{
    uv = saturate(uv);

    float2 pos = uv * float2(w, h) - 0.5f;
    int2 p0 = int2(floor(pos));
    float2 f = pos - (float2) p0;

    uint2 p00 = ClampPixelI(p0 + int2(0, 0), w, h);
    uint2 p10 = ClampPixelI(p0 + int2(1, 0), w, h);
    uint2 p01 = ClampPixelI(p0 + int2(0, 1), w, h);
    uint2 p11 = ClampPixelI(p0 + int2(1, 1), w, h);

    float4 c00 = tex.Load(int3(p00, 0));
    float4 c10 = tex.Load(int3(p10, 0));
    float4 c01 = tex.Load(int3(p01, 0));
    float4 c11 = tex.Load(int3(p11, 0));

    float4 cx0 = lerp(c00, c10, f.x);
    float4 cx1 = lerp(c01, c11, f.x);
    return lerp(cx0, cx1, f.y);
}

float SafeDen(float d)
{
    float s = (d >= 0.0f) ? 1.0f : -1.0f;
    return (abs(d) < 1e-6f) ? (s * 1e-6f) : d;
}

float DeviceDepthToViewZ(float deviceDepth, float4x4 projRowVec)
{
    float m22 = projRowVec[2][2];
    float m32 = projRowVec[3][2];
    return m32 / SafeDen(deviceDepth - m22);
}

float3 ReconstructViewPositionFromUV(float2 uv, float viewZ)
{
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

float2 ProjectViewToUV(float3 viewPos)
{
    float4 clip = mul(float4(viewPos, 1.0f), camera.projectionMatrix);
    if (clip.w <= 0.0f)
        return float2(-1.0f, -1.0f);

    float2 ndc = clip.xy / clip.w;
    float2 uv;
    uv.x = ndc.x * 0.5f + 0.5f;
    uv.y = 0.5f - ndc.y * 0.5f;
    return uv;
}

// Frisvad式ONB
void BuildONB(float3 n, out float3 t, out float3 b)
{
    float s = (n.z >= 0.0f) ? 1.0f : -1.0f;
    float a = -1.0f / (s + n.z);
    float d = n.x * n.y * a;
    t = float3(1.0f + s * n.x * n.x * a, s * d, -s * n.x);
    b = float3(d, s + n.y * n.y * a, -n.y);
}

uint Hash(uint2 p, uint frame)
{
    uint h = p.x * 1973u + p.y * 9277u + frame * 26699u + 0x9E3779B9u;
    h ^= (h >> 16);
    h *= 0x7feb352du;
    h ^= (h >> 15);
    h *= 0x846ca68bu;
    h ^= (h >> 16);
    return h;
}

float U01(uint x)
{
    return (float) (x & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

float2 Rand2(uint2 p, uint frame)
{
    uint h1 = Hash(p, frame);
    uint h2 = Hash(p, frame ^ 0xA511E9B3u);
    return float2(U01(h1), U01(h2));
}

float3 CosineHemisphere(float2 u)
{
    float r = sqrt(u.x);
    float phi = 2.0f * PI * u.y;
    float x = r * cos(phi);
    float y = r * sin(phi);
    float z = sqrt(max(0.0f, 1.0f - u.x));
    return float3(x, y, z);
}

void ReprojectToPrevUV(float2 uvCurr, float viewZCurr, out float2 uvPrev, out float prevViewZPred)
{
    float3 viewPos = ReconstructViewPositionFromUV(uvCurr, viewZCurr);
    float4 worldPos = mul(float4(viewPos, 1.0f), camera.invViewMatrix);
    float4 prevViewPos = mul(worldPos, camera.prevViewMatrix);
    prevViewZPred = prevViewPos.z;

    float4 prevClip = mul(prevViewPos, camera.projectionMatrix);
    if (prevClip.w <= 0.0f)
    {
        uvPrev = float2(-1.0f, -1.0f);
        return;
    }

    float2 ndc = prevClip.xy / prevClip.w;
    uvPrev.x = ndc.x * 0.5f + 0.5f;
    uvPrev.y = 0.5f - ndc.y * 0.5f;
}

float3 GetCubeMap(float2 hitUV)
{
    return float3(0.0f, 0.0f, 0.0f);
}

float4 RayMarch(
    Texture2D<float> depthBufferViewZ,
    float3 dir,
    uint stepCount,
    float3 viewPos,
    float stepSizeJittered
)
{
    float t = max(tMin, stepSizeJittered);

    float prevDz = 0.0f;
    bool hasPrev = false;

    [loop]
    for (uint i = 0; i < stepCount; ++i)
    {
        float3 newPos = viewPos + dir * t;
        float2 uv = ProjectViewToUV(newPos);

        if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
            break;

        float viewZ = depthBufferViewZ.SampleLevel(sampPoint, uv, 0);
        if (viewZ <= 0.0f)
        {
            hasPrev = false;
            t += stepSizeJittered;
            continue;
        }

        float dz = newPos.z - viewZ;

        if (hasPrev)
        {
            bool crossed = (prevDz <= 0.0f && dz >= 0.0f) || (prevDz >= 0.0f && dz <= 0.0f);
            if (crossed && abs(dz) < thickness)
            {
                return float4(uv, 0.0f, 1.0f);
            }
        }

        prevDz = dz;
        hasPrev = true;

        t += stepSizeJittered;
        if (t > maxDistance)
            break;
    }

    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}

// mode2 用：バイラテラル（Frank Luna系の「閾値で弾く」方式）
float4 BilateralBlur_Generic(
    Texture2D<float4> src,
    uint srcW, uint srcH,
    uint outW, uint outH,
    Texture2D<float> depthFullViewZ,
    Texture2D<float2> normalFull,
    uint2 outPixel
)
{
    float2 uv0 = PixelToUV(outPixel, outW, outH);

    float z0 = depthFullViewZ.SampleLevel(sampPoint, uv0, 0);
    if (z0 <= 0.0f)
        return float4(0, 0, 0, 0);

    float3 n0 = normalize(OctDecode(normalFull.SampleLevel(sampLinear, uv0, 0)));

    // 5x5
    const int R = 2;

    // 空間ガウス（軽量）
    float sigmaS = 1.25f;
    float inv2SigmaS2_ln2 = 1.44269504089f / (2.0f * sigmaS * sigmaS);

    // エッジ抑制（thickness から導出）
    float depthTh = max(0.05f, thickness * 4.0f);
    float normalTh = 0.8f;

    float4 sum = 0.0f;
    float wsum = 0.0f;

    [unroll]
    for (int dy = -R; dy <= R; ++dy)
    {
        [unroll]
        for (int dx = -R; dx <= R; ++dx)
        {
            int2 sp = int2(outPixel) + int2(dx, dy);
            sp.x = clamp(sp.x, 0, (int) outW - 1);
            sp.y = clamp(sp.y, 0, (int) outH - 1);

            float2 uv = PixelToUV((uint2) sp, outW, outH);

            float zs = depthFullViewZ.SampleLevel(sampPoint, uv, 0);
            if (zs <= 0.0f)
                continue;

            float3 ns = normalize(OctDecode(normalFull.SampleLevel(sampLinear, uv, 0)));

            if (dot(ns, n0) < normalTh)
                continue;
            if (abs(zs - z0) > depthTh)
                continue;

            float d2 = (float) (dx * dx + dy * dy);
            float wS = exp2(-d2 * inv2SigmaS2_ln2);

            float4 c = SampleBilinear4(src, uv, srcW, srcH);

            sum += c * wS;
            wsum += wS;
        }
    }

    return (wsum > 1e-6f) ? (sum / wsum) : SampleBilinear4(src, uv0, srcW, srcH);
}

[numthreads(TGX, TGY, TGZ)]
void main(uint3 dtid : SV_DispatchThreadID)
{
    uint outW = scene.renderWidth;
    uint outH = scene.renderHeight;

    // ============================================================
    // denoise は出力解像度が変わる：rawがQuarter前提でも
    // 「ダウンサンプル」は消さずに Quarter->Eighth->Sixteenth を行う
    //
    // mode: Quarter -> Eighth (bilinear downsample)
    // mode: Eighth  -> Sixteenth (bilinear downsample)
    // mode: Sixteenth blur (bilateral)
    // mode: Sixteenth -> Eighth (upsample + bilateral)
    // mode: Eighth   -> Quarter (upsample + bilateral)
    // mode: Quarter  -> Half (upsample + bilateral)
    // mode: Half     -> Full (upsample + bilateral) => denoisedTarget
    // ============================================================
    if (mode == 1
        || mode == 4)
    {
        outW = (scene.renderWidth + 7) / 8;
        outH = (scene.renderHeight + 7) / 8;
    }
    else if (mode == 2
        || mode == 3)
    {
        outW = (scene.renderWidth + 15) / 16;
        outH = (scene.renderHeight + 15) / 16;
    }
    else if (mode == 5)
    {
        outW = (scene.renderWidth + 3) / 4;
        outH = (scene.renderHeight + 3) / 4;
    }
    else if (mode == 6)
    {
        outW = (scene.renderWidth + 1) / 2;
        outH = (scene.renderHeight + 1) / 2;
    }

    if (dtid.x >= outW || dtid.y >= outH)
        return;

    uint2 pixel = dtid.xy;

    // ============================================================
    if (mode == 0)
    {
        Texture2D<float2> normalTex = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float> depthTexViewZ = ResourceDescriptorHeap[inputIndexB];
        Texture2D<float4> sceneColor = ResourceDescriptorHeap[inputIndexC];
        RWTexture2D<float4> outGI = ResourceDescriptorHeap[outputIndex];

        uint quarterW = (scene.renderWidth + 3) / 4;
        uint quarterH = (scene.renderHeight + 3) / 4;

        if (pixel.x >= quarterW || pixel.y >= quarterH)
            return;

        float2 uv = PixelToUV(pixel, quarterW, quarterH);

        float viewZ = depthTexViewZ.SampleLevel(sampPoint, uv, 0);
        if (viewZ <= 0.0f)
        {
            outGI[pixel] = float4(0, 0, 0, 0);
            return;
        }

        float3 viewNormal = normalize(OctDecode(normalTex.SampleLevel(sampLinear, uv, 0)));

        float3 viewPos = ReconstructViewPositionFromUV(uv, viewZ);
        viewPos += viewNormal * normalOffset;

        float3 sampleCurrent = SampleBilinear4(sceneColor, uv, scene.renderWidth, scene.renderHeight).rgb;

        // ブルーノイズ（任意）
        bool hasBlueNoise = (textureBufferIndex != 0xffffffff && blueNoiseTextureBufferIndex != 0xffffffff);
        Texture2D<float2> blueNoiseTex;
        if (hasBlueNoise)
        {
            StructuredBuffer<TextureData> textureBuffer = ResourceDescriptorHeap[textureBufferIndex];
            TextureData blueNoiseTextureBuffer = textureBuffer[blueNoiseTextureBufferIndex];
            blueNoiseTex = ResourceDescriptorHeap[blueNoiseTextureBuffer.descriptorHeapIndex];
        }

        float3 giSum = 0.0f;
        float maskSum = 0.0f;

        const uint RAY_COUNT = 16;

        [unroll]
        for (uint r = 0; r < RAY_COUNT; ++r)
        {
            uint2 rp = pixel + uint2(r * 113u, r * 271u);

            float2 uDir = Rand2(rp, scene.frameIndex);
            float2 uJit = Rand2(rp, scene.frameIndex ^ (0xA511E9B3u + r * 0x9E3779B9u));

            if (hasBlueNoise)
            {
                float2 off = float2((r & 1u) ? 0.5f : 0.0f, (r & 2u) ? 0.5f : 0.0f);
                float2 bn = blueNoiseTex.SampleLevel(sampLinear, frac(uv + off), 0);
                uDir = frac(uDir + bn);
                uJit = frac(uJit + bn.yx);
            }

            float3 local = CosineHemisphere(uDir);

            float3 t, b;
            BuildONB(viewNormal, t, b);
            float3 viewDir = normalize(t * local.x + b * local.y + viewNormal * local.z);

            // stepSize はUIパラメータとして尊重（元のbaseStep派生は捨てる）
            float baseStep = max(1e-4f, stepSize);
            float stepSizeJ = baseStep * (1.0f + uJit.x + uJit.y);

            float4 rayTrace = RayMarch(depthTexViewZ, viewDir, maxSteps, viewPos, stepSizeJ);
            float2 hitUV = rayTrace.xy;
            float rayMask = rayTrace.w;

            float3 sampleHit = SampleBilinear4(sceneColor, hitUV, scene.renderWidth, scene.renderHeight).rgb;
            float3 baseGI = lerp(sampleCurrent * rayMissFallback, sampleHit, rayMask);

            giSum += baseGI;
            maskSum += rayMask;
        }

        float inv = 1.0f / (float) RAY_COUNT;

        float3 diffuseGI = (giSum * inv) * giIntensity;
        float rayMaskAvg = maskSum * inv;

        outGI[pixel] = float4(diffuseGI, rayMaskAvg);
        return;
    }

    // ============================================================
    // mode: denoise passes
    // ============================================================
    if (mode == 1)
    {
        uint quarterW = (scene.renderWidth + 3) / 4;
        uint quarterH = (scene.renderHeight + 3) / 4;
        uint eighthW = (scene.renderWidth + 7) / 8;
        uint eighthH = (scene.renderHeight + 7) / 8;

        Texture2D<float4> src = ResourceDescriptorHeap[inputIndexA];
        RWTexture2D<float4> dst = ResourceDescriptorHeap[outputIndex];

        float2 uv = PixelToUV(pixel, eighthW, eighthH);
        float4 c = SampleBilinear4(src, uv, quarterW, quarterH);
        dst[pixel] = c;
        return;
    }

    if (mode == 2)
    {
        uint eighthW = (scene.renderWidth + 7) / 8;
        uint eighthH = (scene.renderHeight + 7) / 8;
        uint sixteenthW = (scene.renderWidth + 15) / 16;
        uint sixteenthH = (scene.renderHeight + 15) / 16;

        Texture2D<float4> src = ResourceDescriptorHeap[inputIndexA];
        RWTexture2D<float4> dst = ResourceDescriptorHeap[outputIndex];

        float2 uv = PixelToUV(pixel, sixteenthW, sixteenthH);
        float4 c = SampleBilinear4(src, uv, eighthW, eighthH);
        dst[pixel] = c;
        return;
    }

    if (mode == 3)
    {
        uint sixteenthW = (scene.renderWidth + 15) / 16;
        uint sixteenthH = (scene.renderHeight + 15) / 16;

        Texture2D<float4> src = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float> depthFull = ResourceDescriptorHeap[inputIndexB];
        Texture2D<float2> normalFull = ResourceDescriptorHeap[inputIndexC];
        RWTexture2D<float4> dst = ResourceDescriptorHeap[outputIndex];

        float4 c = BilateralBlur_Generic(src, sixteenthW, sixteenthH, sixteenthW, sixteenthH, depthFull, normalFull, pixel);
        dst[pixel] = c;
        return;
    }

    if (mode == 4)
    {
        uint sixteenthW = (scene.renderWidth + 15) / 16;
        uint sixteenthH = (scene.renderHeight + 15) / 16;
        uint eighthW = (scene.renderWidth + 7) / 8;
        uint eighthH = (scene.renderHeight + 7) / 8;

        Texture2D<float4> src = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float> depthFull = ResourceDescriptorHeap[inputIndexB];
        Texture2D<float2> normalFull = ResourceDescriptorHeap[inputIndexC];
        RWTexture2D<float4> dst = ResourceDescriptorHeap[outputIndex];

        float4 c = BilateralBlur_Generic(src, sixteenthW, sixteenthH, eighthW, eighthH, depthFull, normalFull, pixel);
        dst[pixel] = c;
        return;
    }

    if (mode == 5)
    {
        uint quarterW = (scene.renderWidth + 3) / 4;
        uint quarterH = (scene.renderHeight + 3) / 4;
        uint eighthW = (scene.renderWidth + 7) / 8;
        uint eighthH = (scene.renderHeight + 7) / 8;

        Texture2D<float4> src = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float> depthFull = ResourceDescriptorHeap[inputIndexB];
        Texture2D<float2> normalFull = ResourceDescriptorHeap[inputIndexC];
        RWTexture2D<float4> dst = ResourceDescriptorHeap[outputIndex];

        float4 c = BilateralBlur_Generic(src, eighthW, eighthH, quarterW, quarterH, depthFull, normalFull, pixel);
        dst[pixel] = c;
        return;
    }

    if (mode == 6)
    {
        uint quarterW = (scene.renderWidth + 3) / 4;
        uint quarterH = (scene.renderHeight + 3) / 4;
        uint halfW = (scene.renderWidth + 1) / 2;
        uint halfH = (scene.renderHeight + 1) / 2;

        Texture2D<float4> src = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float> depthFull = ResourceDescriptorHeap[inputIndexB];
        Texture2D<float2> normalFull = ResourceDescriptorHeap[inputIndexC];
        RWTexture2D<float4> dst = ResourceDescriptorHeap[outputIndex];

        float4 c = BilateralBlur_Generic(src, quarterW, quarterH, halfW, halfH, depthFull, normalFull, pixel);
        dst[pixel] = c;
        return;
    }

    if (mode == 7)
    {
        uint halfW = (scene.renderWidth + 1) / 2;
        uint halfH = (scene.renderHeight + 1) / 2;

        Texture2D<float4> src = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float> depthFull = ResourceDescriptorHeap[inputIndexB];
        Texture2D<float2> normalFull = ResourceDescriptorHeap[inputIndexC];
        RWTexture2D<float4> dst = ResourceDescriptorHeap[outputIndex];

        float4 c = BilateralBlur_Generic(src, halfW, halfH, scene.renderWidth, scene.renderHeight, depthFull, normalFull, pixel);
        dst[pixel] = c;
        return;
    }

    // ============================================================
    // mode: temporal accumulation
    // hizPrevTex は deviceDepth（0..1）reversed-Z
    // ============================================================
    if (mode == 8)
    {
        Texture2D<float4> giCurrTex = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float4> giPrevTex = ResourceDescriptorHeap[inputIndexB];
        Texture2D<float> depthCurrViewZ = ResourceDescriptorHeap[inputIndexC];
        Texture2D<float> hizPrevDev = ResourceDescriptorHeap[inputIndexD]; // device depth reversed-Z
        RWTexture2D<float4> historyNextTex = ResourceDescriptorHeap[outputIndex];

        float zCurr = depthCurrViewZ.Load(int3(pixel, 0));
        float4 giCurr = giCurrTex.Load(int3(pixel, 0));

        if (zCurr <= 0.0f || resetHistory == 1)
        {
            historyNextTex[pixel] = giCurr;
            return;
        }

        float2 uvCurr = PixelToUV(pixel, scene.renderWidth, scene.renderHeight);
        float2 uvPrev;
        float prevViewZPred;
        ReprojectToPrevUV(uvCurr, zCurr, uvPrev, prevViewZPred);

        if (uvPrev.x < 0 || uvPrev.x > 1 || uvPrev.y < 0 || uvPrev.y > 1)
        {
            historyNextTex[pixel] = giCurr;
            return;
        }

        float zPrevDev = hizPrevDev.SampleLevel(sampPoint, uvPrev, 0);

        if (zPrevDev <= 0.0f)
        {
            historyNextTex[pixel] = giCurr;
            return;
        }

        float prevViewZFromHiZ = DeviceDepthToViewZ(zPrevDev, camera.projectionMatrix);

        float4 giPrev = SampleBilinear4(giPrevTex, uvPrev, scene.renderWidth, scene.renderHeight);

        if (abs(prevViewZPred - prevViewZFromHiZ) > temporalDepthThreshold)
        {
            historyNextTex[pixel] = giCurr;
            return;
        }

        float4 blended = lerp(giPrev, giCurr, temporalAlpha);
        historyNextTex[pixel] = blended;
        return;
    }

    // ============================================================
    // mode: composite
    // ============================================================
    if (mode == 9)
    {
        Texture2D<float4> giTex = ResourceDescriptorHeap[inputIndexA];
        Texture2D<float4> sceneTex = ResourceDescriptorHeap[inputIndexB];
        RWTexture2D<float4> outTex = ResourceDescriptorHeap[outputIndex];

        float4 gi = giTex.Load(int3(pixel, 0));
        float4 scene = sceneTex.Load(int3(pixel, 0));

        outTex[pixel] = float4(scene.rgb + gi.rgb, 1.0f);
        return;
    }
}
