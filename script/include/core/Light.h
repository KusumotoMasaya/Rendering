#pragma once
#include <Windows.h>
#include <DirectXMath.h>

#include "core/Camera.h"
#include "core/directx/DX12Resource.h"

using namespace DirectX;

inline static constexpr UINT CascadeCount = 3;

//-----------------------------------------
// Point Light
//-----------------------------------------
struct PointLight
{
    XMFLOAT3 position;
    float radius;

    XMFLOAT3 color;
    float intensity;
};

struct Cascade
{
    static float CalcSplit(UINT i)
    {
        constexpr float lambda = 0.7f;
        float id = static_cast<float>(i) / CascadeCount;

        float linear = NearZ + (FarZ - NearZ) * id;
        float log    = NearZ * pow(FarZ / NearZ, id);

        return lambda * log + (1.0f - lambda) * linear;
    }

    XMFLOAT4X4 lightView;
    XMFLOAT4X4 lightProjection;
    float splitNear;
    float splitFar;
    float padding[2];
};

struct DirectionalLight
{
	static constexpr float Distance = 1000.0f;

    struct SRData
    {
        XMFLOAT3 direction;
        float intensity;
        XMFLOAT3 color;
        UINT csmResourceDescriptorHeap;
        Cascade cascades[CascadeCount];
    };

    SRData srData;
    DX12::DepthStencil csm;
    DX12::RenderTarget hiZTexture;

    DirectionalLight()
    {
        for (UINT i = 0; i < CascadeCount; ++i)
        {
            float splitFar = Cascade::CalcSplit(i + 1);

            srData.cascades[i].splitFar  = splitFar;
            srData.cascades[i].splitNear = (i == 0) ? NearZ : srData.cascades[i - 1].splitFar;
        }
    }

    void Update(CXMMATRIX cameraView, CXMMATRIX cameraProj)
    {
        XMVECTOR dirN = XMVector3Normalize(XMLoadFloat3(&srData.direction));

        XMVECTOR lightEye = XMVectorScale(-dirN, Distance);
        XMVECTOR lightAt  = XMVectorZero();
        XMVECTOR lightUp  = BaseUpAxis;
        XMMATRIX lightView = XMMatrixLookAtLH(lightEye, lightAt, lightUp);

        XMMATRIX invViewProj = XMMatrixInverse(nullptr, cameraView * cameraProj);

        XMVECTOR frustumWS[8];
        for (int i = 0; i < 8; ++i)
        {
            frustumWS[i] = XMVector3TransformCoord(ClipCorners[i], invViewProj);
        }

        auto DepthToLerp = [&](float d)
        {
            // NearZ～FarZ を 0～1 にマップ
            return (d - NearZ) / (FarZ - NearZ);
        };

        for (UINT c = 0; c < CascadeCount; ++c)
        {
            float splitNear = srData.cascades[c].splitNear;
            float splitFar  = srData.cascades[c].splitFar;

            float n = DepthToLerp(splitNear); // 0 に近い = カメラに近い
            float f = DepthToLerp(splitFar);  // 1 に近い = 遠い

            XMVECTOR sliceWS[8];
            for (int i = 0; i < 4; ++i)
            {
                sliceWS[i]     = XMVectorLerp(frustumWS[i], frustumWS[i + 4], n);
                sliceWS[i + 4] = XMVectorLerp(frustumWS[i], frustumWS[i + 4], f);
            }

            XMVECTOR dirN = XMVector3Normalize(XMLoadFloat3(&srData.direction));

            const float casterDist = 500.0f; // ←シーンに合わせて調整

            XMVECTOR casterWS[16];
            for (int i = 0; i < 8; ++i)
            {
                // 元のカメラスライス
                casterWS[i] = sliceWS[i];

                // ライト方向の逆（＝ライトに向かう方向）に押し出し
                // srData.direction が「ライトからシーンの向き」だとすると
                //   シーン → ライト方向は -dirN になるので、-dirN 方向へ押し出す
                XMVECTOR offset = XMVectorScale(-dirN, casterDist);
                casterWS[i + 8] = XMVectorAdd(sliceWS[i], offset);
            }

            // この 16 点をライト空間に変換して AABB
            XMVECTOR minV = XMVector3TransformCoord(casterWS[0], lightView);
            XMVECTOR maxV = minV;

            for (int i = 1; i < 16; ++i)
            {
                XMVECTOR pLS = XMVector3TransformCoord(casterWS[i], lightView);
                minV = XMVectorMin(minV, pLS);
                maxV = XMVectorMax(maxV, pLS);
            }

            float minX = XMVectorGetX(minV);
            float minY = XMVectorGetY(minV);
            float minZ = XMVectorGetZ(minV);

            float maxX = XMVectorGetX(maxV);
            float maxY = XMVectorGetY(maxV);
            float maxZ = XMVectorGetZ(maxV);

            //------------------------------------------------------------
            // 4-3. シャドウマップ上の 1 texel が何ワールドメートルか？
            //------------------------------------------------------------
            const float shadowMapRes = 1024.0f;
            float widthLS  = (maxX - minX);
            float heightLS = (maxY - minY);
            float worldUnitsPerTexel = widthLS / shadowMapRes;

            //------------------------------------------------------------
            // 4-4. ライト空間AABB中心をテクセルにスナップ
            //------------------------------------------------------------
            float centerX = (minX + maxX) * 0.5f;
            float centerY = (minY + maxY) * 0.5f;

            float snappedX = centerX;
            float snappedY = centerY;

            if (worldUnitsPerTexel > 0.0f)
            {
                snappedX = centerX - std::fmod(centerX, worldUnitsPerTexel);
                snappedY = centerY - std::fmod(centerY, worldUnitsPerTexel);
            }

            //------------------------------------------------------------
            // 4-5. min/max をスナップ中心に合わせる
            //------------------------------------------------------------
            float halfSizeX = widthLS  * 0.5f;
            float halfSizeY = heightLS * 0.5f;

            minX = snappedX - halfSizeX;
            maxX = snappedX + halfSizeX;

            minY = snappedY - halfSizeY;
            maxY = snappedY + halfSizeY;

            //------------------------------------------------------------
            // 4-6. ライト側は普通のZで Orthographic LH
            //------------------------------------------------------------
            XMMATRIX lightProj =
                XMMatrixOrthographicOffCenterLH(
                    minX, maxX,
                    minY, maxY,
                    maxZ,   // near (ライトに近い = Depth 1)
                    minZ    // far  (ライトから遠い = Depth 0)
                );


            //------------------------------------------------------------
            // 4-7. ライトビュー ＋ プロジェクションを保存
            //------------------------------------------------------------
            XMStoreFloat4x4(&srData.cascades[c].lightView,       lightView);
            XMStoreFloat4x4(&srData.cascades[c].lightProjection, lightProj);
        }
    }


};



//-----------------------------------------
// Spot Light
//-----------------------------------------
struct SpotLight
{
    XMFLOAT3 position;
    float radius;

    XMFLOAT3 direction;
    float cosOuterAngle;

    XMFLOAT3 color;
    float intensity;
};

//-----------------------------------------
// Ambient Light（行列不要）
//-----------------------------------------
struct AmbientLight
{
    XMFLOAT3 color = { 0.1f, 0.1f, 0.1f };
    float intensity = 1.0f;

    AmbientLight() = default;

    AmbientLight(
        const XMFLOAT3& col,
        float inten
    )
        : color(col), intensity(inten)
    {}
};
