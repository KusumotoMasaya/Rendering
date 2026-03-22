#pragma once
#include "core/directx/DX12Object.h"
#include "core/directx/DX12Resource.h"
#include "core/directx/DX12Struct.h"
#include <DirectXMath.h>


//#define PLAYER_CAMERA

using namespace DirectX;

constexpr XMVECTOR BaseUpAxis = { 0.0f, 1.0f, 0.0f, 0.0f };
constexpr float CameraFixedY = 8.0f;
constexpr float DefaultCameraDistance = 10.0f;
constexpr float CameraMoveSpeed = 0.1f;
constexpr float CameraLookSpeed = 0.01f;
constexpr float CameraGamepadMoveSpeed = 0.05f;
constexpr float CameraGamepadLookSpeed = 0.04f;

constexpr float NearZ = 1.0f;
constexpr float FarZ = 2000.0f;
constexpr float FOV = XM_PIDIV4;
constexpr float AspectRatio = 16.0f / 9.0f;

constexpr XMVECTOR ClipCorners[8] =
{
    { -1, -1, 1, 1 }, {  1, -1, 1, 1 },
    {  1,  1, 1, 1 }, { -1,  1, 1, 1 },  // near

    { -1, -1, 0, 1 }, {  1, -1, 0, 1 },
    {  1,  1, 0, 1 }, { -1,  1, 0, 1 },  // far
};

class Camera
{
public:
    struct CameraData
    {
        float distance = DefaultCameraDistance;
        XMFLOAT4 rotation = { 0.0f, 0.0f, 0.0f, 0.0f };
        XMVECTOR translation = { 0.0f, 0.0f, 0.0f, 0.0f };
        XMVECTOR targetOffset = { 0.0f, 0.0f, 0.0f, 0.0f };
        XMVECTOR eyePosition = { 0.0f, 0.0f, 0.0f, 0.0f };
        XMVECTOR focusPosition = { 0.0f, 0.0f, 0.0f, 0.0f };
    };

    struct CBData
    {
        XMFLOAT4X4 prevViewMatrix;
		XMFLOAT4X4 prevInvViewMatrix;
        XMFLOAT4X4 viewMatrix;
        XMFLOAT4X4 invViewMatrix;
        XMFLOAT4X4 projectionMatrix;
		XMFLOAT4X4 invProjectionMatrix;
		XMFLOAT4X4 noJitterProjectionMatrix;
        XMFLOAT2 jitterNdc;
        XMFLOAT2 prevJitterNdc;
		XMFLOAT4 frustumPlanes[6];
    };

private:
    CameraData data;
	DX12::ConstantBuffer<CBData> cbData;

public:
    void Initialize();
    void Update(UINT backBufferIndex);

    const DX12::ConstantBuffer<CBData>& GetCBData() const { return cbData; }
    XMFLOAT3 GetEyePosition() const;
    XMFLOAT3 GetFocusPosition() const;
    void SetPositions(const XMFLOAT3& eye, const XMFLOAT3& focus);
    void SyncMatrices();
};
