// 参考
// [日本語] (ハルトン列によるサンプリングの視覚的効果) http://www.thothchildren.com/chapter/5b0176ebb8dc30181ec7885b
// [日本語] (ハルトン列による乱数生成) https://www.engineering-eye.com/rpt/column/2019/0111_structural.html
// [日本語] (ハルトン列生成コード) https://hikita12312.hatenablog.com/entry/2018/07/22/193610

#include "pch.h"
#include "core/Camera.h"
#include "core/utility/Input.h"
#include "core/directx/DX12Renderer.h"
#include "core/Window.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace
{
    void ExtractFrustumPlanes(XMFLOAT4 planes[6], const XMFLOAT4X4& m)
    {
        // Left
        XMStoreFloat4(&planes[0], XMPlaneNormalize(XMVectorSet(
            m._14 + m._11,
            m._24 + m._21,
            m._34 + m._31,
            m._44 + m._41)));

        // Right
        XMStoreFloat4(&planes[1], XMPlaneNormalize(XMVectorSet(
            m._14 - m._11,
            m._24 - m._21,
            m._34 - m._31,
            m._44 - m._41)));

        // Top
        XMStoreFloat4(&planes[2], XMPlaneNormalize(XMVectorSet(
            m._14 - m._12,
            m._24 - m._22,
            m._34 - m._32,
            m._44 - m._42)));

        // Bottom
        XMStoreFloat4(&planes[3], XMPlaneNormalize(XMVectorSet(
            m._14 + m._12,
            m._24 + m._22,
            m._34 + m._32,
            m._44 + m._42)));

        // Near
        XMStoreFloat4(&planes[4], XMPlaneNormalize(XMVectorSet(
            m._13,
            m._23,
            m._33,
            m._43)));

        // Far
        XMStoreFloat4(&planes[5], XMPlaneNormalize(XMVectorSet(
            m._14 - m._13,
            m._24 - m._23,
            m._34 - m._33,
            m._44 - m._43)));
    }

    float HaltonSequence(uint32_t i, uint32_t b)
    {
        float f = 1.0f;
        float r = 0.0f;
        while (i > 0)
        {
            f = f / b;
            r = r + f * (i % b);
            i = i / b;
        }
        return r;
    }

    // [-0.5, 0.5] px のジッタを NDC オフセットに変換
    XMFLOAT2 MakeJitterNdc(uint32_t frameIndex, float width, float height)
    {
        const uint32_t period = 8;
        const int i = (int)(frameIndex % period) + 1;

        const float jitterPxX = (HaltonSequence(i, 2) - 0.5f); // ±0.5px
        const float jitterPxY = (HaltonSequence(i, 3) - 0.5f);

        XMFLOAT2 ndc{};
        ndc.x = (jitterPxX / width) * 2.0f;
        ndc.y = (jitterPxY / height) * 2.0f;
        return ndc;
    }

    XMMATRIX ComputeViewMatrix(Camera::CameraData& data)
    {
        data.focusPosition = data.translation + data.targetOffset;
        const XMVECTOR baseOffset = XMVectorSet(0.0f, 0.0f, -data.distance, 0.0f);
        // 基準ベクトルを回転して、操作符号の反転を防ぐ。
        data.eyePosition = data.focusPosition + XMVector3Rotate(
            baseOffset,
            XMQuaternionRotationRollPitchYaw(data.rotation.x, data.rotation.y, 0));

        return XMMatrixLookAtLH(data.eyePosition, data.focusPosition, BaseUpAxis);
    }

    void ManipulateCamera(const XMMATRIX& invViewMatrix, Camera::CameraData& data)
    {
        const auto& pad = Input::Gamepad();
        XMVECTOR forward = XMVectorSetY(invViewMatrix.r[2], 0.0f);
        XMVECTOR right = XMVectorSetY(invViewMatrix.r[0], 0.0f);
        if (XMVectorGetX(XMVector3LengthSq(forward)) > 0.0f)
        {
            forward = XMVector3Normalize(forward);
        }
        else
        {
            forward = XMVectorZero();
        }

        if (XMVectorGetX(XMVector3LengthSq(right)) > 0.0f)
        {
            right = XMVector3Normalize(right);
        }
        else
        {
            right = XMVectorZero();
        }

        #ifdef DEVELOPMENT
        if (auto dWheel = Input::Mouse().dWheel(); dWheel != 0.0f) {
            data.distance = std::max<float>(1.0f, data.distance - dWheel);
        }

        if (GetAsyncKeyState(VK_LMENU))
        {
            if (Input::Mouse().Middle().Drag())
            {
                XMVECTOR delta = XMVectorSet(
                    -Input::Mouse().dx() * data.distance * 0.01f,
                    Input::Mouse().dy() * data.distance * 0.01f,
                    0.0f, 0.0f
                );

                XMVECTOR worldDelta = XMVector3TransformNormal(delta, invViewMatrix);
                // eyePosition を混ぜずに平行移動のみを適用して初期位置依存を排除する。
                data.translation += worldDelta;
            }

            if (Input::Mouse().Left().Drag())
            {
                data.rotation.x += Input::Mouse().dy() * CameraLookSpeed;
                data.rotation.y += Input::Mouse().dx() * CameraLookSpeed;

                data.rotation.x = std::clamp(data.rotation.x, -XM_PI / 2 + 0.01f, XM_PI / 2 - 0.01f);
            }
        }

        if (pad.Connected())
        {
            XMVECTOR move = right * pad.LeftStickX() + forward * pad.LeftStickY();
            if (XMVectorGetX(XMVector3LengthSq(move)) > 0.0f)
            {
                data.translation += move * CameraGamepadMoveSpeed * data.distance;
            }

            if (pad.RightStickX() != 0.0f || pad.RightStickY() != 0.0f)
            {
                data.rotation.x += -pad.RightStickY() * CameraGamepadLookSpeed;
                data.rotation.y += pad.RightStickX() * CameraGamepadLookSpeed;
                data.rotation.x = std::clamp(data.rotation.x, -XM_PI / 2 + 0.01f, XM_PI / 2 - 0.01f);
            }
        }
        #else
        XMVECTOR move = XMVectorZero();
        bool hasKeyboardMove = false;

        if (GetAsyncKeyState('W') & 0x8000)
        {
            move += forward;
            hasKeyboardMove = true;
        }

        if (GetAsyncKeyState('S') & 0x8000)
        {
            move += -forward;
            hasKeyboardMove = true;
        }

        if (GetAsyncKeyState('A') & 0x8000)
        {
            move += -right;
            hasKeyboardMove = true;
        }

        if (GetAsyncKeyState('D') & 0x8000)
        {
            move += right;
            hasKeyboardMove = true;
        }

        if (pad.Connected())
        {
            move += right * pad.LeftStickX() * CameraGamepadMoveSpeed;
            move += forward * pad.LeftStickY() * CameraGamepadMoveSpeed;
            move += XMVECTOR{0, 1, 0, 1} * pad.LeftTrigger()* CameraGamepadMoveSpeed;
			move += -XMVECTOR{0, 1, 0, 1} * pad.RightTrigger() * CameraGamepadMoveSpeed;
        }

        if (XMVectorGetX(XMVector3LengthSq(move)) > 0.0f)
        {
            if (hasKeyboardMove)
            {
                move = XMVector3Normalize(move);
            }
            data.translation += move * CameraMoveSpeed;
        }
        if (Input::Mouse().dx() != 0 || Input::Mouse().dy() != 0)
        {
            data.rotation.x += Input::Mouse().dy() * CameraLookSpeed;
            data.rotation.y += Input::Mouse().dx() * CameraLookSpeed;

            data.rotation.x = std::clamp(data.rotation.x, -XM_PI / 2 + 0.01f, XM_PI / 2 - 0.01f);
        }

        if (pad.Connected())
        {
            if (pad.RightStickX() != 0.0f || pad.RightStickY() != 0.0f)
            {
                data.rotation.x += pad.RightStickY() * CameraGamepadLookSpeed;
                data.rotation.y += pad.RightStickX() * CameraGamepadLookSpeed;
                data.rotation.x = std::clamp(data.rotation.x, -XM_PI / 2 + 0.01f, XM_PI / 2 - 0.01f);
            }
        }
        #endif
    }
}

void Camera::Initialize()
{
    cbData.Create(DX12::Renderer::GetDevice());
    DX12::Renderer::GetDescriptorHeap().Allocate(cbData);

    data.translation = XMVectorSetY(data.translation, CameraFixedY);

    XMMATRIX noJitterProj = XMMatrixPerspectiveFovLH(FOV, AspectRatio, FarZ, NearZ);

    XMStoreFloat4x4(&cbData->noJitterProjectionMatrix, noJitterProj);

    // 初期は一旦ジッタなしを入れておく（毎フレームUpdateでジッタ入りに上書きする）
    cbData->jitterNdc = { 0, 0 };
    cbData->prevJitterNdc = { 0, 0 };
    XMStoreFloat4x4(&cbData->projectionMatrix, noJitterProj);
    XMStoreFloat4x4(&cbData->invProjectionMatrix, XMMatrixInverse(nullptr, noJitterProj));

    XMMATRIX view = ComputeViewMatrix(data);
    XMStoreFloat4x4(&cbData->viewMatrix, view);
    XMStoreFloat4x4(&cbData->invViewMatrix, XMMatrixInverse(nullptr, view));
    XMStoreFloat4x4(&cbData->prevViewMatrix, view);
    XMStoreFloat4x4(&cbData->prevInvViewMatrix, XMMatrixInverse(nullptr, view));


    XMFLOAT4X4 m; 
    XMStoreFloat4x4(&m, view * noJitterProj);
    ExtractFrustumPlanes(cbData->frustumPlanes, m);
}

void Camera::Update(UINT backBufferIndex)
{
    XMMATRIX prevViewMatrix = XMLoadFloat4x4(&cbData->viewMatrix);
    XMStoreFloat4x4(&cbData->prevViewMatrix, prevViewMatrix);
    XMMATRIX prevInvViewMatrix = XMLoadFloat4x4(&cbData->invViewMatrix);
    XMStoreFloat4x4(&cbData->prevInvViewMatrix, prevInvViewMatrix);

    ManipulateCamera(prevInvViewMatrix, data);

    XMMATRIX view = ComputeViewMatrix(data);
    XMStoreFloat4x4(&cbData->viewMatrix, view);
    XMStoreFloat4x4(&cbData->invViewMatrix, XMMatrixInverse(nullptr, view));

    // 毎フレームジッタ入り projection を作って更新
    static uint32_t sFrameIndex = 0;
    const float w = static_cast<float>(Window::GetWidth());
    const float h = static_cast<float>(Window::GetHeight());

    XMMATRIX noJitterProj = XMLoadFloat4x4(&cbData->noJitterProjectionMatrix);
    XMFLOAT2 jndc = MakeJitterNdc(sFrameIndex++, w, h);

    cbData->prevJitterNdc = cbData->jitterNdc;
    cbData->jitterNdc = jndc;

    XMFLOAT4X4 p;
    XMStoreFloat4x4(&p, noJitterProj);
    p._31 += jndc.x;
    p._32 += jndc.y;
    XMMATRIX projJitter = XMLoadFloat4x4(&p);

    
    XMStoreFloat4x4(&cbData->projectionMatrix, projJitter);
    XMStoreFloat4x4(&cbData->invProjectionMatrix, XMMatrixInverse(nullptr, projJitter));

    XMFLOAT4X4 m;
    XMStoreFloat4x4(&m, view * noJitterProj);
    ExtractFrustumPlanes(cbData->frustumPlanes, m);

    cbData.Setup(backBufferIndex);
}

XMFLOAT3 Camera::GetEyePosition() const
{
    XMFLOAT3 pos{};
    XMStoreFloat3(&pos, data.eyePosition);
    return pos;
}

XMFLOAT3 Camera::GetFocusPosition() const
{
    XMFLOAT3 pos{};
    XMStoreFloat3(&pos, data.focusPosition);
    return pos;
}

void Camera::SetPositions(const XMFLOAT3& eye, const XMFLOAT3& focus)
{
    const XMVECTOR eyeVec   = XMLoadFloat3(&eye);
    const XMVECTOR focusVec = XMLoadFloat3(&focus);

    const XMVECTOR offset = eyeVec - focusVec;
    const float dist = XMVectorGetX(XMVector3Length(offset));
    if (dist < 1e-4f) return;

    XMVECTOR dirV = XMVector3Normalize(offset);
    XMFLOAT3 d{};
    XMStoreFloat3(&d, dirV);

    const float xz = std::sqrtf(d.x * d.x + d.z * d.z);

    // 候補（符号やatan2の取り方違い）を総当たりして最小誤差を採用
    const float yawCand[2]   = { std::atan2f(-d.x, -d.z), std::atan2f(d.x, d.z) };
    const float pitchBase    = std::atan2f(-d.y, xz);
    const float pitchCand[2] = { pitchBase, -pitchBase };

    float bestPitch = 0.0f, bestYaw = 0.0f;
    float bestErr = FLT_MAX;

    const XMVECTOR baseOffset = XMVectorSet(0.0f, 0.0f, -dist, 0.0f);

    for (float p : pitchCand)
    {
        for (float y : yawCand)
        {
            const XMVECTOR q = XMQuaternionRotationRollPitchYaw(p, y, 0.0f);
            const XMVECTOR predEye = focusVec + XMVector3Rotate(baseOffset, q);
            const XMVECTOR diff = predEye - eyeVec;
            const float err = XMVectorGetX(XMVector3LengthSq(diff));

            if (err < bestErr)
            {
                bestErr = err;
                bestPitch = p;
                bestYaw = y;
            }
        }
    }

    data.translation  = focusVec;
    data.targetOffset = XMVectorZero();
    data.distance     = dist;
    data.rotation     = XMFLOAT4(bestPitch, bestYaw, 0.0f, 0.0f);

    SyncMatrices();
}



void Camera::SyncMatrices()
{
    XMMATRIX view = ComputeViewMatrix(data);
    XMStoreFloat4x4(&cbData->viewMatrix, view);
    XMStoreFloat4x4(&cbData->invViewMatrix, XMMatrixInverse(nullptr, view));
    XMStoreFloat4x4(&cbData->prevViewMatrix, view);
    XMStoreFloat4x4(&cbData->prevInvViewMatrix, XMMatrixInverse(nullptr, view));

    XMMATRIX noJitterViewProj = view * XMLoadFloat4x4(&cbData->projectionMatrix);
    XMFLOAT4X4 m; XMStoreFloat4x4(&m, noJitterViewProj);
    ExtractFrustumPlanes(cbData->frustumPlanes, m);
}
