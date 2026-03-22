#include "IN_Common.hlsli"
#include "IN_Default.hlsli"
#include "IN_Normal.hlsli"
#include "IN_Interior.hlsli"

#define DEFAULT_ROUGHNESS      (0.3f)

struct PSOutput
{
    float4 albedo : SV_Target0;
    float2 normal : SV_Target1;
    float4 emissive : SV_Target2;
    float2 motion : SV_Target3;
    float depth : SV_Target4;
};

SamplerState samp : register(s0);
static const uint InvalidIndex = ~0u;

float3 DecodeNormalBC5(float2 xy)
{
    // [0,1] → [-1,1]
    float2 nXY = xy * 2.0f - 1.0f;

    // Nz 再構成（誤差対策）
    float nz = sqrt(saturate(1.0f - dot(nXY, nXY)));

    return normalize(float3(nXY, nz));
}

// slab法：AABBとレイ交差。どの面(axis/side)に当たったかも返す。
bool RayAABB(float3 ro, float3 rd, float3 bmin, float3 bmax, out float tHit, out int axis, out int side)
{
    const float eps = 1e-6;

    tHit = 0.0f;
    axis = 0;
    side = 0;

    float3 s = select(rd < 0.0, -1.0, 1.0);

    float3 denom = select(abs(rd) < eps, s * eps, rd);
    float3 invD = rcp(denom);

    float3 t0 = (bmin - ro) * invD;
    float3 t1 = (bmax - ro) * invD;

    float3 tN = min(t0, t1);
    float3 tF = max(t0, t1);

    float tEnter = max(tN.x, max(tN.y, tN.z));
    float tExit = min(tF.x, min(tF.y, tF.z));

    if (tExit < max(tEnter, 0.0))
        return false;

    bool entering = (tEnter > 0.0);
    tHit = entering ? tEnter : tExit;

    float3 d = entering ? abs(tHit - tN) : abs(tHit - tF);
    axis = (d.x < d.y && d.x < d.z) ? 0 : (d.y < d.z ? 1 : 2);

    float rda = (axis == 0) ? rd.x : (axis == 1 ? rd.y : rd.z);
    if (entering)
        side = (rda > 0) ? 0 : 1;
    else
        side = (rda > 0) ? 1 : 0;

    return true;
}

float3 ComputeInteriorColor(MS2PS input)
{
    const float3 kFallback = float3(0.02f, 0.02f, 0.02f);

    float3 V = normalize(-input.viewPos); // surface -> camera

    float3 N = normalize(input.viewNormal);
    N = (dot(N, V) > 0.0f) ? N : -N; // カメラ向きに揃える
    float3 interiorN = -N;

    float2 uv0 = input.uv; // 微分用（連続）
    float2 uv = frac(uv0); // ro 用だけ 0..1

    float3 dpdx = ddx(input.viewPos);
    float3 dpdy = ddy(input.viewPos);
    float2 dUVdx = ddx(uv0);
    float2 dUVdy = ddy(uv0);

    float det = dUVdx.x * dUVdy.y - dUVdx.y * dUVdy.x;
    if (abs(det) < 1e-8f)
        return kFallback;

    // dp/du, dp/dv
    float3 dPdu = (dpdx * dUVdy.y - dpdy * dUVdx.y) / det;
    float3 dPdv = (-dpdx * dUVdy.x + dpdy * dUVdx.x) / det;

    // 面内成分に
    dPdu -= N * dot(N, dPdu);
    dPdv -= N * dot(N, dPdv);

    // 直交化しつつ「長さ」を保持
    float lenU = max(length(dPdu), 1e-6f);
    float3 T = dPdu / lenU;

    float3 Btmp = dPdv - T * dot(dPdv, T);
    float lenV = max(length(Btmp), 1e-6f);
    float3 B = Btmp / lenV;

    // ---- ここから：U/Vミラー（＋90度回転）を「同一規約」に揃える ----
    float3 upRef = float3(0, 1, 0);
    if (abs(dot(N, upRef)) > 0.95f)
        upRef = float3(1, 0, 0);

    float3 Uref = normalize(cross(upRef, N)); // 面内の “右”
    float3 Vref = normalize(cross(N, Uref)); // 面内の “上”

    // UVが90度回転してる窓（U↔V）を吸収（※lenU/lenVもswap）
    if (abs(dot(T, Uref)) < abs(dot(B, Uref)))
    {
        float3 tmp = T;
        T = B;
        B = tmp;
        float lt = lenU;
        lenU = lenV;
        lenV = lt;
        uv = uv.yx;
    }

    // U方向の符号を揃える
    if (dot(T, Uref) < 0.0f)
    {
        T = -T;
        uv.x = 1.0f - uv.x;
    }

    // V方向の符号を揃える
    if (dot(B, Vref) < 0.0f)
    {
        B = -B;
        uv.y = 1.0f - uv.y;
    }

    // 右手系の最終保証
    if (dot(cross(T, B), N) < 0.0f)
    {
        B = -B;
        uv.y = 1.0f - uv.y;
    }
    // ---- ここまで ----

    float3 intoRoomVS = -V;
    if (dot(intoRoomVS, interiorN) <= 1e-4f)
        intoRoomVS = -intoRoomVS;

    // ビュー空間成分→室内(=UV)単位へ補正
    float u = dot(intoRoomVS, T) / lenU;
    float v = dot(intoRoomVS, B) / lenV;
    float win = 0.5f * (lenU + lenV);
    float w = dot(intoRoomVS, interiorN) / max(win, 1e-6f);

    float3 rd = normalize(float3(u, v, w));
    if (rd.z <= 1e-4f)
        return kFallback;

    const float roomDepth = 2.0f;

    // roがz=0面上だと手前壁(t=0)を拾いやすいので室内側へ押し込む
    const float kFrontEps = 1e-3f;
    float3 ro = float3(uv, kFrontEps);

    float tHit;
    int axis, side;
    if (!RayAABB(ro, rd, float3(0, 0, 0), float3(1, 1, roomDepth), tHit, axis, side))
        return kFallback;

    uint axisIndex = (uint) axis;
    uint sideIndex = (uint) side;

    if (axisIndex > 2)
        axisIndex %= 3;
    if (sideIndex > 1)
        sideIndex &= 1;

    StructuredBuffer<Interior> interiorBuffer = ResourceDescriptorHeap[interiorBufferIndex];
    Interior interior = interiorBuffer[input.buildingID % InteriorTypeCount];

    // ---- 6面を名前で分岐 ----
    uint texDataIndex = 0;

    if (axisIndex == 0 && sideIndex == 1)
    {
        // 右壁（X+ : x = 1）
        texDataIndex = interior.walls[input.windowGroupID % interior.wallCount].textureBufferIndex;
    }
    else if (axisIndex == 2 && sideIndex == 1)
    {
        // 奥壁（Z+ : z = roomDepth）
        texDataIndex = interior.walls[input.windowGroupID % interior.wallCount].textureBufferIndex;
    }
    else if (axisIndex == 0 && sideIndex == 0)
    {
        // 左壁（X- : x = 0）
        texDataIndex = interior.walls[input.windowGroupID % interior.wallCount].textureBufferIndex;
    }
    else if (axisIndex == 2 && sideIndex == 0)
    {
        // 手前壁（Z- : z = 0）→ 開口
        return float3(1.0f, 1.0f, 1.0f);
    }
    else if (axisIndex == 1 && sideIndex == 1)
    {
        // 天井（Y+ : y = 1）
        texDataIndex = interior.ceilings[input.windowGroupID % interior.ceilingCount].textureBufferIndex;
    }
    else
    {
        // 床（Y- : y = 0）
        texDataIndex = interior.floors[input.windowGroupID % interior.floorCount].textureBufferIndex;
    }

    // ---- ヒット面に応じたUV ----
    float3 p = ro + rd * tHit;
    float2 hitUV = 0.0f;

    if (axisIndex == 0)
    {
        // X面: (u,v) = (z, y)
        float u2 = p.z / roomDepth;
        float v2 = p.y;
        if (sideIndex == 0)
            u2 = 1.0f - u2;
        hitUV = float2(u2, v2);
    }
    else if (axisIndex == 1)
    {
        // Y面: (u,v) = (x, z)
        float u2 = p.x;
        float v2 = p.z / roomDepth;
        if (sideIndex == 0)
            v2 = 1.0f - v2;
        hitUV = float2(u2, v2);
    }
    else
    {
        // Z面: (u,v) = (x, y)
        hitUV = float2(p.x, p.y);
    }

    hitUV = clamp(hitUV, 1e-5f, 1.0f - 1e-5f);

    StructuredBuffer<TextureData> textureBuffer = ResourceDescriptorHeap[textureBufferIndex];
    Texture2D<float> texture = ResourceDescriptorHeap[textureBuffer[texDataIndex].descriptorHeapIndex];

    float c = texture.Sample(samp, hitUV);
    return c.xxx;
}

float2 ComputeMotionVector(MS2PS input)
{
    float cw = input.noJitterClipPos.w;
    float pw = input.noJitterPrevClipPos.w;
    if (cw <= 1e-6f || pw <= 1e-6f)
        return 0.0f.xx;

    float2 currNdc = input.noJitterClipPos.xy / cw;
    float2 prevNdc = input.noJitterPrevClipPos.xy / pw;

    // NDC差分 -> ピクセル差分
    float2 mvNdc = currNdc - prevNdc;
    float2 mvPx = mvNdc * 0.5f * float2(scene.renderWidth, scene.renderHeight); // renderSize=(W,H)

    return mvPx;
}


PSOutput main(MS2PS input, bool isFrontFace : SV_IsFrontFace)
{
    PSOutput output;
    
    input.viewNormal = isFrontFace ? normalize(input.viewNormal) : -normalize(input.viewNormal);
    input.viewTangent = isFrontFace ? normalize(input.viewTangent) : -normalize(input.viewTangent);
    input.viewBitangent = isFrontFace ? normalize(input.viewBitangent) : -normalize(input.viewBitangent);
    
    output.depth = input.viewPos.z;
    output.motion = ComputeMotionVector(input);
    
    StructuredBuffer<TextureData> textureBuffer = ResourceDescriptorHeap[textureBufferIndex];

    if (input.albedoTextureIndex != InvalidIndex)
    {
        TextureData albedoData = textureBuffer[input.albedoTextureIndex];
        Texture2D<float4> albedoTex = ResourceDescriptorHeap[albedoData.descriptorHeapIndex];
        float4 sampledAlbedo = albedoTex.Sample(samp, input.uv);

        clip(sampledAlbedo.a - 0.001f);

        output.albedo.rgb = sampledAlbedo.rgb * albedoData.factor.rgb;
    }
    else
    {
        output.albedo.rgb = ComputeInteriorColor(input);
        output.albedo.a = 0.0f;
        output.emissive.rgb = float3(0.0f, 0.0f, 0.0f);
        output.emissive.a = 0.0f;
        output.normal.rg = OctEncode(input.viewNormal);

        return output;
    }

    // Normal
    if (input.normalTextureIndex != InvalidIndex)
    {
        TextureData normalData = textureBuffer[input.normalTextureIndex];
        Texture2D<float2> normalTex = ResourceDescriptorHeap[normalData.descriptorHeapIndex];
        float2 sampledNormal = normalTex.Sample(samp, input.uv);

        float3 nTS = DecodeNormalBC5(sampledNormal);

        // TS → ViewSpace
        float3 nVS =
            normalize(input.viewTangent) * nTS.x +
            normalize(input.viewBitangent) * nTS.y +
            normalize(input.viewNormal) * nTS.z;

        output.normal.rg = OctEncode(nVS);
    }
    else
    {
        output.normal.rg = OctEncode(input.viewNormal);
    }

    // Emissive
    if (input.emissiveTextureIndex != InvalidIndex)
    {
        TextureData emissiveData = textureBuffer[input.emissiveTextureIndex];
        Texture2D<float3> emissiveTex = ResourceDescriptorHeap[emissiveData.descriptorHeapIndex];
        float3 sampledEmissive = emissiveTex.Sample(samp, input.uv);
        output.emissive.rgb = (sampledEmissive * emissiveData.factor.rgb) * emissiveData.factor.a;
    }
    else
    {
        output.emissive.rgb = float3(0.0f, 0.0f, 0.0f);
    }

    // Metallic/Roughness
    if (input.metallicRoughnessTextureIndex != InvalidIndex)
    {
        TextureData mrData = textureBuffer[input.metallicRoughnessTextureIndex];
        Texture2D<float> mrTex = ResourceDescriptorHeap[mrData.descriptorHeapIndex];
        float sampledMR = mrTex.Sample(samp, input.uv);

        output.albedo.a = sampledMR * mrData.factor.r;
        output.emissive.a = sampledMR * mrData.factor.g;
    }
    else
    {
        output.emissive.a = DEFAULT_ROUGHNESS;
        output.albedo.a = 0.0f;
    }
    
    return output;
}
